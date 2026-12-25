"""Regression: unrestricted fly-camera crosses the atmosphere ground boundary.

The native GPU probe moves the real renderer camera through the showcase's
lower geometry, crosses y=0, then returns to the original viewpoint.
Atmosphere sampling may clamp; camera geometry and captured output may not.
"""
from __future__ import annotations
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import json
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import black_lab as lab

HEIGHTS=(1.36,0.35,-0.40,-1.25,1.36)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--exe",required=True)
    parser.add_argument("--output",required=True)
    args=parse_cli(parser,"black_horizon_camera_boundary_verify")
    out=Path(args.output).resolve()
    out.mkdir(parents=True,exist_ok=True)
    per_api={}
    for api in ("d3d12","vulkan"):
        data=lab.native_run(Path(args.exe).resolve(),out/api,
                            mode="camera_boundary",backend=api,
                            frames=len(HEIGHTS),count=0,seed=20261123,timeout=150)
        records=data["records"]
        checks=[]
        for i,(y,record) in enumerate(zip(HEIGHTS,records)):
            observed=record.get("atmosphere_camera_altitude_m")
            expected=max(0.0,y)
            if observed is None or abs(observed-expected)>0.02:
                raise lab.LabError(
                    f"{api} frame {i}: camera y={y}, atmosphere reference={observed}, expected={expected}")
            checks.append({"camera_world_y":y,"atmosphere_reference_m":observed,
                           "frame_serial":record["renderer_frame_serial"]})
        same_view=lab.image_metrics(
            Path(data["captures"][0]),Path(data["captures"][-1]),
            out/f"{api}_return_delta.png")
        if same_view["mean_abs_channel"]>0.25:
            raise lab.LabError(f"{api}: returning to original camera does not reproduce its image: {same_view}")
        per_api[api]={"camera_path":checks,"return_view_comparison":same_view,
                      "captures":data["captures"]}
    comparisons=[]
    for i in range(len(HEIGHTS)):
        metrics=lab.image_metrics(
            Path(per_api["d3d12"]["captures"][i]),
            Path(per_api["vulkan"]["captures"][i]),
            out/f"cross_api_{i}.png")
        if (metrics["mean_abs_channel"]>1.0 or
            metrics["max_channel_diff"]>16 or
            metrics["changed_pixel_fraction"]>0.25):
            raise lab.LabError(f"frame {i}: backend image parity failed: {metrics}")
        comparisons.append(metrics)
    lab.save_json(out/"camera_boundary_acceptance.json",
                  {"status":"PASS","per_api":per_api,"cross_backend":comparisons,
                   "note":"Real camera moves below ground; only atmospheric sampling altitude is clamped"})
    print(json.dumps({"status":"PASS","frames_per_backend":len(HEIGHTS),
                      "min_world_camera_y":min(HEIGHTS),
                      "max_cross_backend_rgb_error":max(x["mean_abs_channel"] for x in comparisons)},
                     indent=2))
    return 0

if __name__=="__main__":
    try:
        sys.exit(main())
    except (lab.LabError,OSError,ValueError,KeyError) as exc:
        report_error("black_horizon_camera_boundary_verify","CAMERA FLIGHT FAIL",exc)
        sys.exit(1)
