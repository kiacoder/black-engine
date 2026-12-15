"""Rank held-out GI review receivers by measured regional transport error.

Deterministic spatial stratification; only source-matched opaque diffuse
receivers inside the regional field. Ranking suggests geometry for further
investigation, not a physical defect certificate or automatic repair.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_gi_contact_chart_audit import field_inputs
from bvg_xray import pick
from bvg_lighting import LUMA
from visual_guardian_report import digest
from bvg_holdout_view import check_pose
from bvg_chart_delta_audit import FILES

def stratify(mask,limit):
    if not 1<=limit<=64:raise ValueError("sample budget")
    h,w=mask.shape;ys,xs=np.where(mask);groups={}
    for y,x in zip(ys,xs):
        groups.setdefault((int(y)//90,int(x)//160),[]).append((int(x),int(y)))
    # one spatially central point per occupied tile; prefer dense tiles
    ordered=sorted(groups.items(),key=lambda kv:(-len(kv[1]),kv[0]))
    return [v[len(v)//2] for _,v in ordered[:limit]]

def evaluate(cap,zero,audit,field,root,manifest,limit):
    cap,zero,audit=map(Path,(cap,zero,audit));r=json.loads((audit/"report.json").read_text())
    for f,v in r["matched_inputs"].items():
        if digest(cap/f)!=v or (f!="camera.raw" and digest(zero/f)!=v):raise ValueError("capture mismatch")
    w,h=(1280,720) if r["resolution"]=="720p" else (1920,1080)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4);check_pose(c,r["view"])
    cc=np.fromfile(zero/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if not np.array_equal(c0,cc):raise ValueError("control")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(cap,"plane3.raw","<f4",4);z=read(zero,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth")
    mat=read(cap,"plane0.raw","u1",4);normal=read(cap,"plane1.raw","<f2",4)
    mask=np.asarray(Image.open(audit/"BVG-LFX-010.png").convert("L"))>0
    if mask.shape!=(h,w) or int(mask.sum())!=r["review"]["BVG-LFX-010"]["pixels"]:raise ValueError("mask")
    f,params=field_inputs(field)
    origin=f[8:11].view("<f4");spacing=f[12:15].view("<f4");packed=int(f[15]);dims=np.array([packed&255,(packed>>8)&255,(packed>>16)&255])
    rows=[];skipped=[];cache={}
    for x,y in stratify(mask,limit):
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        pos=c[0,:3]+ray*float(a[y,x,3])
        if pos[0]>c[46,1] or np.any(pos<origin-.03) or np.any(pos>origin+spacing*(dims-1)+.03):
            skipped.append({"pixel":[x,y],"reason":"outside regional indoor model"});continue
        hits=pick(root,manifest,c[0,:3],ray,float(a[y,x,3]),cache)
        hit=next((v for v in hits if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002 and min(v["barycentric"])>1e-5),None)
        if hit is None:skipped.append({"pixel":[x,y],"reason":"no unambiguous source match"});continue
        sn=normal[y,x,:3].astype("f8");sn/=np.linalg.norm(sn)
        gn=np.array(hit["geometric_normal"]);gn/=np.linalg.norm(gn)
        if gn@sn<0:gn=-gn
        material=mat[y,x].astype("f8")/255
        factor=material[:3]*(1-material[3])/np.pi
        den=max(float(material[:3]@LUMA),.035)
        gi=float((a[y,x,:3].astype("f8")-z[y,x,:3])@LUMA/den)
        rows.append({"pixel":[x,y],"position":pos.tolist(),"geometric":gn.tolist(),"shading":sn.tolist(),"factor":factor.tolist(),"den":den,"native_gi":gi,"source":hit})
    if not rows:raise ValueError("no source-matched receivers")
    from bvg_oriented_gi import integrate_oriented
    ref=integrate_oriented(np.array([q["position"] for q in rows]),np.array([q["geometric"] for q in rows]),np.array([q["shading"] for q in rows]),256,.35,*params)
    ranks={}
    for i,q in enumerate(rows):
        value=float((ref[i]*q["factor"])@LUMA/q["den"])
        q["reference_gi"]=value;q["absolute_error"]=abs(q["native_gi"]-value)
        s=q["source"];key=(s["instance_id"],s["asset"],s["triangle"])
        rnk=ranks.setdefault(key,{"instance":key[0],"asset":key[1],"triangle":key[2],"samples":0,"max_absolute_error":0.})
        rnk["samples"]+=1;rnk["max_absolute_error"]=max(rnk["max_absolute_error"],q["absolute_error"])
    return {"scope":__doc__.strip(),"view":r["view"],"resolution":r["resolution"],"matched_samples":len(rows),"skipped":skipped,"ranked_sources":sorted(ranks.values(),key=lambda q:-q["max_absolute_error"]),"rows":rows,"manifest_sha256":digest(manifest),"field_sha256":digest(field),"audit_sha256":digest(audit/"report.json"),"hdr_sha256":digest(cap/"plane3.raw")}
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("capture","control","audit","field","root","manifest"):p.add_argument(k,type=Path)
    p.add_argument("--limit",type=int,default=24);p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=evaluate(a.capture,a.control,a.audit,a.field,a.root,a.manifest,a.limit)
    with a.output.open("x",encoding="utf-8") as file:json.dump(r,file,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2),flush=True)
