"""V54: compare chart/surface-GI mode against probe GI on matched geometry and direct inputs."""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_lighting import LUMA
from visual_guardian_report import digest
FILES=("plane0.raw","plane1.raw","plane2.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","visibility.raw","shadow_uniform.raw","raster_plane.raw","glass_tint.raw","glass_normal.raw","glass_depth.raw")
def load_run(cap):
    return json.loads((Path(cap).parent/"run.json").read_text())
def stats(x):
    a=np.asarray(x,dtype="f8")
    return {"median":float(np.median(a)),"p95":float(np.percentile(a,95)),"max":float(a.max(initial=0))}
def evaluate(on,off,zero,on_report,off_report,attribution,output):
    on,off,zero=map(Path,(on,off,zero))
    ro,rf,rz=map(load_run,(on,off,zero))
    if len({json.dumps(x.get("input_sha256"),sort_keys=True) for x in (ro,rf,rz)})!=1:raise ValueError("build/fixture provenance")
    changed=[f for f in FILES if digest(on/f)!=digest(off/f)]
    if changed:raise ValueError("direct/geometry inputs differ "+str(changed))
    co=np.fromfile(on/"camera.raw","<f4").reshape(48,4)
    cf=np.fromfile(off/"camera.raw","<f4").reshape(48,4)
    cz=np.fromfile(zero/"camera.raw","<f4").reshape(48,4)
    diff=np.argwhere(co!=cf)
    if diff.tolist()!=[[46,3]] or co[46,3]!=3.0 or cf[46,3]!=1.0:raise ValueError("surface GI policy is not the sole camera delta")
    z=co.copy();z[46,0]=0
    if not np.array_equal(z,cz):raise ValueError("GI-zero control does not match surface-on camera")
    w,h=1920,1080
    def hdr(p):
        a=np.fromfile(p/"plane3.raw","<f4").reshape(h,w,4)
        return a[:,:,:3]@LUMA
    alb=np.fromfile(on/"plane0.raw","u1").reshape(h,w,4)[:,:,:3].astype("f8")/255
    den=np.maximum(alb@LUMA,.035)
    a,b,c=(hdr(p)/den for p in (on,off,zero))
    if not np.array_equal(np.fromfile(on/"plane3.raw","<f4").reshape(h,w,4)[:,:,3],np.fromfile(off/"plane3.raw","<f4").reshape(h,w,4)[:,:,3]):raise ValueError("depth mismatch")
    rop=json.loads((Path(on_report)/"report.json").read_text());rfp=json.loads((Path(off_report)/"report.json").read_text())
    attr=json.loads(Path(attribution).read_text())
    checks={}
    for code,x in attr["masks"].items():
        if "witnesses" not in x:continue
        yo,xo=Path(on_report),Path(off_report)
        ca=next(q for q in rop["checks"] if q["id"]==code)
        cb=next(q for q in rfp["checks"] if q["id"]==code)
        ma=np.asarray(Image.open(yo/ca["diagnostic_mask"]).convert("L"))>0
        mb=np.asarray(Image.open(xo/cb["diagnostic_mask"]).convert("L"))>0
        if ma.shape!=(h,w) or mb.shape!=(h,w):raise ValueError("mask shape")
        inter=int((ma&mb).sum());union=int((ma|mb).sum())
        rows=[]
        for q in x["witnesses"]:
            px,py=q["pixel"];cx,cy=q["comparison"]
            sign=np.sign(a[py,px]-a[cy,cx]) or 1.0
            da=(a[py,px]-a[cy,cx])*sign
            db=(b[py,px]-b[cy,cx])*sign
            dz=(c[py,px]-c[cy,cx])*sign
            rows.append({"pixel":[px,py],"comparison":[cx,cy],"direct_delta":float(dz),
                         "surface_on_delta":float(da),"surface_off_delta":float(db),
                         "surface_gi_contrast":float(da-dz),"probe_gi_contrast":float(db-dz),
                         "surface_minus_probe":float(da-db)})
        on_abs=[abs(q["surface_on_delta"]) for q in rows];off_abs=[abs(q["surface_off_delta"]) for q in rows]
        checks[code]={"surface_on_mask_pixels":int(ma.sum()),"surface_off_mask_pixels":int(mb.sum()),
                      "mask_intersection":inter,"mask_union":union,"mask_iou":inter/union if union else 1.0,
                      "surface_off_to_on_mask_ratio":float(mb.sum()/max(1,ma.sum())),
                      "strongest_witnesses":len(rows),
                      "surface_mode_reduces_witness_contrast":sum(x<y for x,y in zip(on_abs,off_abs)),
                      "probe_mode_reduces_witness_contrast":sum(y<x for x,y in zip(on_abs,off_abs)),
                      "surface_on_abs_contrast":stats(on_abs),"surface_off_abs_contrast":stats(off_abs),
                      "witnesses":rows}
    report={"scope":"matched camera/geometry/direct-light inputs; surface transport mode 3 vs probe mode 1; strongest 16 LFX witnesses per luminance mask",
            "input_sha256":ro.get("input_sha256"),"direct_inputs_exact":True,"camera_delta_only":{"index":[46,3],"surface_on":float(co[46,3]),"surface_off":float(cf[46,3])},
            "negative_nonleaf_gi_pixels":attr.get("negative_nonleaf_gi_pixels"),"checks":checks,
            "limitations":"The surface-on/off difference compares two GI estimators; it is not a ground-truth lighting reference. The probe mode can be less spatially stable. LFX mask overlap and witness contrasts are diagnostic, not proof of physical error."}
    out=Path(output)
    with out.open("x",encoding="utf-8") as f:json.dump(report,f,indent=2,allow_nan=False)
    print(json.dumps({k:{q:v for q,v in x.items() if q!="witnesses"} for k,x in checks.items()},indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("surface_on");p.add_argument("surface_off");p.add_argument("gi_zero");p.add_argument("on_report");p.add_argument("off_report");p.add_argument("attribution");p.add_argument("output");a=p.parse_args()
    evaluate(a.surface_on,a.surface_off,a.gi_zero,a.on_report,a.off_report,a.attribution,a.output)
