"""Black-Horizon H3.5A real GPU daylight/sunset cross-backend acceptance.

Launches actual Black Engine's D3D12 and Vulkan renderer through the native
sun_coupling fixture. The native harness checks surface direct-Sun behavior;
this runner adds full-frame, non-flipped image parity across both APIs.
"""
from __future__ import annotations
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import black_lab as lab

def main() -> int:
    parser=argparse.ArgumentParser()
    parser.add_argument("--exe",required=True)
    parser.add_argument("--output",required=True)
    args=parse_cli(parser,"black_horizon_h35_verify")
    root=Path(args.output).resolve()
    root.mkdir(parents=True,exist_ok=True)
    exe=Path(args.exe).resolve()
    captures={}
    for backend in ("d3d12","vulkan"):
        captures[backend]=lab.native_run(
            exe,root/backend,mode="sun_coupling",backend=backend,
            seed=9871,count=0,frames=3,timeout=150)
        output=(root/backend/"native.log").read_text(encoding="utf-8")
        if "BLACK_HORIZON_H35_SURFACE PASS" not in output:
            raise lab.LabError(backend+" H3.5A physical surface oracle did not execute")
    comparisons=[]
    for frame in range(3):
        a=Path(captures["d3d12"]["captures"][frame])
        b=Path(captures["vulkan"]["captures"][frame])
        metric=lab.image_metrics(a,b,root/f"cross_backend_diff_{frame}.png")
        ok=(metric["mean_abs_channel"]<=1.0 and
            metric["max_channel_diff"]<=8 and
            metric["changed_pixel_fraction"]<=0.20)
        comparisons.append({"frame":frame,"comparison":metric,"pass":ok})
    output={"status":"PASS" if all(x["pass"] for x in comparisons) else "FAIL",
            "comparisons":comparisons,
            "scope":"Actual 3-frame D3D12/Vulkan HDR sky+surface capture; no post-flipping",
            "fixtures":{"d3d12":captures["d3d12"]["sha256"],
                        "vulkan":captures["vulkan"]["sha256"]}}
    lab.save_json(root/"h35_acceptance.json",output)
    print(json.dumps({"status":output["status"],
                      "frame_mean_errors":[x["comparison"]["mean_abs_channel"]
                                           for x in comparisons]},
                     indent=2))
    return 0 if output["status"]=="PASS" else 1

if __name__=="__main__":
    try:
        sys.exit(main())
    except (lab.LabError,OSError,ValueError) as exc:
        report_error("black_horizon_h35_verify","H3.5A verification failed",exc)
        sys.exit(2)
