"""Verify live world GI publication and a mapped point-light intensity edit."""
from pathlib import Path
import os,subprocess,re,json
import numpy as np
from PIL import Image
engine=Path(__file__).resolve().parents[1]
root=engine/"artifacts/project-horizon"
outdir=root/"cinematics/v99_gi_world_v4c"
outdir.mkdir(parents=True,exist_ok=True)
camera=outdir/"camera.txt"
n=32;w,h=640,360
camera.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
out=outdir/"vulkan_live_edit.rgba"
logpath=outdir/"vulkan_live_edit.log"
assert not out.exists() and not logpath.exists()
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(
    BLACK_HORIZON_MANIFEST_GI_WORLD="4",
    BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",
    BLACK_HORIZON_MANIFEST_BAKED_AO="1",
    BLACK_HORIZON_MANIFEST_THIN_GLASS="1",
    BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",
    BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",
    BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",
)
cmd=[
    str(engine/"build/Release/project_horizon_manifest_capture.exe"),
    str(root),str(root/"scenes/v57_packed_normal/scene.txt"),
    str(out),"vulkan","prepared","360p","physicalfast","wide4x",str(camera)
]
proc=subprocess.run(cmd,env=env,cwd=engine,capture_output=True,text=True,timeout=360)
log=proc.stdout+proc.stderr;logpath.write_text(log)
if proc.returncode:
    print(log[-5000:]);raise SystemExit(proc.returncode)
revisions=[int(x) for x in re.findall(r"GI_WORLD_LIVE_FRAME \d+ revision=(\d+)",log)]
assert revisions and max(revisions)>=2,log[-5000:]
assert "GI_WORLD_LIGHT_EDIT frame=16 mapped_light=7" in log
assert out.stat().st_size==n*w*h*4
frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
final=np.asarray(frames[-1,:,:,:3]).copy();del frames
Image.fromarray(final).save(outdir/"vulkan_light_edit.png")
baseline=np.asarray(Image.open(root/"cinematics/v99_gi_world_v4b/vulkan_3.png")).astype(np.int16)
delta=np.abs(final.astype(np.int16)-baseline)
changed=int(np.any(delta,axis=2).sum());maximum=int(delta.max())
print(json.dumps({"published_revision":max(revisions),"changed_pixels":changed,"max_rgb_delta":maximum},indent=2))
assert changed>0 and maximum>0,"Live GI revision published but visible indirect lighting did not change"
