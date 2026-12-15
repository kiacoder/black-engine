"""Export trusted V29 replay inputs; shading normals are a diagnostic surrogate."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_queue_classify import features,order
from bvg_pack_fallback_refinement import unpack
from bvg_traversal_telemetry import read
from visual_guardian_report import digest

def export(root,fieldpath,refpath,view,out):
    w,h,res=(1920,1080,"1080p") if view=="main" else (1280,720,"720p")
    root=Path(root);stem=f"v27_trace_{view}_{res}"
    cap=root/(stem+"_on")/"capture"
    audit=json.loads((root/(stem+"_audit")/"report.json").read_text())
    meta=json.loads(Path(refpath).with_suffix(".json").read_text())
    if not audit["passed"] or digest(cap/"traversal.raw")!=audit["fine_trace_sha256"]:raise ValueError("trace provenance")
    for f in ("plane1.raw","plane2.raw"):
        if digest(cap/f)!=audit["matched_inputs"][f]:raise ValueError("input provenance")
    if digest(fieldpath)!=meta["source_sha256"] or digest(refpath)!=meta["output_sha256"]:raise ValueError("field provenance")
    t,c,_=read(cap,w,h,"on");mask=t["calls"]>0
    y,x=np.where(mask);d=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w)[mask].astype("f8")
    dist=c[4,1]/(d-c[4,0]);pos=c[0,:3]+dist[:,None]*(c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3])
    norm=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4)[mask,:3].astype("f4")
    if not np.isfinite(pos).all() or not np.isfinite(norm).all() or np.any(np.linalg.norm(norm,axis=1)<.01):raise ValueError("receiver data")
    field=unpack(fieldpath);ref=np.fromfile(refpath,"<u4");f=field[0]
    q=order(features(pos,field,ref),"hybrid").astype("<u4")
    receivers=np.zeros((len(q),8),"<f4");receivers[:,:3]=pos;receivers[:,4:7]=norm
    with Path(out).open("xb") as file:
        np.array([0x42515231,len(f),len(ref),len(q)],"<u4").tofile(file)
        f.tofile(file);ref.tofile(file);receivers.tofile(file);q.tofile(file)
    print(view,len(q),digest(out))
if __name__=="__main__":
    p=argparse.ArgumentParser()
    for k in ("root","field","refinement"):p.add_argument(k,type=Path)
    p.add_argument("view",choices=("main","side","close"));p.add_argument("output",type=Path)
    a=p.parse_args();export(a.root,a.field,a.refinement,a.view,a.output)
