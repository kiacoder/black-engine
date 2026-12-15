"""Independent FP64 CPU diffuse transport oracle for bounded analytic sphere scenes.
Point-light direct radiance, hard visibility, emissive spheres, cosine-weighted
diffuse paths and constant sky. No dependency on production shader code.
"""
import numpy as np
from pathlib import Path
import json
from PIL import Image

def unit(v):
    return v/np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-30)

def scene():
    return {"eye":[0,1.3,-5],"target":[0,0.7,1],"fov":45,
            "spheres":[{"id":1,"center":[-0.8,0.7,1],"radius":.7,"albedo":[.7,.16,.12]},
                       {"id":2,"center":[.9,.55,2],"radius":.55,"albedo":[.12,.6,.35]},
                       {"id":3,"center":[0,-100,1],"radius":100,"albedo":[.65,.65,.65]}],
            "lights":[{"position":[-2,4,-1],"intensity":[38,34,29]}],
            "sky":[.12,.16,.25]}

def validate(s):
    if not 1<=len(s["spheres"])<=64 or len(s["lights"])>32: raise ValueError("scene bounds")
    ids=set()
    for o in s["spheres"]:
        if o["id"] in ids: raise ValueError("duplicate ID")
        ids.add(o["id"])
        c=np.asarray(o["center"]);a=np.asarray(o["albedo"]);e=np.asarray(o.get("emission",[0,0,0]))
        if c.shape!=(3,) or a.shape!=(3,) or e.shape!=(3,) or not np.isfinite(np.r_[c,a,e,o["radius"]]).all() or o["radius"]<=0 or np.any((a<0)|(a>1)) or np.any(e<0): raise ValueError("invalid sphere")
    for l in s["lights"]:
        p=np.asarray(l["position"]);i=np.asarray(l["intensity"])
        if p.shape!=(3,) or i.shape!=(3,) or not np.isfinite(np.r_[p,i]).all() or (i<0).any(): raise ValueError("invalid light")
    sky=np.asarray(s["sky"]);eye=np.asarray(s["eye"]);target=np.asarray(s["target"])
    if any(v.shape!=(3,) for v in (sky,eye,target)) or not np.isfinite(np.r_[sky,eye,target,s["fov"]]).all() or np.any(sky<0) or not 1<s["fov"]<170 or np.linalg.norm(target-eye)<1e-9: raise ValueError("invalid camera or sky")

def intersect(s,o,d):
    t=np.full(len(o),np.inf);idx=np.full(len(o),-1,dtype=int)
    # Stable quadratic with half-b coefficient; ray directions normalized.
    for j,obj in enumerate(s["spheres"]):
        oc=o-np.asarray(obj["center"]);b=np.sum(oc*d,axis=1);c=np.sum(oc*oc,axis=1)-obj["radius"]**2
        disc=b*b-c;rt=np.sqrt(np.maximum(disc,0));q=-b-np.copysign(rt,b)
        with np.errstate(divide="ignore",invalid="ignore"):
            a=q;z=np.divide(c,q,out=-b.copy(),where=abs(q)>1e-30)
        lo=np.minimum(a,z);hi=np.maximum(a,z);v=np.where(lo>1e-6,lo,hi)
        choose=(disc>=0)&(v>1e-6)&(v<t)
        t[choose]=v[choose];idx[choose]=j
    return t,idx

def camera(s,w,h):
    eye=np.asarray(s["eye"],dtype=float);f=unit(np.asarray(s["target"])-eye)
    helper=np.array([0,1.,0]) if abs(f[1])<.999 else np.array([0,0,1.])
    right=unit(np.cross(helper,f));up=np.cross(f,right)
    yy,xx=np.mgrid[:h,:w];scale=np.tan(np.deg2rad(s["fov"])*.5)
    d=unit(f+((xx+.5)/w*2-1)[...,None]*right*scale*w/h+(1-(yy+.5)/h*2)[...,None]*up*scale)
    return np.broadcast_to(eye,(w*h,3)).copy(),d.reshape(-1,3)

def surface(s,o,d,t,idx):
    p=o+d*t[:,None];centers=np.asarray([s["spheres"][i]["center"] for i in idx]).reshape(-1,3)
    n=unit(p-centers);a=np.asarray([s["spheres"][i]["albedo"] for i in idx]).reshape(-1,3);e=np.asarray([s["spheres"][i].get("emission",[0,0,0]) for i in idx]).reshape(-1,3)
    return p,n,a,e

