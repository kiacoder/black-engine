"""One explicit native/browser preview entry point.

Existing CMD profiles remain compatible. Native graphics is qualified only
on Windows; Linux/macOS users can run existing browser smoke artifacts.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from cli_diagnostics import parse_cli, report_error

ROOT=Path(__file__).resolve().parents[1]
def env(**values):
    return {"BLACK_ENGINE_"+k:str(v) for k,v in values.items()}


HORIZON=env(DEMO="horizon",BLACK_HORIZON=1,ATMOSPHERE=1,HEIGHT_FOG=1,
            VOLUMETRIC_CLOUDS=1,FRAME_GRAPH=1,HDR_SCENE=1,HDR_EXPOSURE=4,BACKEND="d3d12")
HORIZON["BLACK_ENGINE_AERIAL_WORLD_SCALE"]=None
H36B={**HORIZON,**env(HEIGHT_FOG=0,VOLUMETRIC_CLOUDS=0,H36B_FOG=1)}
H36B.pop("BLACK_ENGINE_AERIAL_WORLD_SCALE")
ANIMATED={**H36B,**env(H36B_LOCAL_DEMO=0,H36B_HEIGHT_DEMO=0,H36B_CLOUD_DEMO=1,H36B_SCENE_LIGHTING=0)}
SKY={**ANIMATED,**env(H36B_SKY_FOG=1)}
CUMULUS={**SKY,**env(H36B_CLOUD_CUMULUS=1)}
FAST={**CUMULUS,**env(H36B_FAST_SOLAR=1)}
CACHED={**FAST,**env(H36B_DENSITY_CACHE=1)}
ASYNC={**CACHED,**env(H36B_ASYNC_DENSITY_CACHE=1)}
PLANET={**ANIMATED,**env(H36B_PLANETARY_DEMO=1,H36B_SKY_FOG=1)}
PROJECT=env(DEMO="project_horizon",BACKEND="vulkan",SUPPRESS_ERROR_DIALOGS=1)
PROJECT.update(BLACK_HORIZON_CLOUDS_OFF=None,BLACK_HORIZON_CLOUDS_CAPTURE=None)
PROFILES={
    "foundation":env(DEMO="foundation",BACKEND="d3d12"),
    "horizon":HORIZON,
    "h36b":H36B,
    "animated-cloud":ANIMATED,
    "height-fog":{**H36B,**env(H36B_HEIGHT_DEMO=1)},
    "lit-fog":{**H36B,**env(H36B_HEIGHT_DEMO=1,H36B_SCENE_LIGHTING=1)},
    "local-fog":{**H36B,**env(H36B_LOCAL_DEMO=1,H36B_HEIGHT_DEMO=0,H36B_SCENE_LIGHTING=1)},
    "sky-fog":SKY,
    "cellular-cloud":{**SKY,**env(H36B_CLOUD_CELLULAR=1)},
    "detailed-cloud":{**SKY,**env(H36B_CLOUD_DETAIL=1)},
    "cumulus-cloud":CUMULUS,
    "fast-cumulus":FAST,
    "cached-cumulus":CACHED,
    "async-cumulus":ASYNC,
    "adaptive-cumulus":{**ASYNC,**env(H36B_ADAPTIVE_MARCH=1)},
    "planetary-clouds":PLANET,
    "fast-planetary":{**PLANET,**env(H36B_FAST_PLANETARY=1)},
    "specialized-planetary":{**PLANET,**env(H36B_PLANETARY_SPECIALIZATION=1,H36B_DEFER_UNIVERSAL=1,
        H36B_FAST_PLANETARY=0,H36B_ANALYTIC_PLANETARY_SOLAR=0,H36B_PLANETARY_HALF_RES=0,
        H36B_EXACT_PLANETARY=0,H36B_PLANETARY_LATTICE_CACHE=0,H36B_PLANETARY_CORNER_HASH=0,
        H36B_PLANETARY_ZERO_WORK=0,H36B_PLANETARY_GRADIENT_ATLAS=0,H36B_PLANETARY_SOLAR_REUSE=0)},
    "project-horizon-cumulus":PROJECT,
    "project-horizon-play":{**PROJECT,**env(GPU="nvidia")},
    "project-horizon-remaster":{**PROJECT,**env(GPU="nvidia"),"BLACK_HORIZON_PLAYABLE_REMASTER":"1"},
}
BROWSER={"webgl1":"wasm-webgl1","webgl2":"wasm","webgpu":"wasm-webgpu"}


def profile_delta(profile,backend=None,aerial=False,nofog=False,noclouds=False):
    if profile not in PROFILES:
        raise ValueError("Not a native profile")
    delta=dict(PROFILES[profile])
    if backend is not None:
        delta["BLACK_ENGINE_BACKEND"]=backend
    if aerial or nofog or noclouds:
        if profile!="horizon":
            raise ValueError("aerial, nofog and noclouds are options of the horizon profile")
        if aerial:delta["BLACK_ENGINE_AERIAL_WORLD_SCALE"]="2500"
        if nofog:delta["BLACK_ENGINE_HEIGHT_FOG"]="0"
        if noclouds:delta["BLACK_ENGINE_VOLUMETRIC_CLOUDS"]="0"
    return delta


def find_exe(explicit=None):
    if explicit:
        path=Path(explicit).expanduser().resolve()
        if path.is_file():return path
        raise ValueError("Explicit native executable does not exist")
    for path in (ROOT/"build/Release/black_engine.exe",ROOT/"build/black_engine.exe",
                 ROOT.parent/"black-engine-engine-only-build/native/Release/black_engine.exe",
                 ROOT.parent.parent/"Builds/black-engine-engine-only-build/native/Release/black_engine.exe"):
        if path.is_file():return path.resolve()
    raise ValueError("No existing native executable; pass --exe")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile",choices=tuple(PROFILES)+tuple(BROWSER),default="foundation")
    parser.add_argument("--backend",choices=("d3d12","vulkan","d3d11","d3d9","opengl"))
    parser.add_argument("--exe")
    parser.add_argument("--out",type=Path,help="Existing browser artifact directory")
    parser.add_argument("--verify",action="store_true",help="CPU-only Project Horizon asset closure")
    parser.add_argument("--dry-run",action="store_true",help="Print chosen profile without launching anything")
    parser.add_argument("--list",action="store_true")
    parser.add_argument("--aerial",action="store_true")
    parser.add_argument("--nofog",action="store_true")
    parser.add_argument("--noclouds",action="store_true")
    args=parse_cli(parser,"launch-preview")
    if args.list:
        print("\n".join([*( "native:"+name for name in PROFILES),*( "browser:"+name for name in BROWSER)]))
        return 0
    if args.profile in BROWSER:
        if args.backend or args.exe or args.verify or args.aerial or args.nofog or args.noclouds:
            raise ValueError("Native options cannot be used with a browser smoke profile")
        out=(args.out or ROOT/"build"/BROWSER[args.profile]).resolve()
        cmd=[sys.executable,str(ROOT/"tools/browser/run_browser_smoke.py"),args.profile,"--out",str(out)]
        if args.dry_run:
            print(json.dumps({"profile":args.profile,"mode":"browser-smoke","out":str(out)},indent=2))
            return 0
        return subprocess.run(cmd,cwd=ROOT,check=False).returncode
    delta=profile_delta(args.profile,args.backend,args.aerial,args.nofog,args.noclouds)
    project=args.profile.startswith("project-horizon")
    if args.verify and not project:
        raise ValueError("--verify is available for Project Horizon profiles only")
    if args.out:
        raise ValueError("--out applies only to browser smoke profiles")
    if args.dry_run:
        print(json.dumps({"profile":args.profile,"native_windows_only":True,"environment":delta,"verify":args.verify},indent=2))
        return 0
    if sys.platform!="win32":
        raise ValueError("Native preview is supported on Windows only; use a browser profile for existing WASM artifacts")
    exe=find_exe(args.exe or (os.environ.get("BLACK_ENGINE_HORIZON_EXE") if project else None))
    child=os.environ.copy()
    for key,value in delta.items():
        if value is None:child.pop(key,None)
        else:child[key]=value
    if project:
        child.setdefault("BLACK_ENGINE_HORIZON_ROOT",str(ROOT))
        if child["BLACK_ENGINE_BACKEND"]=="d3d12":child.setdefault("BLACK_ENGINE_D3D12_OFFLINE_SHADERS","1")
    cmd=[str(exe)]
    if args.verify:cmd.append("--verify-horizon-assets")
    return subprocess.run(cmd,cwd=ROOT,env=child,check=False).returncode


if __name__=="__main__":
    try:sys.exit(main())
    except (ValueError,OSError) as exc:
        report_error("launch-preview","command failed",exc)
        sys.exit(2)
