"""Native visual repair comparison; report surface orientation and floor acne."""
import argparse,json,csv,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument("baseline",type=Path);p.add_argument("candidate",type=Path)
p.add_argument("--resolution",choices=["720p","1080p"],default="720p")
p.add_argument("--require-repair",action="store_true",help="Require corrected normals and uniformly lit floor in this matched fixture")
args=p.parse_args()
w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
def data(folder):
    c=np.fromfile(folder/"camera.raw","<f4").reshape(-1,4)
    d=np.fromfile(folder/"plane2.raw","<f4").reshape(h,w)
    n=np.fromfile(folder/"plane1.raw","<f2").reshape(h,w,4)[:,:,:3].astype(np.float32)
    a=np.fromfile(folder/"plane0.raw","u1").reshape(h,w,4)
    hdr=np.fromfile(folder/"plane3.raw","<f4").reshape(h,w,4)
    v=np.fromfile(folder/"visibility.raw","u1").reshape(h,w,4)[:,:,0]
    assert np.isfinite(hdr).all() and (hdr[:,:,:3]>=0).all()
    y,x=np.ogrid[:h,:w]
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    nv=np.sum(-ray*n,axis=2)/np.linalg.norm(ray,axis=2)
    zero=np.all(hdr[:,:,:3]==0,axis=2)&(d<1)
    back=(nv<=0)&(d<1)
    r={"zero_rgb_geometry":int(zero.sum()),"backfacing":int(back.sum()),"zero_visible_backfacing":int((zero&back&(v>0)).sum())}
    # Fixed interior of illuminated left floor patch, away from shadow edge.
    s=np.s_[int(h*.84):int(h*.88),int(w*.15):int(w*.23)]
    floor=v[s].astype(np.float64)
    r["floor_roi_mean"]=float(floor.mean());r["floor_roi_std"]=float(floor.std())
    r["floor_roi_p05"]=float(np.percentile(floor,5))
    for name,x0,y0,x1,y1 in [("left",.086,.296,.18,.389),("right",.48,.319,.573,.417)]:
        s=np.s_[int(y0*h):int(y1*h),int(x0*w):int(x1*w)]
        r[name+"_window_zero"]=float(zero[s].mean())
        r[name+"_window_backface"]=float(back[s].mean())
    tone=np.rint(np.clip(hdr[:,:,:3]*.18/(1+hdr[:,:,:3]*.18),0,1)**(1/2.2)*255).astype(np.uint8)
    if folder==args.candidate:
        Image.fromarray(tone).save(folder/"deferred.png")
        Image.fromarray(v).save(folder/"visibility.png")
        rows=list(csv.DictReader((folder/"visibility.csv").open()))[24:-8]
        r["visibility_ms"]=statistics.median(int(row["visibility_ns"])/1e6 for row in rows)
    return r
for f in ["plane0.raw","plane2.raw","camera.raw","light_records.raw","shadow_depth.raw"]:
    assert (args.baseline/f).read_bytes()==(args.candidate/f).read_bytes(),f
report={"baseline":data(args.baseline),"candidate":data(args.candidate)}
(args.candidate/"visual_comparison.json").write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
if args.require_repair:
    a,b=report["baseline"],report["candidate"]
    assert b["backfacing"]<=a["backfacing"]*.03
    assert b["zero_visible_backfacing"]<=a["zero_visible_backfacing"]*.01
    assert b["floor_roi_p05"]>=254 and b["floor_roi_std"]<=1
    assert b["left_window_backface"]<.01 and b["right_window_backface"]<.01
    print("PASS matched fixture visual regression gates")
