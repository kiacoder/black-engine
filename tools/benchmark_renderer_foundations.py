"""Paired native forward-path regression and timing scope qualification."""
import csv,json,os,re,statistics,subprocess
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
root=Path.cwd()
assets=root/"artifacts/project-horizon"
out=assets/"analysis/renderer_foundations_v1_regression"
out.mkdir(exist_ok=False)
old=root/"artifacts/renderer_foundations_v1_checkpoint/previous_capture.exe"
new=root/"build/Release/project_horizon_manifest_capture.exe"
env={k:v for k,v in os.environ.items() if not k.startswith("BLACK_HORIZON_MANIFEST_") and k!="BLACK_ENGINE_GRAPH_TIMING"}
env["PATH"]=str(new.parent)+os.pathsep+env.get("PATH","")
env.update(BLACK_HORIZON_MANIFEST_CONTINUOUS_TENT="1",BLACK_HORIZON_MANIFEST_BAKED_AO="1",BLACK_HORIZON_MANIFEST_THIN_GLASS="1",BLACK_HORIZON_MANIFEST_PACKED_DETAIL="1",BLACK_HORIZON_MANIFEST_PACKED_NORMAL="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW="7",BLACK_HORIZON_MANIFEST_POINT_SHADOW_COUNT="2",BLACK_HORIZON_MANIFEST_POINT_SHADOW_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_CLUSTER_RANGES="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PCF="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_PLANE="1",BLACK_HORIZON_MANIFEST_POINT_SHADOW_SELECTIVE="1",BLACK_HORIZON_MANIFEST_GI_WORLD="2",BLACK_HORIZON_MANIFEST_GI_CANDIDATES="3",BLACK_HORIZON_MANIFEST_LOCAL_REFLECTION="1",BLACK_HORIZON_MANIFEST_FILMIC="1",BLACK_HORIZON_MANIFEST_SPATIAL_AA="1",BLACK_ENGINE_HDR_EXPOSURE="0.18")
scene=assets/"scenes/v63_operations_repaired/scene.txt"
def temp():return float(subprocess.check_output(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],text=True).strip())
def run(exe,name,cam,res,bench,profile):
    t=temp()
    if t>=70:raise RuntimeError(f"GPU preflight {t}C exceeds threshold")
    dest=out/(name+(".csv" if bench else ".rgba"))
    opts=env.copy()
    if bench:opts["BLACK_HORIZON_MANIFEST_BENCH"]="1"
    if profile:opts["BLACK_ENGINE_GRAPH_TIMING"]="1"
    p=subprocess.run([str(exe),str(assets),str(scene),str(dest),"vulkan","prepared",res,"physicalfast","wide4x",str(cam)],env=opts,capture_output=True,text=True,timeout=240)
    (out/(name+".log")).write_text(p.stdout+p.stderr,encoding="utf-8")
    p.check_returncode()
    print(name,"temp",t,temp(),flush=True)
    return dest,p.stdout
cam=out/"capture_camera.txt";cam.write_text("HORIZON_CAMERA_V1 4\n"+"2.2 34.31 -0.2 7.5 33.8 1\n"*4)
frames=[]
for name,exe,profile in [("before",old,False),("after",new,True)]:
    raw,log=run(exe,name,cam,"1080p",False,profile)
    assert raw.stat().st_size==4*1920*1080*4
    a=np.memmap(raw,mode="r",dtype=np.uint8,shape=(4,1080,1920,4))
    frames.append(np.array(a[-1,:,:,:3]));del a
    Image.fromarray(frames[-1]).save(out/(name+".png"));raw.unlink()
changed=int(np.any(frames[0]!=frames[1],axis=2).sum())
print("1080p changed pixels",changed,flush=True)
assert changed==0
cam=out/"bench_camera.txt"
poses=[f"{2.2+.22*np.sin(i/63*np.pi):.6f} 34.31 {-0.2+.18*np.sin(i/63*2*np.pi):.6f} 7.5 33.8 1" for i in range(64)]
cam.write_text("HORIZON_CAMERA_V1 64\n"+"\n".join(poses)+"\n")
def stats(a):
    a=sorted(a);return dict(n=len(a),median=statistics.median(a),p95=a[int(.95*(len(a)-1))])
report={"changed_pixels":changed,"benchmarks":[]}
for name,exe,profile in [("baseline",old,False),("new_off",new,False),("new_on",new,True)]:
    path,log=run(exe,name,cam,"720p",True,profile)
    rows=list(csv.DictReader(path.open()));assert len(rows)==48
    serials={int(x["serial"]) for x in rows}
    item=dict(name=name,gpu_ms=stats([int(x["gpu_frame_ns"])/1e6 for x in rows]),cpu_ms=stats([float(x["cpu_ms"]) for x in rows]))
    if profile:
        scopes={}
        for serial,scope,ns in re.findall(r"GRAPH_GPU_TIMING serial=(\d+) scope=(\d+) ns=(\d+)",log):
            if int(serial) in serials:scopes.setdefault(scope,[]).append(int(ns)/1e6)
        assert len(scopes.get("7",[]))==48 and len(scopes.get("9",[]))==48,[(k,len(v)) for k,v in scopes.items()]
        item["gpu_scopes_ms"]={k:stats(v) for k,v in scopes.items()}
        cp={}
        for scope,ns in re.findall(r"GRAPH_CPU_TIMING scope=(\d+) ns=(\d+)",log):cp.setdefault(scope,[]).append(int(ns)/1e6)
        item["cpu_scopes_ms"]={k:stats(v[8:-8] if len(v)==64 else v) for k,v in cp.items()}
    report["benchmarks"].append(item)
    (out/"metrics.json").write_text(json.dumps(report,indent=2));print(json.dumps(item),flush=True)
