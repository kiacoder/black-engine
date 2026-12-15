"""Native thin-glass coverage, depth rejection and HDR invariants."""
import argparse,csv,json,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser();p.add_argument("capture",type=Path);p.add_argument("--resolution",choices=["720p","1080p"],default="720p");args=p.parse_args()
b=args.capture;w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
def plane(name,dt,n):
    dt=np.dtype(dt);pitch=(w*n*dt.itemsize+255)//256*256
    return np.fromfile(b/name,dt).reshape(h,pitch//dt.itemsize)[:,:w*n].reshape(h,w,n)
a=plane("plane3.raw","<f4",4);g=plane("glass_hdr.raw","<f4",4)
t=plane("glass_tint.raw","<f2",4).astype(np.float64);n=plane("glass_normal.raw","<f2",4).astype(np.float64)
d=plane("glass_depth.raw","<f4",1)[:,:,0]
cam=np.fromfile(b/"camera.raw","<f4").astype(np.float64).reshape(-1,4)
assert np.isfinite(g).all() and (g>=0).all() and np.array_equal(a[:,:,3],g[:,:,3])
assert np.isfinite(d).all() and (d>=0).all() and (d<=1).all()
coverage=d<1
z=cam[4,1]/(d.astype(np.float64)-cam[4,0])
visible=coverage&((a[:,:,3]<=0)|(z<a[:,:,3]-.0005))
ambiguous=coverage&(np.abs(z-a[:,:,3]+.0005)<.0005)
changed=np.any(a[:,:,:3]!=g[:,:,:3],axis=2)
assert not np.any(changed&~visible&~ambiguous),"glass changed occluded/non-glass pixels"
assert np.allclose(np.linalg.norm(n[coverage,:3],axis=1),1,atol=.002)
assert coverage.any() and visible.any() and changed.any()
assert np.all((t>=0)&(t<=1))
trans=a[:,:,:3]*(1-t[:,:,3:4]*(1-t[:,:,:3]))
reflection=np.any(np.abs(g[:,:,:3]-trans)>2e-6*np.maximum(.1,a[:,:,:3]),axis=2)&visible
def image(name,rgb):
    Image.fromarray(np.rint(np.clip(rgb*.18/(1+rgb*.18),0,1)**(1/2.2)*255).astype(np.uint8)).save(b/name)
image("deferred.png",g[:,:,:3]);image("opaque.png",a[:,:,:3])
Image.fromarray(np.where(visible,255,np.where(coverage,96,0)).astype(np.uint8)).save(b/"glass_coverage.png")
rows=list(csv.DictReader((b/"glass.csv").open()))[24:-8]
report={"glass_raster_pixels":int(coverage.sum()),"visible_glass_pixels":int(visible.sum()),"occluded_glass_pixels":int((coverage&~visible).sum()),"changed_pixels":int(changed.sum()),"changed_outside_visible_unambiguous":int((changed&~visible&~ambiguous).sum()),"reflection_effect_pixels":int(reflection.sum()),"raster_ms":statistics.median(int(r["raster_ns"])/1e6 for r in rows),"resolve_ms":statistics.median(int(r["resolve_ns"])/1e6 for r in rows)}
(b/"glass_comparison.json").write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
