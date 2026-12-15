"""Compare sharp-boundary witness contrast to oriented integration at source receivers."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_gi_contact_chart_audit import field_inputs
from bvg_lighting import LUMA
from visual_guardian_report import digest

def evaluate(capture,witness,field):
    cap=Path(capture);r=json.loads(Path(witness).read_text())
    if digest(cap/"plane3.raw")!=r["new_hdr_sha256"]:raise ValueError("unmatched HDR")
    w,h=(1280,720) if r["resolution"]=="720p" else (1920,1080)
    _,params=field_inputs(field)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    a=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4);n=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4)
    m=np.fromfile(cap/"plane0.raw","u1").reshape(h,w,4)
    unique={tuple(v["pixel"]):v for q in r["rows"] for v in q["witness"] if v["source"] is not None}
    xy=np.array(list(unique));x,y=xy.T
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
    pos=c[0,:3]+a[y,x,3,None]*ray
    sn=n[y,x,:3].astype("f8");sn/=np.linalg.norm(sn,axis=1,keepdims=True)
    gn=np.array([v["source"]["geometric_normal"] for v in unique.values()]);gn/=np.linalg.norm(gn,axis=1,keepdims=True);gn[(gn*sn).sum(1)<0]*=-1
    mat=m[y,x].astype("f8")/255
    from bvg_oriented_gi import integrate_oriented
    ref=integrate_oriented(pos,gn,sn,256,.35,*params)*mat[:,:3]*(1-mat[:,3,None])/np.pi
    proxy=ref@LUMA/np.maximum(mat[:,:3]@LUMA,.035)
    for i,v in enumerate(unique.values()):v["reference_gi"]=float(proxy[i]);v["old_error"]=abs(v["old_gi"]-float(proxy[i]));v["new_error"]=abs(v["new_gi"]-float(proxy[i]))
    rows=[]
    for q in r["rows"]:
        trip=[unique.get(tuple(v["pixel"])) for v in q["witness"]]
        if any(v is None for v in trip):continue
        old=np.array([v["old_gi"] for v in trip]);new=np.array([v["new_gi"] for v in trip]);reference=np.array([v["reference_gi"] for v in trip])
        err=lambda v:float(np.max(abs((v[[0,2]]-v[1])-(reference[[0,2]]-reference[1]))))
        rows.append({"pixel":q["pixel"],"witness":trip,"old_contrast_error":err(old),"new_contrast_error":err(new),
            "old_gi_edge":float(max(abs(old[[0,2]]-old[1]))),"new_gi_edge":float(max(abs(new[[0,2]]-new[1]))),"reference_gi_edge":float(max(abs(reference[[0,2]]-reference[1])))})
    if not rows:raise ValueError("no matched witnesses")
    return {"scope":__doc__.strip()+" Regional model, not physical ground truth.","resolution":r["resolution"],"introduced":r["introduced"],"matched_witnesses":len(rows),"unique_receivers":len(unique),"old_mean_contrast_error":float(np.mean([q["old_contrast_error"] for q in rows])),"new_mean_contrast_error":float(np.mean([q["new_contrast_error"] for q in rows])),"improved":sum(q["new_contrast_error"]<q["old_contrast_error"] for q in rows),"field_sha256":digest(field),"witness_sha256":digest(witness),"rows":rows}
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("capture");p.add_argument("witness");p.add_argument("field");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.capture,a.witness,a.field)
    with Path(a.output).open("x",encoding="utf-8") as file:json.dump(r,file,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2),flush=True)
