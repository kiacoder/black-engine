"""V29: pre-traversal GI field cost classification on archived fallback masks."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_queue_workload import slots,raster_slots
from bvg_traversal_telemetry import read
from bvg_pack_fallback_refinement import unpack
from visual_guardian_report import digest

def features(pos,field,refine=None):
    f,dims,sub,tab,_,_,_,origin,spacing,_=field
    u=(pos-origin)/spacing
    edge=np.any((u<0)|(u>dims-1),axis=1)
    u=np.clip(u,0,dims-1);cell=np.minimum(u.astype("i8"),dims-2)
    frac=u-cell;sf=frac*8;sc=np.minimum(sf.astype("i8"),7)
    si=cell*8+sc
    idx=(si[:,2]*sub[1]+si[:,1])*sub[0]+si[:,0]
    child=np.minimum(((sf-sc)*2).astype("i8"),1)@np.array([1,2,4])
    start=int(f[4])+96*int(f[5])
    cert=f[start+idx].copy();cert[edge]=0
    rays=idx[:,None]*8+np.arange(8)
    counts=tab[rays,1].astype("u8")
    sentinel=counts==0xffffffff
    if refine is not None:
        m=refine[8:8+int(refine[2])][rays]
        ids=np.where(m>0,m-1,0).astype("i8")
        e=8+int(refine[2])+16*ids+2*child[:,None]+1
        counts=np.where((m>0)&~sentinel,refine[e],counts)
    bits=(np.arange(8)[:,None]>>np.arange(3))&1
    weights=np.prod(np.where(bits[None,:,:],frac[:,None,:],1-frac[:,None,:]),axis=2)
    unknown=(((cert[:,None]>>(2*np.arange(8)))&3)==0)&(weights>0)
    full=np.sum(sentinel&unknown,axis=1)
    bounded=np.sum(np.where(unknown&~sentinel,counts,0),axis=1)
    return dict(full=full,bounded=bounded,unknown=unknown.sum(axis=1),edge=edge,cell=idx)

def order(feat,policy):
    n=len(feat["full"]);identity=np.arange(n)
    if policy=="row":return identity
    if policy=="cell":return np.argsort(feat["cell"],kind="stable")
    if policy=="cost":return np.lexsort((identity,feat["bounded"]//16,feat["full"]))
    if policy=="hybrid":return np.lexsort((identity,feat["cell"],feat["bounded"]//32,feat["full"],feat["edge"]))
    raise ValueError(policy)

def evaluate(root,fieldpath,refpath):
    root=Path(root);field=unpack(fieldpath);ref=np.fromfile(refpath,"<u4")
    meta=json.loads(Path(refpath).with_suffix(".json").read_text())
    if meta["source_sha256"]!=digest(fieldpath) or meta["output_sha256"]!=digest(refpath):raise ValueError("field provenance")
    reports={}
    for view,res,w,h in (("main","1080p",1920,1080),("side","720p",1280,720),("close","720p",1280,720)):
        stem=f"v27_trace_{view}_{res}"
        audit=json.loads((root/(stem+"_audit")/"report.json").read_text())
        if not audit["passed"]:raise ValueError("trace audit")
        reports[view]={}
        for mode,hkey in (("reference","reference_trace_sha256"),("on","fine_trace_sha256")):
            cap=root/(stem+"_"+mode)/"capture"
            if digest(cap/"traversal.raw")!=audit[hkey] or digest(cap/"plane2.raw")!=audit["matched_inputs"]["plane2.raw"]:raise ValueError("trace provenance")
            t,c,_=read(cap,w,h,mode)
            active=t["calls"]>0;y,x=np.where(active)
            d=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w)[active].astype("f8")
            dist=c[4,1]/(d-c[4,0])
            pos=c[0,:3]+dist[:,None]*(c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3])
            feat=features(pos,field,ref if mode=="on" else None)
            v=t["full"].astype("u8")+t["cached"];tri=t["triangles"]
            r={"queued":len(x),"full_count_prediction_matches":int((feat["full"]==t["full_calls"][active]).sum()),"edge_receivers":int(feat["edge"].sum()),"policies":{}}
            for policy in ("row","cell","cost","hybrid"):
                o=order(feat,policy)
                if not np.array_equal(np.sort(o),np.arange(len(x))):raise ValueError("not a permutation")
                r["policies"][policy]={k:{"slots":slots(a[active][o]),"raster_ratio":slots(a[active][o])/raster_slots(a)} for k,a in (("nodes",v),("triangles",tri))}
            reports[view][mode]=r
    return {"scope":__doc__,"limitations":["membership from actual archived trace, not independently classified","FP64 receiver reconstruction; edge narrow certificate not reproduced","no GPU timing or hardware subgroup model"],"views":reports}

if __name__=="__main__":
    p=argparse.ArgumentParser()
    for k in ("root","field","refinement","output"):p.add_argument(k,type=Path)
    a=p.parse_args();r=evaluate(a.root,a.field,a.refinement)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for view,modes in r["views"].items():
        for mode,m in modes.items():print(view,mode,m["full_count_prediction_matches"],"/",m["queued"],[(k,round(v["nodes"]["raster_ratio"],4)) for k,v in m["policies"].items()])
