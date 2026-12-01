"""Verify live world GI responds to a moving opaque cargo mesh."""
from pathlib import Path
import os,subprocess,re,json,sys
import numpy as np
from PIL import Image
engine=Path(__file__).resolve().parents[1]
root=engine/"artifacts/project-horizon"
api=sys.argv[1] if len(sys.argv)>1 else "vulkan"
assert api in ("vulkan","d3d12")
outdir=root/("cinematics/v99_gi_world_v5geom" if api=="vulkan" else "cinematics/v99_gi_world_v5geom_d3d12")
outdir.mkdir(parents=True,exist_ok=True)
camera=outdir/"camera.txt"
n=32;w,h=640,360
camera.write_text(f"HORIZON_CAMERA_V1 {n}\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*n)
out=outdir/f"{api}_geometry.rgba";logpath=outdir/f"{api}_geometry.log"
assert not out.exists() and not logpath.exists()
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(
    BLACK_HORIZON_MANIFEST_GI_WORLD="5",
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
    str(out),api,"prepared","360p","physicalfast","wide4x",str(camera)
]
proc=subprocess.run(cmd,env=env,cwd=engine,capture_output=True,text=True,timeout=360)
log=proc.stdout+proc.stderr;logpath.write_text(log)
if proc.returncode:
    print(log[-6000:]);raise SystemExit(proc.returncode)
revisions=[int(x) for x in re.findall(r"GI_WORLD_LIVE_FRAME \d+ revision=(\d+)",log)]
assert revisions and max(revisions)>=2,log[-6000:]
assert "GI_WORLD_GEOMETRY_EDIT frame=16 cargo_parts=" in log,log[-3000:]
assert out.stat().st_size==n*w*h*4
frames=np.memmap(out,dtype=np.uint8,mode="r",shape=(n,h,w,4))
mid=np.asarray(frames[16,:,:,:3]).copy()
final=np.asarray(frames[-1,:,:,:3]).copy();del frames
Image.fromarray(mid).save(outdir/f"{api}_geometry_mid.png")
Image.fromarray(final).save(outdir/f"{api}_geometry_final.png")
baseline_dir="v99_gi_world_v5_vulkan" if api=="vulkan" else "v99_gi_world_v5_d3d12"
baseline=np.asarray(Image.open(root/f"cinematics/{baseline_dir}/{api}_3.png")).astype(np.int16)
transport=np.abs(final.astype(np.int16)-mid.astype(np.int16))
scene=np.abs(final.astype(np.int16)-baseline)
result={
    "published_revision":max(revisions),
    "transport_changed_pixels_after_geometry_edit":int(np.any(transport,axis=2).sum()),
    "transport_max_rgb_delta":int(transport.max()),
    "final_vs_baseline_changed_pixels":int(np.any(scene,axis=2).sum()),
    "final_vs_baseline_max_rgb_delta":int(scene.max()),
}
print(json.dumps(result,indent=2))
assert result["transport_changed_pixels_after_geometry_edit"]>0 and result["transport_max_rgb_delta"]>0
assert result["final_vs_baseline_changed_pixels"]>0
