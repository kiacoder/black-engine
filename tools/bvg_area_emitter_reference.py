"""Bounded independent opaque-geometry area-emitter quadrature reference.

Reintegrates local area-light visibility against source triangles, not the
shadow atlas. Sun and emission remain captured controls; the BRDF and finite
light falloff deliberately match the renderer. Not a full path tracer or an
alpha-tested caster reference. No detector thresholds are changed.
"""
import argparse,json
from pathlib import Path
import numpy as np
from numba import njit
from bvg_shadow_geometry import Scene
from bvg_native_oracle import brdf
from visual_guardian_report import digest
from bvg_lighting import LUMA

@njit
def nearest_hit(o,d,limit,boxes,offsets,tri):
    best=limit
    for i in range(len(boxes)):
        t0=.001
        t1=best
        for a in range(3):
            lo=boxes[i,0,a]-.001
            hi=boxes[i,1,a]+.001
            if abs(d[a])<1e-14:
                if o[a]<lo or o[a]>hi:
                    t0=1.;t1=0.;break
            else:
                x=(lo-o[a])/d[a];y=(hi-o[a])/d[a]
                t0=max(t0,min(x,y));t1=min(t1,max(x,y))
                if t0>t1:break
        if t0>t1:continue
        for j in range(offsets[i],offsets[i+1]):
            ax,ay,az=tri[j,0]
            x,y,z=tri[j,1]-tri[j,0]
            u,v,w=tri[j,2]-tri[j,0]
            px=d[1]*w-d[2]*v
            py=d[2]*u-d[0]*w
            pz=d[0]*v-d[1]*u
            det=x*px+y*py+z*pz
            if abs(det)<1e-12:continue
            sx=o[0]-ax;sy=o[1]-ay;sz=o[2]-az
            b=(sx*px+sy*py+sz*pz)/det
            if b< -1e-8 or b>1.+1e-8:continue
            qx=sy*z-sz*y;qy=sz*x-sx*z;qz=sx*y-sy*x
            c=(d[0]*qx+d[1]*qy+d[2]*qz)/det
            if c< -1e-8 or b+c>1.+1e-8:continue
            t=(u*qx+v*qy+w*qz)/det
            if .001<=t<best:best=t
    return best

def geometry(scene):
    boxes=np.array([[lo,hi] for _,_,_,_,_,lo,hi in scene.items])
    counts=np.array([len(scene.cache[p][1]) for _,_,p,_,_,_,_ in scene.items],dtype=np.int64)
    offsets=np.r_[0,np.cumsum(counts)]
    tri=np.empty((offsets[-1],3,3),np.float64)
    for i,(_,_,p,off,scale,_,_) in enumerate(scene.items):
        v,idx,*_=scene.cache[p]
        tri[offsets[i]:offsets[i+1]]=v[idx]*scale+off
    return boxes,offsets,tri

def integrate(world,normal,base,metal,rough,view,records,c,order,geom):
    nodes,weights=np.polynomial.legendre.leggauss(order)
    uv=np.array([(x,z) for x in nodes for z in nodes])
    wt=np.array([x*z*.25 for x in weights for z in weights])
    offsets=np.c_[uv[:,0]*c[47,1],np.full(len(uv),c[47,3]),uv[:,1]*c[47,2]]
    rgb=np.zeros(3);sensitive=0;rays=0
    for pr,ci in records:
        dc=pr[:3]-world;d2=dc@dc
        if not 1e-8<=d2<pr[3]**2 or ci[3]<=0:continue
        fall=(1-(d2/pr[3]**2)**2)**2
        emit=pr[:3]+offsets
        delta=emit-world
        dist=np.linalg.norm(delta,axis=1)
        active=(dist>1e-4)&(delta[:,1]>0)&(delta@normal>0)
        if not active.any():continue
        dirs=delta[active]/dist[active,None]
        incoming=ci[:3]*(ci[3]*fall*wt[active]*dirs[:,1]/np.maximum(dist[active]**2,.01))[:,None]
        k=len(dirs)
        energy=brdf(np.tile(base,(k,1)),np.full(k,metal),np.tile(normal,(k,1)),np.full(k,rough),np.tile(view,(k,1)),dirs,incoming)
        for j,(o,d,dist_j) in enumerate(zip(emit[active],-dirs,dist[active])):
            # The endpoint exclusion is numerical, not a shadow-map bias.
            hit=nearest_hit(o,d,dist_j,*geom);rays+=1
            if dist_j-.005<=hit<dist_j-.001:sensitive+=1
            if hit>=dist_j-.001:rgb+=energy[j]
    return rgb,rays,sensitive

