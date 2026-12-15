"""Offline evaluation of edge-concentrated barycentric lattices.

No runtime policy changes unless both calibration and fresh holdout improve.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_triangle_gi import lattice,HEADER,RECORD,STRIDE
from bvg_triangle_gi_audit import interpolate
from bvg_adaptive_triangle_gi import metrics,probes
from bvg_gi_contact_chart_audit import field_inputs
from visual_guardian_report import digest

def warp(uv,gamma):
    if not np.isfinite(gamma) or gamma<=0:raise ValueError("gamma")
    uv=np.asarray(uv,"f8")
    b=np.maximum(np.column_stack((1-uv.sum(1),uv)),0)**gamma
    return (b/b.sum(1,keepdims=True))[:,1:]

def evaluate(field,source,output):
    from bvg_oriented_gi import integrate_lobes
    f,params=field_inputs(field);t=np.fromfile(source,"<u4")
    meta=json.loads(Path(source).with_suffix(".json").read_text())
    if meta["output_sha256"]!=digest(source) or meta["field_sha256"]!=digest(field):raise ValueError("provenance")
    uv=probes()
    rng=np.random.default_rng(20261204);held=rng.random((384,2));held[held.sum(1)>1]=1-held[held.sum(1)>1]
    # additional near-edge interior probes, not only boundary nodes
    z=rng.random(192);eps=rng.uniform(.0001,.02,192)
    held=np.vstack((held,np.column_stack((z*(1-eps),eps)),np.column_stack((eps,z*(1-eps))),np.column_stack((z*(1-eps),(1-z)*(1-eps)))))
    rows=[]
    for i in range(int(t[2])):
        p=HEADER+RECORD*i;o,u,v,norm=t[p:p+12].view("<f4").astype("f8").reshape(4,3)
        n,off=map(int,t[p+12:p+14]);count=(n+1)*(n+2)//2;e=t[off:off+STRIDE*count].view("<f4").reshape(count,6,3)
        def integrate(q):
            pts=o+q[:,0,None]*u+q[:,1,None]*v
            return integrate_lobes(pts,np.broadcast_to(norm,pts.shape).copy(),256,.35,*params)
        ref=integrate(uv);href=integrate(held)
        candidates=[]
        for gamma in (1.,1.5,2.):
            a=e if gamma==1 else integrate(warp(lattice(n),gamma))
            m=metrics(interpolate(a,n,warp(uv,1/gamma)),ref)
            hm=metrics(interpolate(a,n,warp(held,1/gamma)),href)
            candidates.append({"gamma":gamma,"calibration":m,"holdout":hm})
        rows.append({"triangle":meta["sources"][i]["triangle"],"subdivisions":n,"candidates":candidates})
        print(rows[-1],flush=True)
    report={"scope":__doc__.strip(),"source_sha256":digest(source),"field_sha256":digest(field),"calibration_count":len(uv),"holdout_count":len(held),"rows":rows}
    with Path(output).open("x",encoding="utf-8") as file:json.dump(report,file,indent=2,allow_nan=False)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("field");p.add_argument("source");p.add_argument("output")
    a=p.parse_args();evaluate(a.field,a.source,a.output)
