"""Native generated GLB test worlds, deterministic seed and metamorphic controls.
No Station assets needed. Direct-only Vulkan fixture, not a GI/SSR quality gate.
"""
import json
import struct
import time
import subprocess
from pathlib import Path
import numpy as np
from PIL import Image
from run_visual_guardian import gpu_temperature
from black_visual_guardian import Guardian
from bvg_native_oracle import brdf
from bvg_oracle import unit

def box_glb(path,half,color,roughness,metallic):
    pos=[];normal=[];uv=[];indices=[]
    for axis in range(3):
        for sign in (-1,1):
            n=np.zeros(3);n[axis]=sign
            u=np.zeros(3);u[(axis+1)%3]=1
            v=np.cross(n,u)
            center=n*half[axis]
            u*=half[(axis+1)%3];v*=half[(axis+2)%3]
            start=len(pos)
            pos.extend([center-u-v,center+u-v,center+u+v,center-u+v])
            normal.extend([n]*4);uv.extend([[0,0],[1,0],[1,1],[0,1]])
            indices.extend([start,start+1,start+2,start,start+2,start+3])
    arrays=[np.array(pos,"<f4"),np.array(normal,"<f4"),np.array(uv,"<f4"),np.array(indices,"<u4")]
    views=[];accessors=[];raw=b""
    for i,a in enumerate(arrays):
        b=a.tobytes();views.append({"buffer":0,"byteOffset":len(raw),"byteLength":len(b)})
        accessor={"bufferView":i,"componentType":5125 if i==3 else 5126,"count":len(a),"type":["VEC3","VEC3","VEC2","SCALAR"][i]}
        if i==0:accessor.update(min=a.min(0).tolist(),max=a.max(0).tolist())
        accessors.append(accessor);raw+=b
    j={"asset":{"version":"2.0"},"buffers":[{"byteLength":len(raw)}],"bufferViews":views,"accessors":accessors,
       "materials":[{"doubleSided":True,"pbrMetallicRoughness":{"baseColorFactor":[*color,1],"roughnessFactor":roughness,"metallicFactor":metallic}}],
       "meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],
       "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    b=json.dumps(j,separators=(",",":")).encode();b+=b" "*((-len(b))%4)
    path.write_bytes(struct.pack("<4sII",b"glTF",2,28+len(b)+len(raw))+struct.pack("<I4s",len(b),b"JSON")+b+struct.pack("<I4s",len(raw),b"BIN\x00")+raw)

def create(root,seed,contact=False):
    root.mkdir();rng=np.random.default_rng(seed)
    box_glb(root/"floor.glb",[5,.1,5],[.45,.45,.45],.85,0)
    box_glb(root/"a.glb",[.65,.65,.65],rng.uniform(.1,.8,3).tolist(),.7,0)
    box_glb(root/"b.glb",[.45,.75,.45],rng.uniform(.1,.8,3).tolist(),.25,.5)
    gap=0 if contact else .02
    objects=["floor.glb 0 -0.1 2 1 1 0",f"a.glb -1 {0.65+gap} 1 1 1 0",f"b.glb 1.1 {0.75+gap} 2 1 1 0"]
    lights=[[0,3,-2,1,.8,.7,12,8],[2,2,2,.4,.7,1,6,6]]
    for name,mult,order in [("base",1,objects),("scaled",2,objects),("reordered",1,objects[::-1])]:
        lines=["HORIZON_SCENE_V3 3",f"0 2 -5 0 0.6 1 60 0.12 45 45 {10*mult} clear",*order,str(len(lights))]
        for light in lights:
            l=list(light);l[6]*=mult;lines.append(" ".join(map(str,l)))
        (root/(name+".txt")).write_text("\n".join(lines)+"\n")

def direct_oracle(cap):
    g=Guardian(cap,{},1280,720)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    d=g.array("plane2.raw","<f4",1)[:,:,0];yy,xx=np.nonzero(d<1)
    if len(xx)<1000:raise ValueError("insufficient coverage")
    a=g.array("plane0.raw","u1",4)[yy,xx].astype("f8")/255
    n0=g.array("plane1.raw","<f2",4)[yy,xx].astype("f8")
    n=unit(n0[:,:3]);z=c[4,1]/(d[yy,xx].astype("f8")-c[4,0])
    ray=c[3,:3]+((xx+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((yy+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
    v=unit(-ray);p=c[0,:3]+ray*z[:,None]
    expected=brdf(a[:,:3],a[:,3],n,n0[:,3],v,np.broadcast_to(c[5,:3],n.shape),c[6,:3]*c[6,3])
    records=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    for pr,ci in records:
        delta=pr[:3]-p;d2=np.sum(delta*delta,axis=1)
        fall=np.maximum(1-(d2/pr[3]**2)**2,0)
        incoming=ci[:3]*(ci[3]*fall**2/np.maximum(d2,.01))[:,None]
        expected+=brdf(a[:,:3],a[:,3],n,n0[:,3],v,unit(delta),incoming)*(d2>=1e-8)[:,None]
    actual=g.array("plane3.raw","<f4",4)[yy,xx,:3]
    error=np.max(abs(expected-actual)/np.maximum(.1,np.maximum(expected,actual)),axis=1)
    return {"pixels":len(xx),"bad":int((error>.003).sum()),"max_scaled_error":float(error.max()),"pass":bool(np.isfinite(error).all() and (error<=.003).all())}

def native_lab(engine,out,seed=1,contact=False):
    out=Path(out).resolve();out.mkdir(parents=True,exist_ok=False)
    exe=Path(engine).resolve()/"build/Release/black_scene_pbr_capture.exe"
    if not exe.is_file():raise ValueError("native capture executable missing")
    root=out/"world";create(root,seed,contact)
    rows=[];temps=[];reason=None
    for name in ("base","scaled","reordered"):
        t=gpu_temperature();temps.append(t)
        if t>70:reason="GPU preflight exceeds 70 C";break
        cap=out/name;log=out/(name+".log")
        with log.open("w") as f:
            p=subprocess.Popen([str(exe),str(root),str(root/(name+".txt")),str(cap),"720p","--mips","--gpu-axis","--repair-winding"],stdout=f,stderr=subprocess.STDOUT)
            start=time.monotonic()
            try:
                while p.poll() is None:
                    t=gpu_temperature();temps.append(t)
                    if t>=83 or time.monotonic()-start>120:
                        reason="thermal or time cutoff";break
                    time.sleep(.75)
            finally:
                if p.poll() is None:p.kill();p.wait()
        if reason:break
        if p.returncode or "PASS scene material GBuffer" not in log.read_text(errors="replace"):
            reason="native capture failure: "+name;break
        r=direct_oracle(cap);r["variant"]=name;rows.append(r)
        h=np.fromfile(cap/"plane3.raw","<f4").reshape(720,1280,4)
        rgb=h[:,:,:3];rgb=rgb/(1+rgb)
        Image.fromarray(np.rint(np.clip(rgb,0,1)**(1/2.2)*255).astype("u1")).save(cap/"preview.png")
    checks=[]
    if not reason:
        base=out/"base";a=np.fromfile(base/"plane3.raw","<f4").reshape(-1,4)
        for name,factor in [("scaled",2),("reordered",1)]:
            p=out/name;b=np.fromfile(p/"plane3.raw","<f4").reshape(-1,4)
            exact=all((base/f).read_bytes()==(p/f).read_bytes() for f in ("plane0.raw","plane1.raw","plane2.raw"))
            err=np.max(abs(b[:,:3]-factor*a[:,:3])/np.maximum(.1,abs(b[:,:3])))
            diff=np.any(a[:,3:]!=b[:,3:],axis=1)|np.any(b[:,:3]!=factor*a[:,:3],axis=1)
            Image.fromarray(diff.reshape(720,1280).astype("u1")*255).save(out/(name+"_diff.png"))
            checks.append({"variant":name,"changed_pixels":int(diff.sum()),"geometry_exact":exact,"max_scaled_error":float(err),"pass":bool(exact and err<1e-5 and np.array_equal(a[:,3],b[:,3]))})
    report={"scope":"native generated direct-only scene; actual GPU, independent FP64 all-light oracle","seed":seed,"contact":contact,"variants":rows,
            "metamorphic":checks,"temperatures_c":temps,"incomplete":reason,"passed":not reason and all(x["pass"] for x in rows+checks)}
    (out/"native_lab.json").write_text(json.dumps(report,indent=2))
    return report
