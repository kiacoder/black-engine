"""Black-Horizon H3.5B.1 local aerial-preview GPU regression.

Verifies real near/far camera captures against the same material with the
effect disabled, both D3D12 and Vulkan, and cross-API full-frame parity.
Only the classic GGX preview is currently supported: the local-atmosphere
approximation maps each engine world unit to a configurable number of metres.
"""
from __future__ import annotations
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import json
from pathlib import Path
import subprocess
import sys

from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parent))
import black_lab as lab

def center_rgb(path:str)->tuple[int,int,int]:
    with Image.open(path) as img:
        rgb=img.convert("RGB")
        return rgb.getpixel((rgb.width//2,rgb.height//2))

def main()->int:
    parser=argparse.ArgumentParser()
    parser.add_argument("--exe",required=True)
    parser.add_argument("--output",required=True)
    args=parse_cli(parser,"black_horizon_aerial_verify")
    exe=Path(args.exe).resolve()
    dest=Path(args.output).resolve()
    dest.mkdir(parents=True,exist_ok=True)
    check=subprocess.run(
        [sys.executable,str(Path(__file__).with_name("compile_preview_shader.py")),
         "--check"],cwd=lab.ROOT,text=True,
        stdout=subprocess.PIPE,stderr=subprocess.STDOUT,check=False,timeout=20)
    if check.returncode:
        raise lab.LabError("Vulkan SPIR-V does not match canonical preview GLSL: "+check.stdout)
    data={}
    for api in ("d3d12","vulkan"):
        data[api]={}
        for mode in ("aerial_off","aerial_on"):
            result=lab.native_run(exe,dest/api/mode,
                mode=mode,backend=api,seed=9871,frames=2,count=0,timeout=120)
            samples=[center_rgb(path) for path in result["captures"]]
            data[api][mode]={"captures":result["captures"],"samples":samples}
        before=data[api]["aerial_off"]["samples"]
        after=data[api]["aerial_on"]["samples"]
        near=sum(abs(a-b) for a,b in zip(before[0],after[0]))
        far=sum(abs(a-b) for a,b in zip(before[1],after[1]))
        if (max(abs(a-b) for a,b in zip(before[0],before[1]))>1 or
            near<1 or far<near+5):
            raise lab.LabError(
                f"{api}: no measurable increase with view distance "
                f"(disabled={before}, enabled={after}, nearDelta={near}, farDelta={far})")
        data[api]["difference_per_center_pixel"]={
            "near_abs_rgb_sum":near,"far_abs_rgb_sum":far}
    comparisons=[]
    for frame in range(2):
        a=Path(data["d3d12"]["aerial_on"]["captures"][frame])
        b=Path(data["vulkan"]["aerial_on"]["captures"][frame])
        metrics=lab.image_metrics(a,b,dest/f"cross_api_diff_{frame}.png")
        if (metrics["mean_abs_channel"]>0.75 or
            metrics["max_channel_diff"]>24 or
            metrics["changed_pixel_fraction"]>0.20):
            raise lab.LabError(f"H3.5B aerial preview diverged across APIs: {metrics}")
        comparisons.append(metrics)
    summary={"status":"PASS","near_far_world_units":[4.0,25.0],
        "preview_meters_per_world_unit":2500.0,
        "per_api":data,"cross_api_enabled":comparisons,
        "limits":"classic preview only; local homogeneous single-scattering approximation, not physical froxel/integrated volumetric atmosphere"}
    lab.save_json(dest/"aerial_preview_acceptance.json",summary)
    print(json.dumps({"status":"PASS",
        "near_far_center_pixels":{
            api:{m:data[api][m]["samples"] for m in ("aerial_off","aerial_on")}
            for api in ("d3d12","vulkan")},
        "cross_api_mean_rgb_diff":[c["mean_abs_channel"] for c in comparisons]},
        indent=2))
    return 0

if __name__=="__main__":
    try:sys.exit(main())
    except (lab.LabError,OSError,ValueError,KeyError,subprocess.SubprocessError) as exc:
        report_error("black_horizon_aerial_verify","BLACK_HORIZON_H35B_FAIL",exc)
        sys.exit(1)