def direct(s,p,n,a):
    out=np.zeros_like(p)
    for light in s["lights"]:
        delta=np.asarray(light["position"])-p;r=np.linalg.norm(delta,axis=1);ld=unit(delta);nd=np.maximum(np.sum(n*ld,axis=1),0)
        t,_=intersect(s,p+n*1e-5,ld)
        visible=t>=r-1e-5
        out+=a/np.pi*np.asarray(light["intensity"])*(nd*visible/np.maximum(r*r,1e-12))[:,None]
    return out

def render(s,w=96,h=64,spp=32,bounces=2,seed=1):
    validate(s)
    if not 1<=w<=512 or not 1<=h<=512 or not 2<=spp<=512 or not 0<=bounces<=5: raise ValueError("render bounds")
    o,d=camera(s,w,h);t,idx=intersect(s,o,d);hit=idx>=0
    base=np.zeros((len(o),3));base[~hit]=s["sky"]
    p,n,a,e=surface(s,o[hit],d[hit],t[hit],idx[hit]);base[hit]=direct(s,p,n,a)+e
    ids=np.zeros(len(o),np.int32);ids[hit]=[s["spheres"][i]["id"] for i in idx[hit]]
    normals=np.zeros_like(o);normals[hit]=n
    mean=np.zeros_like(p);m2=np.zeros_like(p);rng=np.random.default_rng(seed)
    for sample in range(1,spp+1):
        rad=np.zeros_like(p);through=a.copy();pos=p.copy();normal=n.copy();active=np.ones(len(p),bool)
        for depth in range(bounces):
            # Cosine-weighted hemisphere, Lambertian BSDF/pdf cancels to albedo.
            u=rng.random((len(p),2));phi=2*np.pi*u[:,1];r=np.sqrt(u[:,0])
            helper=np.tile([0.,1.,0.],(len(p),1));helper[abs(normal[:,1])>.99]=[1,0,0]
            x=unit(np.cross(helper,normal));y=np.cross(normal,x)
            ray=x*(r*np.cos(phi))[:,None]+y*(r*np.sin(phi))[:,None]+normal*np.sqrt(1-u[:,0])[:,None]
            origin=pos+normal*1e-5;dist,i=intersect(s,origin,ray)
            miss=(i<0)&active;rad[miss]+=through[miss]*s["sky"]
            active &= i>=0
            if not active.any():break
            pp,nn,aa,ee=surface(s,origin[active],ray[active],dist[active],i[active])
            rad[active]+=through[active]*(direct(s,pp,nn,aa)+ee)
            through[active]*=aa;pos[active]=pp;normal[active]=nn
        delta=rad-mean;mean+=delta/sample;m2+=delta*(rad-mean)
    indirect=np.zeros_like(base);indirect[hit]=mean
    stderr=np.zeros_like(base);stderr[hit]=np.sqrt(np.maximum(m2/(spp-1)/spp,0))
    return {"direct_emission_sky":base.reshape(h,w,3),"indirect":indirect.reshape(h,w,3),"hdr":(base+indirect).reshape(h,w,3),
            "stderr":stderr.reshape(h,w,3),"object_id":ids.reshape(h,w),"depth":np.where(hit,t,0).reshape(h,w),"normal":normals.reshape(h,w,3)}

def save(s,out,w=96,h=64,spp=32,bounces=2,seed=1):
    out=Path(out);out.mkdir(parents=True,exist_ok=False)
    r=render(s,w,h,spp,bounces,seed)
    np.savez_compressed(out/"reference.npz",**r)
    (out/"scene.json").write_text(json.dumps(s,indent=2))
    rgb=r["hdr"];rgb=rgb/(1+rgb);Image.fromarray(np.rint(np.clip(rgb,0,1)**(1/2.2)*255).astype("u1")).save(out/"reference.png")
    (out/"metadata.json").write_text(json.dumps({"width":w,"height":h,"spp":spp,"bounces":bounces,"seed":seed,"mean_stderr":float(r["stderr"].mean()),"scope":"analytic diffuse sphere scene; truncated path estimator"},indent=2))
    return r
