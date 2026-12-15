"""Source-independent density selection for existing BTG1 triangle caches.

Nested lattice decimation preserves exact retained sample values. Choose
the coarsest subdivision whose six-lobe interpolation error is bounded on
every original node AND independent deterministic interior/edge probes.
This is a numerical approximation test, not physical GI ground truth.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_triangle_gi import lattice,MAGIC,HEADER,RECORD,STRIDE
from bvg_triangle_gi_audit import interpolate,lattice_index
from bvg_gi_contact_chart_audit import field_inputs,fnv
from visual_guardian_report import digest

def nested(e,n,k):
    if n%k:raise ValueError("not a nested lattice")
    return e[lattice_index(n,np.rint(lattice(k)*n).astype(int))]

def probes():
    rng=np.random.default_rng(20261203)
    uv=rng.random((256,2));uv[uv.sum(1)>1]=1-uv[uv.sum(1)>1]
    z=(np.arange(64)+.5)/64
    return np.vstack((uv,np.column_stack((z,z*0)),np.column_stack((z*0,z)),np.column_stack((z,1-z))))

def metrics(a,b):
    # Bound error in irradiance units, with a floor for dark lobes.
    err=np.max(abs(a-b)/np.maximum(.1,np.maximum(a,b)),axis=(1,2))
    return {"max":float(err.max()),"p95":float(np.percentile(err,95)),"mean":float(err.mean())}

def select(e,n,ref,uv,tolerance=.025):
    rows=[];full=metrics(interpolate(e,n,uv),ref)
    for k in [x for x in range(2,n+1) if n%x==0]:
        q=nested(e,n,k)
        nodes=metrics(interpolate(q,k,lattice(n)),e)
        held=metrics(interpolate(q,k,uv),ref)
        # A coarse candidate cannot materially worsen the existing full
        # lattice at the independent probes. Absolute threshold at old nodes.
        ok=nodes["max"]<=tolerance and held["max"]<=full["max"]+tolerance and held["p95"]<=full["p95"]+tolerance*.25
        rows.append({"subdivisions":k,"nodes":nodes,"probes":held,"accepted":ok})
        if ok:return k,q,rows,full
    return n,e,rows,full

def evaluate(field,source,oriented,charts,output):
    from bvg_oriented_gi import integrate_lobes
    f,params=field_inputs(field);t=np.fromfile(source,"<u4")
    if len(t)<32 or t[0]!=MAGIC or t[1]!=len(t) or list(t[4:8])!=fnv(np.fromfile(oriented,"<u4"))+fnv(np.fromfile(charts,"<u4")):raise ValueError("table provenance")
    meta=json.loads(Path(source).with_suffix(".json").read_text())
    if meta["output_sha256"]!=digest(source) or meta["field_sha256"]!=digest(field) or meta["samples"]!=256:raise ValueError("source provenance")
    head=HEADER+RECORD*int(t[2]);header=t[:head].copy();cursor=head;payload=[];rows=[]
    uv=probes()
    for i in range(int(t[2])):
        p=HEADER+RECORD*i;o,u,v,norm=t[p:p+12].view("<f4").astype("f8").reshape(4,3)
        n,off=map(int,t[p+12:p+14]);count=(n+1)*(n+2)//2
        e=t[off:off+STRIDE*count].view("<f4").reshape(count,6,3)
        pts=o+uv[:,0,None]*u+uv[:,1,None]*v
        ref=integrate_lobes(pts,np.broadcast_to(norm,pts.shape).copy(),256,.35,*params)
        k,q,attempts,full=select(e,n,ref,uv)
        header[p+12:p+14]=[k,cursor];data=q.astype("<f4").view("<u4").ravel();payload.append(data);cursor+=len(data)
        rows.append({"triangle":meta["sources"][i]["triangle"],"old_subdivisions":n,"new_subdivisions":k,"old_texels":count,"new_texels":len(q),"original_probe_error":full,"attempts":attempts})
        print(rows[-1],flush=True)
    header[1]=cursor;header[3]=(cursor-head)//STRIDE
    result=np.concatenate((header,*payload))
    with Path(output).open("xb") as file:result.tofile(file)
    report=dict(meta);report.update(scope=__doc__.strip(),prior_sha256=digest(source),output_sha256=digest(output),texels=int(header[3]),bytes=result.nbytes,old_texels=int(t[3]),independent_probes_per_triangle=len(uv),density_audit=rows)
    for i,r in enumerate(rows):report["sources"][i]["subdivisions"]=r["new_subdivisions"]
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2,allow_nan=False)
    print("texels",int(t[3]),"->",int(header[3]),flush=True)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("field","source","oriented","charts","output"):p.add_argument(k)
    a=p.parse_args();evaluate(a.field,a.source,a.oriented,a.charts,a.output)
