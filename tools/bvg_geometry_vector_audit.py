"""V43 packed BVH layout proof for a read-only uvec4 alias; not a bandwidth benchmark."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_traversal_telemetry import read
from visual_guardian_report import digest
def validate(f):
    if f.ndim!=1 or len(f)<20 or int(f[2])!=16:raise ValueError("geometry base")
    n,t,tri=int(f[16]),int(f[17]),int(f[18])
    end=16+int(f[3])
    if not n or not t or tri!=4+12*n or end!=16+tri+12*t or end>len(f) or end%4:raise ValueError("aligned geometry layout")
    words=f[:end].reshape(-1,4)
    node=words[5:5+3*n].reshape(n,3,4)
    triangles=words[(16+tri)//4:end//4].reshape(t,3,4)
    if not np.array_equal(node.reshape(-1),f[20:16+tri]) or not np.array_equal(triangles.reshape(-1),f[16+tri:end]):raise ValueError("alias bits")
    lo=node[:,0,:3].copy().view("<f4");hi=node[:,1,:3].copy().view("<f4")
    if np.any(~np.isfinite(lo)) or np.any(~np.isfinite(hi)) or np.any(lo>hi) or np.any(~np.isfinite(triangles[:,:,:3].copy().view("<f4"))):raise ValueError("finite bounds")
    count=node[:,1,3].astype("u8");first=node[:,0,3].astype("u8");escape=node[:,2,0].astype("u8")
    if np.any(escape<=np.arange(n)) or np.any(escape>n) or np.any((count>0)&(first+count>t)):raise ValueError("metadata")
    return {"node_count":n,"triangle_count":t,"geometry_prefix_bytes":end*4,"vector_stride_bytes":16,"node_stride_bytes":48,"triangle_stride_bytes":48,"node_words_exact":True,"triangle_words_exact":True}
def evaluate(root,field):
    root,field=Path(root),Path(field)
    out={"field_sha256":digest(field),"layout":validate(np.fromfile(field,"<u4")),"views":{}}
    for v,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        cap=root/f"v27_trace_{v}_{res}_on/capture";a=json.loads((root/f"v27_trace_{v}_{res}_audit/report.json").read_text())
        if not a["passed"] or digest(cap/"traversal.raw")!=a["fine_trace_sha256"]:raise ValueError("trace provenance")
        q,_,_=read(cap,w,h,"on")
        nodes=int((q["full"]+q["cached"]).sum(dtype="u8"));tri=int(q["triangles"].sum(dtype="u8"))
        out["views"][v]={"node_visits":nodes,"triangle_tests":tri,"bounds_xyz_scalar_words":nodes*6,"triangle_xyz_scalar_words":tri*9,"bounds_vec4_elements":nodes*2,"triangle_vec4_elements":tri*3}
    return out
if __name__=="__main__":
    p=argparse.ArgumentParser()
    for k in ("root","field","output"):p.add_argument(k,type=Path)
    a=p.parse_args();r=evaluate(a.root,a.field)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps(r,indent=2))
