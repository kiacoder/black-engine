"""V54: measure per-view receiver coverage of every baked planar GI chart."""
import argparse,json
from pathlib import Path
import numpy as np
from verify_bvg_mesh_chart import chart_lookup
from visual_guardian_report import digest
def evaluate(charts,captures,output):
    table=np.fromfile(charts,"<u4");count=int(table[2]);total=int(table[3])
    if len(table)!=4+10*count+4*total+141:raise ValueError("BSG3 field size")
    records=[]
    for i in range(count):
        q=4+10*i;face,w,h,off=map(int,table[q:q+4]);plane=float(table[q+4:q+5].view("<f4")[0])
        bounds=table[q+5:q+9].view("<f4").astype("f8").tolist()
        records.append({"chart":i,"face":face,"size":[w,h],"texels":w*h,"plane":plane,"bounds":bounds})
    usage={i:{"main":0,"side":0,"close":0} for i in range(count)}
    for view,cap,res in captures:
        cap=Path(cap);w,h=(1920,1080) if res=="1080p" else (1280,720)
        c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
        hdr=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4)
        depth=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w)
        mat=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4).astype("f8")
        em=np.fromfile(cap/"emission.raw","<f2").reshape(h,w,4).astype("f8")
        n=mat[:,:,:3];n/=np.maximum(np.linalg.norm(n,axis=2,keepdims=True),1e-30)
        valid=(depth<1)&(em[:,:,3]<=1)
        y,x=np.nonzero(valid)
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
        pos=c[0,:3]+hdr[y,x,3,None]*ray
        idx,_=chart_lookup(charts,pos,n[y,x])
        hit=idx[idx>=0]
        counts=np.bincount(hit,minlength=count)
        for i,v in enumerate(counts):usage[i][view]=int(v)
        print(view,"valid",len(y),"charted",len(hit),flush=True)
    for r in records:r["usage"]=usage[r["chart"]];r["total_usage"]=sum(r["usage"].values())
    unused=[r for r in records if r["total_usage"]==0]
    low=sorted(records,key=lambda r:r["total_usage"])[:25]
    out={"chart_sha256":digest(charts),"chart_count":count,"texels":total,"unused_chart_count":len(unused),
         "unused_texels":sum(r["texels"] for r in unused),"unused_charts":unused,"lowest_coverage":low,
         "records":records,"scope":"receiver chart hits across three authored camera views; not a proof of global scene non-use"}
    with Path(output).open("x",encoding="utf-8") as f:json.dump(out,f,indent=2,allow_nan=False)
    print("unused charts",len(unused),"texels",out["unused_texels"],"lowest",[(r["chart"],r["texels"],r["total_usage"]) for r in low])
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("charts");p.add_argument("main");p.add_argument("side");p.add_argument("close");p.add_argument("--output",required=True);a=p.parse_args()
    evaluate(a.charts,(("main",Path(a.main),"1080p"),("side",Path(a.side),"720p"),("close",Path(a.close),"720p")),a.output)
