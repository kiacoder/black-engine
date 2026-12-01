"""Capture real GI output at 1080p and a 2x spatial supersampling reference."""
import argparse
import os
import subprocess
import time
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

engine=Path(__file__).resolve().parents[1]
root=engine/"artifacts/project-horizon"
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("output",type=Path)
parser.add_argument("--api",choices=("vulkan","d3d12"),default="vulkan")
parser.add_argument("--native-only",action="store_true")
parser.add_argument("--spatial-aa",action="store_true")
parser.add_argument("--filmic",action="store_true")
parser.add_argument("--bloom",action="store_true")
parser.add_argument("--temporal",action="store_true")
parser.add_argument("--local-reflections",action="store_true")
parser.add_argument("--gi-candidates",action="store_true")
parser.add_argument("--gi-extended",action="store_true")
parser.add_argument("--gi-tight",action="store_true")
parser.add_argument("--gi-certified",action="store_true")
parser.add_argument("--point-emitter",type=float,choices=(0.03,0.08,0.15,0.3))
parser.add_argument("--exposure",type=float,default=1.0)
parser.add_argument("--scene",choices=("v57_packed_normal","v58_furniture_quality","v59_cable_quality","v60_reflection_lab","v61_operations","v62_operations_detail","v63_operations_repaired"),default="v57_packed_normal")
parser.add_argument("--gi-budget",type=int,choices=(1024,2048,4096,8192))
args=parser.parse_args()
out=args.output.resolve();out.mkdir(parents=True,exist_ok=False)
cam=out/"camera.txt";cam.write_text("HORIZON_CAMERA_V1 4\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*4)
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_")}
env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2")
if args.spatial_aa:env["BLACK_HORIZON_MANIFEST_SPATIAL_AA"]="1"
if args.filmic or args.bloom:env["BLACK_HORIZON_MANIFEST_FILMIC"]="1"
if args.bloom:env["BLACK_HORIZON_MANIFEST_BLOOM"]="1"
if args.temporal:env["BLACK_HORIZON_MANIFEST_TEMPORAL"]="1"
if args.local_reflections:env["BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION"]="1"
if args.gi_candidates:env["BLACK_HORIZON_MANIFEST_GI_CANDIDATES"]="1"
if args.gi_extended:env["BLACK_HORIZON_MANIFEST_GI_CANDIDATES"]="2"
if args.gi_tight:env["BLACK_HORIZON_MANIFEST_GI_CANDIDATES"]="3"
if args.gi_certified:env["BLACK_HORIZON_MANIFEST_GI_CANDIDATES"]="4"
if args.point_emitter:env["BLACK_HORIZON_MANIFEST_POINT_EMITTER"]=str(args.point_emitter)
if not 0.01<=args.exposure<=32:parser.error("exposure out of range")
env["BLACK_ENGINE_HDR_EXPOSURE"]=str(args.exposure)
if args.gi_budget:env["BLACK_HORIZON_MANIFEST_GI_BUDGET"]=str(args.gi_budget)
for resolution,w,h in [("1080p",1920,1080)]+([] if args.native_only else [("2160p",3840,2160)]):
    for _ in range(20):
        temp=float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
        if temp<70:break
        time.sleep(3)
    else:raise RuntimeError("GPU temperature exceeds capture preflight")
    raw=out/(resolution+".rgba")
    cmd=[str(engine/"build/Release/project_horizon_manifest_capture.exe"),str(root),str(root/"scenes"/args.scene/"scene.txt"),str(raw),args.api,"prepared",resolution,"physicalfast","wide4x",str(cam)]
    p=subprocess.run(cmd,cwd=engine,env=env,capture_output=True,text=True,timeout=240)
    (out/(resolution+".log")).write_text(p.stdout+p.stderr)
    p.check_returncode()
    assert raw.stat().st_size==4*w*h*4
    frames=np.memmap(raw,dtype=np.uint8,mode="r",shape=(4,h,w,4))
    img=Image.fromarray(np.array(frames[-1,:,:,:3]));del frames
    assert img.mode=="RGB" and img.size==(w,h), (img.mode,img.size)
    img.save(out/(resolution+".png"));raw.unlink()
    if resolution=="2160p":
        # The existing composite writes tone-mapped linear UNORM, not sRGB.
        rgb=np.asarray(img,dtype=np.float32)
        avg=rgb.reshape(1080,2,1920,2,3).mean(axis=(1,3))
        Image.fromarray(np.clip(np.round(avg),0,255).astype(np.uint8)).save(out/"1080p_ssaa_reference.png")
    print("Captured",resolution,flush=True)
