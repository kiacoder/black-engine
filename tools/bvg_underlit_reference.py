"""Trace all V35 underlit witnesses to source geometry and reintegrate the regional field."""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_gi_contact_chart_audit import field_inputs
from bvg_oriented_gi import integrate_oriented
from bvg_xray import pick
from bvg_lighting import LUMA
from bvg_traversal_telemetry import read

def evaluate(root,artifact):
    root,artifact=Path(root),Path(artifact)
    cap=artifact/"v34_main_reference/capture";zero=artifact/"v35_main_zero/capture"
    proof=json.loads((artifact/"v35_lfx_attribution.json").read_text())
    if proof["hdr_sha256"]!=digest(cap/"plane3.raw") or proof["zero_sha256"]!=digest(zero/"plane3.raw"):raise ValueError("unmatched attribution")
    witness=proof["masks"]["BVG-LFX-008"]["witnesses"]
    if len(witness)!=proof["masks"]["BVG-LFX-008"]["pixels"]:raise ValueError("incomplete witness set")
    manifest=root/"scenes/v63_operations_repaired/scene.txt";field=root/"analysis/gi_quality_v31_operations_repaired/tight.field"
    f,params=field_inputs(field)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    a=np.fromfile(cap/"plane3.raw","<f4").reshape(1080,1920,4)
    z=np.fromfile(zero/"plane3.raw","<f4").reshape(1080,1920,4)
    mat=np.fromfile(cap/"plane0.raw","u1").reshape(1080,1920,4).astype("f8")/255
    n=np.fromfile(cap/"plane1.raw","<f2").reshape(1080,1920,4)
    old=artifact/"v27_trace_main_1080p_on/capture"
    audit=json.loads((artifact/"v27_trace_main_1080p_audit/report.json").read_text())
    if not audit["passed"] or digest(old/"traversal.raw")!=audit["fine_trace_sha256"]:raise ValueError("trace provenance")
    if any(digest(old/k)!=digest(cap/k) for k in ("camera.raw","plane0.raw","plane1.raw","plane2.raw")):raise ValueError("trace mismatch")
    t,_,_=read(old,1920,1080,"on")
    points=[];geom=[];shade=[];factor=[];rows=[];cache={};skipped=[]
    for x,y in sorted({tuple(w[k]) for w in witness for k in ("pixel","comparison")}):
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        pos=c[0,:3]+ray*float(a[y,x,3])
        origin,spacing,dims=params[:3]
        if pos[0]>c[46,1] or np.any(pos<origin-.03) or np.any(pos>origin+spacing*(dims-1)+.03):
            skipped.append({"pixel":[x,y],"reason":"outside regional indoor model"});continue
        hit=next((v for v in pick(root,manifest,c[0,:3],ray,float(a[y,x,3]),cache) if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002 and min(v["barycentric"])>1e-5),None)
        if hit is None:skipped.append({"pixel":[x,y],"reason":"no unambiguous source"});continue
        g=np.array(hit["geometric_normal"]);g/=np.linalg.norm(g);sn=n[y,x,:3].astype("f8");sn/=np.linalg.norm(sn)
        if g@sn<0:g=-g
        fac=mat[y,x,:3]*(1-mat[y,x,3])/np.pi/max(float(mat[y,x,:3]@LUMA),.035)
        value=float((a[y,x,:3].astype("f8")-z[y,x,:3])@LUMA/max(float(mat[y,x,:3]@LUMA),.035))
        points.append(pos);geom.append(g);shade.append(sn);factor.append(fac)
        rows.append({"pixel":[x,y],"source":hit,"world":pos.tolist(),"path":int(t["path"][y,x]),"native_gi":value})
    if not rows:raise ValueError("no matches")
    for samples in (128,256):
        out=integrate_oriented(np.array(points),np.array(geom),np.array(shade),samples,.35,*params)
        for i,row in enumerate(rows):row[f"regional_{samples}"]=float((out[i]*factor[i])@LUMA)
    for row in rows:row["absolute_error"]=abs(row["native_gi"]-row["regional_256"])
    return {"scope":"regional model numerical replay, not independent path-traced truth","rows":rows,"skipped":skipped,"manifest_sha256":digest(manifest),"field_sha256":digest(field),"attribution_sha256":digest(artifact/"v35_lfx_attribution.json")}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("artifact");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root,a.artifact)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    for q in r["rows"]:print(q["pixel"],q["source"]["asset"],q["source"]["triangle"],q["path"],round(q["native_gi"],5),round(q["regional_256"],5))
    print("skipped",r["skipped"])
