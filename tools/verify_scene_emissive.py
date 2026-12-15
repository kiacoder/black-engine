"""Verify authored emissive raster and independent HDR addition against a matched native capture."""
import argparse,csv,json,statistics
from pathlib import Path
import numpy as np
from PIL import Image
p=argparse.ArgumentParser()
p.add_argument("reference",type=Path);p.add_argument("candidate",type=Path)
p.add_argument("--resolution",choices=["720p","1080p"],default="720p")
args=p.parse_args()
a,b=args.reference,args.candidate
w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
for f in ["plane0.raw","plane1.raw","plane2.raw","plane4.raw","camera.raw","light_records.raw","shadow_depth.raw","visibility.raw","cluster_words.raw"]:
    assert (a/f).read_bytes()==(b/f).read_bytes(),f
x=np.fromfile(a/"plane3.raw","<f4").reshape(h,w,4)
y=np.fromfile(b/"plane3.raw","<f4").reshape(h,w,4)
e=np.fromfile(b/"emission.raw","<f2").reshape(h,w,4).astype(np.float32)
d=np.fromfile(b/"plane2.raw","<f4").reshape(h,w)
assert np.isfinite(y).all() and (y>=0).all()
assert np.isfinite(e).all() and (e>=0).all()
assert np.array_equal(e[:,:,3]>0,d<1),"emission coverage mismatch"
assert np.array_equal(x[:,:,3],y[:,:,3])
delta=y[:,:,:3].astype(np.float64)-x[:,:,:3]
error=np.abs(delta-e[:,:,:3])
relative=error/np.maximum(.1,x[:,:,:3]+e[:,:,:3])
if (a/'emission.raw').exists():
    z=np.fromfile(a/'emission.raw','<f2').reshape(h,w,4)
    assert np.all(z[:,:,:3]==0) and np.array_equal(z[:,:,3],e[:,:,3]),'control is not zero-emission'
else:
    raise SystemExit('Use --emissive-zero control: separately compiled direct-light shaders are not an isolated comparison.')
assert relative.max()<1e-5,float(relative.max())
nonzero=np.any(e[:,:,:3]>0,axis=2)
assert nonzero.any(),"no authored visible emission"
def median(p,file,key):
    return statistics.median(int(r[key])/1e6 for r in list(csv.DictReader((p/file).open()))[24:-8])
r={"emissive_pixels":int(nonzero.sum()),"max_emission":float(e[:,:,:3].max()),"max_relative_error":float(relative.max()),"max_abs_error":float(error.max()),"emission_raster_ms":median(b,"emission.csv","raster_ns"),"reference_resolve_ms":median(a,"timing.csv","resolve_ns"),"emissive_resolve_ms":median(b,"timing.csv","resolve_ns")}
rgb=y[:,:,:3]
Image.fromarray(np.rint(np.clip(rgb*.18/(1+rgb*.18),0,1)**(1/2.2)*255).astype("u1")).save(b/"deferred.png")
Image.fromarray(np.rint(np.clip(e[:,:,:3],0,1)**(1/2.2)*255).astype("u1")).save(b/"emission.png")
(b/"comparison.json").write_text(json.dumps(r,indent=2));print(json.dumps(r,indent=2))