def evaluate(capture,contacts,root,manifest,pairs=4):
    cap=Path(capture);contacts=Path(contacts)
    report=json.loads(contacts.read_text())
    if report["control_hdr_sha256"]!=digest(cap/"plane3.raw"):raise ValueError("unmatched GI-zero control")
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    if c[46,0]!=0 or c[47,0]!=4:raise ValueError("expected area policy 4 GI-zero")
    w,h=(1920,1080) if report["resolution"]=="1080p" else (1280,720)
    def read(name,dt,ch):return np.fromfile(cap/name,dt).reshape(h,w,ch)
    a=read("plane0.raw","u1",4).astype("f8")/255
    n=read("plane1.raw","<f2",4).astype("f8")
    d=read("plane2.raw","<f4",1)[...,0]
    hdr=read("plane3.raw","<f4",4)
    sun=read("visibility.raw","u1",4)[...,0].astype("f8")/255
    em=read("emission.raw","<f2",4).astype("f8")
    records=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    selected=[r for r in report["rows"] if r["mask"]=="BVG-LFX-011"]
    if not 1<=pairs<=len(selected):raise ValueError("invalid pair count")
    selected=[selected[i] for i in np.linspace(0,len(selected)-1,pairs,dtype=int)]
    scene=Scene(root,manifest);geom=geometry(scene);results={}
    for pair in selected:
        for key in ("pixel","outward_pixel"):
            x,y=pair[key]
            if (x,y) in results:continue
            if d[y,x]>=1 or em[y,x,3]>1:raise ValueError("invalid nonleaf receiver")
            ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
            pos=c[0,:3]+ray*(c[4,1]/(float(d[y,x])-c[4,0]))
            normal=n[y,x,:3];normal=normal/np.linalg.norm(normal);view=-ray/np.linalg.norm(ray)
            base=a[y,x,:3];metal=a[y,x,3];rough=n[y,x,3]
            fixed=brdf(base[None,:],np.array([metal]),normal[None,:],np.array([rough]),view[None,:],c[5,:3][None,:],(c[6,:3]*c[6,3])[None,:])[0]*sun[y,x]+em[y,x,:3]
            row={"pixel":[x,y],"world":pos.tolist(),"native":hdr[y,x,:3].tolist(),"sun_emission":fixed.tolist(),"orders":{}}
            for order in (2,4,8):
                local,rays,sensitive=integrate(pos,normal,base,metal,rough,view,records,c,order,geom)
                row["orders"][str(order)]={"direct":(fixed+local).tolist(),"local":local.tolist(),"rays":rays,"endpoint_sensitive":sensitive}
            row["demodulator"]=float(max(base@LUMA,.035))
            results[x,y]=row
    out=[]
    for pair in selected:
        first,second=[results[tuple(pair[k])] for k in ("pixel","outward_pixel")]
        def delta(order):
            vals=[r["native"] if order=="native" else r["orders"][order]["direct"] for r in (first,second)]
            return float(vals[0]@LUMA/first["demodulator"]-vals[1]@LUMA/second["demodulator"])
        out.append({"pixel":pair["pixel"],"outward_pixel":pair["outward_pixel"],"contrast":{k:delta(k) for k in ("native","2","4","8")}})
    return {"scope":__doc__,"pairs":out,"receivers":list(results.values()),"opaque_triangles":scene.total,"manifest_sha256":digest(manifest),"contacts_sha256":digest(contacts),"control_sha256":digest(cap/"plane3.raw")}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture");p.add_argument("contacts");p.add_argument("root");p.add_argument("manifest")
    p.add_argument("--pairs",type=int,default=4);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();r=evaluate(a.capture,a.contacts,a.root,a.manifest,a.pairs)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="receivers"},indent=2),flush=True)
