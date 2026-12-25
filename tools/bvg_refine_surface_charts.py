"""Refine complete authored planar GI charts within the existing runtime ABI.

No screen-space edits. Keep chart order, world bounds, metadata and all
unselected irradiance records exactly intact. Reintegrate selected charts
with a higher spatial density and deterministic 256-sample finite support.
"""
import argparse,json,math,time
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_gi_contact_chart_audit import field_inputs,fnv

def plan(table,scales):
    if len(table)<64 or table[0]!=0x42534733 or table[1]!=len(table) or not 6<=table[2]<=192:
        raise ValueError("invalid BSG3 field")
    count=int(table[2]);head=4+10*count;meta=head+4*int(table[3])
    if meta+141!=len(table):raise ValueError("invalid chart payload")
    if not scales or any(i<0 or i>=count or not math.isfinite(s) or not 1<=s<=8 for i,s in scales.items()):
        raise ValueError("invalid refinement selection")
    cursor=head;rows=[];total=0
    for i in range(count):
        q=4+10*i;face,w,h,off=map(int,table[q:q+4])
        if off!=cursor or face>5 or min(w,h)<2 or max(w,h)>512 or cursor+4*w*h>meta:raise ValueError("invalid chart record")
        scale=scales.get(i,1)
        nw,nh=(math.ceil((v-1)*scale)+1 for v in (w,h))
        if max(nw,nh)>512:raise ValueError("dimension limit")
        rows.append((i,q,face,w,h,off,nw,nh));cursor+=4*w*h;total+=nw*nh
    if cursor!=meta or total>300000 or head+4*total+141>1300000:raise ValueError("chart budget exceeded")
    return rows,head,meta,total

def refine(field,source,output,scales,samples):
    if samples not in (64,128,256):raise ValueError("invalid sample count")
    from bvg_bake_filtered_probes import integrate
    start=time.monotonic();table=np.fromfile(source,"<u4")
    rows,head,meta,total=plan(table,scales)
    f,params=field_inputs(field)
    if list(table[meta:meta+2])!=fnv(f):raise ValueError("probe field fingerprint mismatch")
    newhead=table[:head].copy();newhead[1]=head+4*total+141;newhead[3]=total
    payload=[];cursor=head;changes=[]
    for i,q,face,w,h,off,nw,nh in rows:
        newhead[q+1:q+4]=[nw,nh,cursor]
        if i not in scales:
            data=table[off:off+4*w*h].copy()
        else:
            plane,*bounds=table[q+4:q+9].view("<f4").astype("f8")
            lo,hi=np.array(bounds[:2]),np.array(bounds[2:]);axis=face//2;uv=[j for j in range(3) if j!=axis]
            if np.any(hi<=lo):raise ValueError("invalid chart bounds")
            yy,xx=np.mgrid[:nh,:nw];pts=np.empty((nw*nh,3),"f8");pts[:,axis]=plane
            pts[:,uv[0]]=lo[0]+(hi[0]-lo[0])*xx.ravel()/(nw-1)
            pts[:,uv[1]]=lo[1]+(hi[1]-lo[1])*yy.ravel()/(nh-1)
            e=integrate(pts,np.full(len(pts),face,"i8"),samples,.35,*params)
            if not np.isfinite(e).all() or np.any(e<0):raise ValueError("invalid refined energy")
            v=np.ones((len(pts),4),"<f4");v[:,:3]=e;data=v.view("<u4").ravel()
            changes.append({"chart":i,"old_size":[w,h],"new_size":[nw,nh],"new_texels":nw*nh-w*h})
            get_logger("bvg_refine_surface_charts").debug("refined %s %sx%s -> %sx%s",i,w,h,nw,nh)
        payload.append(data);cursor+=len(data)
    result=np.concatenate((newhead,*payload,table[meta:]))
    if len(result)!=int(result[1]):raise ValueError("result size")
    plan(result,{0:1})
    with Path(output).open("xb") as file:result.tofile(file)
    report={"scope":__doc__.strip(),"old_texels":int(table[3]),"new_texels":total,"samples":samples,"changes":changes,
            "seconds":time.monotonic()-start,"source_sha256":digest(source),"field_sha256":digest(field),"output_sha256":digest(output)}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print(json.dumps(report,indent=2),flush=True)

if __name__=="__main__":
    with cli_failures("bvg_refine_surface_charts"):
        p=argparse.ArgumentParser(description=__doc__);p.add_argument("field");p.add_argument("source");p.add_argument("output")
        p.add_argument("--chart",action="append",required=True);p.add_argument("--samples",type=int,default=256)
        a=parse_cli(p,"bvg_refine_surface_charts");scales={}
        for s in a.chart:
            i,v=s.split(":");i=int(i)
            if i in scales:raise ValueError("duplicate chart")
            scales[i]=float(v)
        refine(a.field,a.source,a.output,scales,a.samples)
