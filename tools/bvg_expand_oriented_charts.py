"""Pack multiple source-derived oriented GI assets, preserving prior patch indices.

The V20 table is copied exactly, except for relocated payload offsets and
expanded bounds. Only new surfaces are integrated. No screen-space selection.
"""
import argparse,json,math
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from bvg_pack_oriented_charts import rectangles,MAGIC,HEADER,RECORD,STRIDE,MAX_PATCHES,MAX_TEXELS
from bvg_gi_contact_chart_audit import field_inputs,fnv
from bvg_xray import mesh,instances
from visual_guardian_report import digest

def expand(field,charts,root,manifest,prior,inventory,output,samples=256):
    if samples not in (64,128,256):raise ValueError("invalid samples")
    f,params=field_inputs(field);chart=np.fromfile(charts,"<u4")
    a=np.fromfile(prior,"<u4")
    if len(a)<32 or a[0]!=MAGIC or a[1]!=len(a) or not 1<=a[2]<=MAX_PATCHES or not 1<=a[3]<=MAX_TEXELS:
        raise ValueError("invalid prior")
    if list(a[4:8])!=fnv(f)+fnv(chart) or HEADER+RECORD*int(a[2])+STRIDE*int(a[3])!=len(a):
        raise ValueError("prior fingerprint or layout")
    meta=json.loads(Path(prior).with_suffix(".json").read_text())
    inv=json.loads(Path(inventory).read_text())
    if meta["output_sha256"]!=digest(prior) or meta["samples"]!=samples or meta["manifest_sha256"]!=digest(manifest) or inv["manifest_sha256"]!=digest(manifest):
        raise ValueError("unmatched provenance")
    if len(meta["sources"])!=int(a[2]):raise ValueError("prior source count")
    wanted={r["instance"]:r for r in inv["rows"]}
    if len(wanted)!=len(inv["rows"]):raise ValueError("duplicate instance")
    old_instances={r["instance"] for r in meta["sources"]}
    if not old_instances.issubset(wanted):raise ValueError("prior missing from inventory")
    rows=[];sources=list(meta["sources"]);seen=set()
    for i,name,path,off,scale in instances(root,manifest):
        if i not in wanted:continue
        row=wanted[i];seen.add(i)
        if name!=row["asset"] or scale<=0:raise ValueError("instance mismatch")
        if i in old_instances:
            subset=[s for s in sources if s["instance"]==i]
            if any(s["asset_sha256"]!=digest(path) for s in subset) or len(subset)!=row["patches"] or sum(s["width"]*s["height"] for s in subset)!=row["texels"]:raise ValueError("prior geometry changed")
            continue
        v,idx,_,mat=mesh(path)
        if mat.get("alphaMode","OPAQUE")!="OPAQUE":raise ValueError("unsupported alpha")
        v=v*scale+off
        # Same room-domain selection as inventory; preserve original triangle IDs.
        lo=np.array([1.56,32.76,-5.42]);hi=np.array([9.41,36.62,5.38])
        t=v[idx];ids=np.flatnonzero(((t.min(1)<=hi)&(t.max(1)>=lo)).all(1))
        rs=rectangles(v,idx[ids])
        if len(rs)!=row["patches"] or sum(r[4]*r[5] for r in rs)!=row["texels"]:raise ValueError("inventory geometry mismatch "+name)
        sha=digest(path)
        for o,u,vv,n,w,h,tri in rs:
            rows.append((o,u,vv,n,w,h));sources.append({"instance":i,"asset":name,"asset_sha256":sha,"triangles":[int(ids[t]) for t in tri]})
    if seen!=set(wanted) or not rows:raise ValueError("missing expansion instances")
    n=int(a[2])+len(rows);total=int(a[3])+sum(r[4]*r[5] for r in rows)
    if n>MAX_PATCHES or total>MAX_TEXELS:raise ValueError("budget exceeded")
    head=HEADER+RECORD*n;oldhead=HEADER+RECORD*int(a[2]);header=np.zeros(head,"<u4")
    header[:HEADER]=a[:HEADER];header[:4]=[MAGIC,head+STRIDE*total,n,total]
    header[HEADER:oldhead]=a[HEADER:oldhead]
    cursor=head
    for i in range(int(a[2])):
        q=HEADER+RECORD*i;w,h,off=map(int,a[q+12:q+15])
        if off!=cursor-head+oldhead or min(w,h)<2 or max(w,h)>256:raise ValueError("prior invalid offset")
        header[q+14]=cursor;cursor+=STRIDE*w*h
    if cursor!=head+len(a)-oldhead:raise ValueError("prior payload size")
    points=[];normals=[];corners=[]
    for i,(o,u,v,norm,w,h) in enumerate(rows,int(a[2])):
        q=HEADER+RECORD*i
        header[q:q+12]=np.concatenate((o,u,v,norm)).astype("<f4").view("<u4")
        header[q+12:q+15]=[w,h,cursor];cursor+=STRIDE*w*h
        o,u,v,norm=header[q:q+12].view("<f4").astype("f8").reshape(4,3)
        corners.extend((o,o+u,o+v,o+u+v))
        yy,xx=np.mgrid[:h,:w];p=o+xx.ravel()[:,None]/(w-1)*u+yy.ravel()[:,None]/(h-1)*v
        points.append(p);normals.append(np.broadcast_to(norm,p.shape).copy())
        sources[i].update(width=w,height=h,normal=norm.tolist(),origin=o.tolist(),u=u.tolist(),v=v.tolist())
    bounds=a[8:14].view("<f4").reshape(2,3).astype("f8")
    bounds[0]=np.minimum(bounds[0],np.min(corners,axis=0));bounds[1]=np.maximum(bounds[1],np.max(corners,axis=0))
    header[8:14]=bounds.astype("<f4").view("<u4").ravel()
    from bvg_oriented_gi import integrate_lobes
    e=integrate_lobes(np.concatenate(points),np.concatenate(normals),samples,.35,*params)
    if not np.isfinite(e).all() or np.any(e<0) or e.size!=STRIDE*(total-int(a[3])):raise ValueError("invalid expanded energy")
    result=np.concatenate((header,a[oldhead:],e.astype("<f4").view("<u4").ravel()))
    if len(result)!=cursor or len(result)!=int(header[1]):raise ValueError("length mismatch")
    with Path(output).open("xb") as file:result.tofile(file)
    report={"scope":__doc__.strip(),"patches":n,"texels":total,"old_patches":int(a[2]),"old_texels":int(a[3]),"samples":samples,"bytes":result.nbytes,"field_sha256":digest(field),"chart_sha256":digest(charts),"manifest_sha256":digest(manifest),"prior_sha256":digest(prior),"inventory_sha256":digest(inventory),"output_sha256":digest(output),"sources":sources}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print({k:v for k,v in report.items() if k!="sources"},flush=True)

if __name__=="__main__":
    with cli_failures("bvg_expand_oriented_charts"):
        p=argparse.ArgumentParser(description=__doc__)
        for k in ("field","charts","root","manifest","prior","inventory","output"):p.add_argument(k)
        p.add_argument("--samples",type=int,default=256);a=parse_cli(p,"bvg_expand_oriented_charts")
        expand(a.field,a.charts,a.root,a.manifest,a.prior,a.inventory,a.output,a.samples)
