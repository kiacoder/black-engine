"""Bake edge-concentrated BTG2 lattices at fixed sample count.

Selection uses independently integrated calibration and holdout data.
Coplanar adjacent triangle pairs use the same symmetric warp exponent.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_triangle_gi import lattice,HEADER,RECORD,STRIDE
from bvg_triangle_warp_experiment import warp
from bvg_gi_contact_chart_audit import field_inputs
from visual_guardian_report import digest
def bake(field,source,experiment,output):
    from bvg_oriented_gi import integrate_lobes
    f,params=field_inputs(field);t=np.fromfile(source,"<u4");meta=json.loads(Path(source).with_suffix(".json").read_text())
    e=json.loads(Path(experiment).read_text())
    if meta["output_sha256"]!=digest(source) or e["source_sha256"]!=digest(source) or e["field_sha256"]!=digest(field) or meta["field_sha256"]!=digest(field):raise ValueError("provenance")
    # Selected per connected coplanar pair; same symmetric warp on common edges.
    modes={1158:2,1159:2,1186:1,1187:1}
    gammas={1:1.5,2:2.}
    head=HEADER+RECORD*int(t[2]);header=t[:head].copy();header[0]=0x42544732;payload=[]
    for i,src in enumerate(meta["sources"]):
        mode=modes[src["triangle"]];gamma=gammas[mode];r=e["rows"][i]
        if r["triangle"]!=src["triangle"]:raise ValueError("source order")
        base=next(q for q in r["candidates"] if q["gamma"]==1)
        candidate=next(q for q in r["candidates"] if q["gamma"]==gamma)
        if any(candidate[domain][key]>=base[domain][key] for domain in ("calibration","holdout") for key in ("max","p95","mean")):raise ValueError("candidate failed measured error improvement")
        p=HEADER+RECORD*i;o,u,v,norm=t[p:p+12].view("<f4").astype("f8").reshape(4,3);n=int(t[p+12])
        header[p+14]=mode;uv=warp(lattice(n),gamma);pts=o+uv[:,0,None]*u+uv[:,1,None]*v
        lobes=integrate_lobes(pts,np.broadcast_to(norm,pts.shape).copy(),256,.35,*params)
        if not np.isfinite(lobes).all() or np.any(lobes<0):raise ValueError("energy")
        payload.append(lobes.astype("<f4").view("<u4").ravel());src["warp_gamma"]=gamma
    result=np.concatenate((header,*payload))
    if len(result)!=len(t):raise ValueError("size")
    with Path(output).open("xb") as file:result.tofile(file)
    meta.update(scope=__doc__.strip(),prior_sha256=digest(source),output_sha256=digest(output),experiment_sha256=digest(experiment))
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(meta,file,indent=2)
    print("BTG2",meta["texels"],"samples",meta["bytes"],"bytes",flush=True)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("field");p.add_argument("source");p.add_argument("experiment");p.add_argument("output");a=p.parse_args()
    bake(a.field,a.source,a.experiment,a.output)
