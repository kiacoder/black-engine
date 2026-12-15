"""Native pixel forensics and independent Station GLB geometry picking.
Supports the capture's single indexed triangle primitive, translation and uniform
scale. Picks are CPU geometry candidates, not GPU object IDs; alpha masks,
raster edge rules and normal-map shading can differ.
"""
import json
import struct
import io
from PIL import Image
from pathlib import Path
import numpy as np
from black_visual_guardian import Guardian, PROFILE

def mesh(path):
    data=Path(path).read_bytes()
    if len(data)<28 or len(data)>64*1024*1024:raise ValueError("GLB size")
    magic,version,length=struct.unpack_from("<4sII",data)
    if magic!=b"glTF" or version!=2 or length!=len(data):raise ValueError("GLB header")
    size,kind=struct.unpack_from("<I4s",data,12)
    if kind!=b"JSON":raise ValueError("GLB JSON")
    j=json.loads(data[20:20+size])
    off=20+size;size2,kind2=struct.unpack_from("<I4s",data,off)
    if kind2!=b"BIN\x00" or off+8+size2>len(data):raise ValueError("GLB BIN")
    binary=memoryview(data)[off+8:off+8+size2]
    if len(j["meshes"])!=1 or len(j["meshes"][0]["primitives"])!=1:raise ValueError("only one mesh primitive supported")
    p=j["meshes"][0]["primitives"][0]
    if p.get("mode",4)!=4:raise ValueError("triangles required")
    def acc(i):
        a=j["accessors"][i];v=j["bufferViews"][a["bufferView"]]
        dt=np.dtype({5126:"<f4",5125:"<u4",5123:"<u2",5121:"u1"}[a["componentType"]])
        n={"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4}[a["type"]]
        stride=v.get("byteStride",n*dt.itemsize);start=v.get("byteOffset",0)+a.get("byteOffset",0)
        if a.get("sparse") or v.get("buffer",0)!=0 or a["count"]>10_000_000 or stride<n*dt.itemsize:raise ValueError("accessor unsupported")
        return np.ndarray((a["count"],n),dtype=dt,buffer=binary,offset=start,strides=(stride,dt.itemsize)).copy()
    pos=acc(p["attributes"]["POSITION"]).astype("f8");idx=acc(p["indices"]).reshape(-1,3)
    uv=acc(p["attributes"]["TEXCOORD_0"]).astype("f8") if "TEXCOORD_0" in p["attributes"] else None
    if not len(pos) or not len(idx) or idx.max()>=len(pos) or not np.isfinite(pos).all() or (uv is not None and not np.isfinite(uv).all()):raise ValueError("invalid geometry")
    mat=dict(j.get("materials",[{}])[p.get("material",0)])
    texture=mat.get("pbrMetallicRoughness",{}).get("baseColorTexture")
    if texture:
        image=j["images"][j["textures"][texture["index"]]["source"]]
        view=j["bufferViews"][image["bufferView"]]
        start=view.get("byteOffset",0)
        with Image.open(io.BytesIO(binary[start:start+view["byteLength"]])) as im:
            mat["bvg_base_texture_size"]=list(im.size)
    return pos,idx,uv,mat

def instances(root,manifest):
    root=Path(root).resolve();rows=Path(manifest).read_text().splitlines();header=rows[0].split()
    if header[0]!="HORIZON_SCENE_V3":raise ValueError("unsupported manifest")
    n=int(header[1])
    if not 1<=n<=10000:raise ValueError("instance limit")
    for i,line in enumerate(rows[2:2+n]):
        name,x,y,z,s,_,_=line.split()
        path=(root/name).resolve()
        if not path.is_relative_to(root):raise ValueError("asset path outside root")
        yield i+1,name,path,np.array([float(x),float(y),float(z)]),float(s)

def ray_hits(pos,idx,origin,direction):
    # AABB broad phase; then vectorized Moller-Trumbore, two sided.
    lo,hi=pos.min(0),pos.max(0)
    inv=np.divide(1.,direction,out=np.zeros(3),where=abs(direction)>1e-14)
    zero=abs(direction)<=1e-14
    if np.any(zero&((origin<lo)|(origin>hi))):return None
    a,b=(lo-origin)*inv,(hi-origin)*inv
    enter=np.where(zero,-np.inf,np.minimum(a,b)).max();leave=np.where(zero,np.inf,np.maximum(a,b)).min()
    if leave<max(0,enter):return None
    v=pos[idx];e1=v[:,1]-v[:,0];e2=v[:,2]-v[:,0]
    p=np.cross(direction,e2);det=np.sum(e1*p,axis=1);valid=abs(det)>1e-12
    inv=np.divide(1.,det,out=np.zeros_like(det),where=valid)
    tvec=origin-v[:,0];u=np.sum(tvec*p,axis=1)*inv;q=np.cross(tvec,e1)
    vv=(q@direction)*inv;t=np.sum(e2*q,axis=1)*inv
    good=valid&(u>=-1e-8)&(vv>=-1e-8)&(u+vv<=1+1e-8)&(t>0)
    return t,u,vv,good

def pick(root,manifest,origin,direction,depth,cache=None):
    matches=[];cache={} if cache is None else cache
    for i,name,path,offset,scale in instances(root,manifest):
        if not np.isfinite(scale) or scale<=0:raise ValueError("invalid scale")
        if path not in cache:cache[path]=mesh(path)
        pos,idx,uv,mat=cache[path]
        o=(origin-offset)/scale;d=direction/scale
        hit=ray_hits(pos,idx,o,d)
        if hit is None:continue
        t,u,v,good=hit
        candidates=np.flatnonzero(good)
        if not len(candidates):continue
        # nearest and closest to actual raster depth are both useful.
        keys={int(candidates[np.argmin(t[candidates])]),int(candidates[np.argmin(abs(t[candidates]-depth))])}
        for k in keys:
            bary=np.array([1-u[k]-v[k],u[k],v[k]])
            tri=pos[idx[k]];gn=np.cross(tri[1]-tri[0],tri[2]-tri[0]);gn/=max(np.linalg.norm(gn),1e-30)
            matches.append({"instance_id":i,"asset":name,"triangle":k,"depth":float(t[k]),"depth_error":float(abs(t[k]-depth)),
                            "alpha_mode":mat.get("alphaMode","OPAQUE"),"geometric_normal":gn.tolist(),
                            "uv":(bary@uv[idx[k]]).tolist() if uv is not None else None,"barycentric":bary.tolist()})
    return sorted(matches,key=lambda q:q["depth_error"])[:8]

def inspect(capture,resolution,x,y,root=None,manifest=None,cache=None):
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    if not 0<=x<w or not 0<=y<h:raise ValueError("pixel outside capture")
    g=Guardian(capture,json.loads(PROFILE.read_text()),w,h)
    c=g.camera().astype("f8");ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
    fields=[("material","plane0.raw","u1",4),("normal_roughness","plane1.raw","<f2",4),("depth","plane2.raw","<f4",1),
            ("opaque_hdr","plane3.raw","<f4",4),("sun_visibility","visibility.raw","u1",4),("emission_leaf","emission.raw","<f2",4),
            ("glass_tint","glass_tint.raw","<f2",4),("glass_depth","glass_depth.raw","<f4",1),("glass_hdr","glass_hdr.raw","<f4",4),("display","display.raw","u1",4)]
    values={}
    for k,f,dt,n in fields:
        if (g.root/f).is_file(): values[k]=g.array(f,dt,n)[y,x].astype(float).tolist()
    depth=values["opaque_hdr"][3];pos=c[0,:3]+ray*depth
    out={"pixel":[x,y],"resolution":resolution,"world_position":pos.tolist() if depth>0 else None,"buffers":values,
         "scope":"CPU geometry candidates; not instrumented GPU IDs"}
    if root and manifest and depth>0:
        candidates=pick(root,manifest,c[0,:3],ray,depth,cache)
        out["geometry_candidates"]=candidates
        out["depth_matched_opaque"]=[a for a in candidates if a["alpha_mode"]!="BLEND" and a["depth_error"]<=max(.002,depth*2e-5)]
    return out
