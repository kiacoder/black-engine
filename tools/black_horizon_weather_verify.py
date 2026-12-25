"""Black-Horizon H3.6A: physically based sky + fog and cloud GPU gate.

Run four orthogonal on/off modes on real D3D12 and Vulkan, plus a live
same-renderer fog/cloud toggle sequence. Reject stale SPIR-V, frozen skies,
lower-half blackness, object-lighting mutation, bad API parity and needless
physical sky LUT regeneration. The implementation remains *sky-background*
only, not full froxel/terrain fog/cloud shadows.
"""
from __future__ import annotations
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import json
from pathlib import Path
import subprocess
import sys
from PIL import Image, ImageChops, ImageStat
sys.path.insert(0,str(Path(__file__).resolve().parent))
import black_lab as lab

MODES=("weather_off","weather_fog","weather_clouds","weather_both")
HEIGHT=0.30

def image(path:str)->Image.Image:
    with Image.open(path) as im:return im.convert("RGB")

def top_delta(a:Image.Image,b:Image.Image)->float:
    top=int(a.height*HEIGHT)
    return sum(ImageStat.Stat(ImageChops.difference(
        a.crop((0,0,a.width,top)),
        b.crop((0,0,b.width,top)))).mean)/3

def lower_black(a:Image.Image)->float:
    region=a.crop((0,int(a.height*.55),a.width,a.height))
    data=(region.get_flattened_data()
          if hasattr(region,"get_flattened_data") else region.getdata())
    return sum(max(px)<12 for px in data)/(region.width*region.height)

def cloud_patch_fraction(clear:Image.Image,clouds:Image.Image)->float:
    # A useful sky needs meaningful cloudy AND clear patches; an all-gray
    # ceiling should fail even if its average pixel delta is large.
    y=int(clear.height*.30)
    changed=ImageChops.difference(
        clear.crop((0,0,clear.width,y)),
        clouds.crop((0,0,clouds.width,y)))
    values=(changed.get_flattened_data()
            if hasattr(changed,"get_flattened_data") else changed.getdata())
    return sum(max(p)>12 for p in values)/(changed.width*changed.height)

def lower_fog_gradient(fog:Image.Image)->float:
    # Measure a strip away from the stage; clear sky below the horizon has
    # no geometry there. The old fog prototype was an almost flat gray wall.
    x=max(2,int(fog.width*.03))
    upper=fog.getpixel((x,int(fog.height*.58)))
    lower=fog.getpixel((x,int(fog.height*.93)))
    return sum(upper)/3.0-sum(lower)/3.0

def main()->int:
    parser=argparse.ArgumentParser()
    parser.add_argument("--exe",required=True)
    parser.add_argument("--output",required=True)
    args=parse_cli(parser,"black_horizon_weather_verify")
    out=Path(args.output).resolve()
    out.mkdir(parents=True,exist_ok=True)
    cmd=[sys.executable,str(Path(__file__).with_name(
        "compile_atmosphere_background_shader.py")),"--check"]
    sync=subprocess.run(cmd,cwd=lab.ROOT,timeout=20,
        stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    if sync.returncode:
        raise lab.LabError("Vulkan background shader is stale: "+sync.stdout)
    captures={}
    reports={}
    for api in ("d3d12","vulkan"):
        captures[api]={}
        reports[api]={}
        for mode in MODES:
            result=lab.native_run(Path(args.exe).resolve(),out/api/mode,
                mode=mode,backend=api,seed=20261123,count=0,frames=1,
                timeout=150)
            captures[api][mode]=result["captures"][0]
            reports[api][mode]=result["records"][0]
        off=image(captures[api]["weather_off"])
        fog=image(captures[api]["weather_fog"])
        clouds=image(captures[api]["weather_clouds"])
        both=image(captures[api]["weather_both"])
        metrics={
            "off_lower_black":lower_black(off),
            "fog_lower_black":lower_black(fog),
            "both_lower_black":lower_black(both),
            "cloud_upper_rgb_mae":top_delta(off,clouds),
            "cloud_with_fog_upper_rgb_mae":top_delta(fog,both),
            "cloud_patch_fraction":cloud_patch_fraction(off,clouds),
            "fog_downward_luminance_drop":lower_fog_gradient(fog),
            "sphere_center_max_diff":max(
                max(abs(x-y) for x,y in zip(
                    off.getpixel((off.width//2,off.height//2)),
                    pic.getpixel((pic.width//2,pic.height//2))))
                for pic in (fog,clouds,both))
        }
        reports[api]["metrics"]=metrics
        if (metrics["off_lower_black"]<0.4 or
            metrics["fog_lower_black"]>0.04 or
            metrics["both_lower_black"]>0.04 or
            metrics["cloud_upper_rgb_mae"]<2.0 or
            metrics["cloud_with_fog_upper_rgb_mae"]<1.0 or
            not .12<=metrics["cloud_patch_fraction"]<=.80 or
            metrics["fog_downward_luminance_drop"]<12.0 or
            metrics["sphere_center_max_diff"]>3):
            raise lab.LabError(f"{api}: weather visual acceptance failed: {metrics}")
        # Exercise live flags against the same UBO ring: off, fog, cloud, both.
        dynamic=lab.native_run(Path(args.exe).resolve(),out/api/"toggle",
            mode="weather_toggle",backend=api,seed=20261123,count=0,
            frames=4,timeout=150)
        reports[api]["live_toggle_rebuild_counts"]=[
            {n:r[n] for n in ("atmosphere_transmittance_builds",
                            "atmosphere_multiple_builds",
                            "atmosphere_sky_builds")}
            for r in dynamic["records"]]
        for idx,mode in enumerate(MODES):
            metric=lab.image_metrics(
                Path(dynamic["captures"][idx]),
                Path(captures[api][mode]),
                out/f"{api}_toggle_vs_{mode}.png")
            if metric["mean_abs_channel"]>0.20:
                raise lab.LabError(
                    f"{api}: weather live toggle stale or divergent at {mode}: {metric}")
        for r in dynamic["records"]:
            if any(r[name]!=1 for name in (
                "atmosphere_transmittance_builds",
                "atmosphere_multiple_builds","atmosphere_sky_builds")):
                raise lab.LabError(
                    f"{api}: weather flags rebuilt physical sky LUTs: {r}")
    parity={}
    for mode in MODES:
        metric=lab.image_metrics(
            Path(captures["d3d12"][mode]),Path(captures["vulkan"][mode]),
            out/f"cross_api_{mode}.png")
        if (metric["mean_abs_channel"]>0.75 or
            metric["max_channel_diff"]>20 or
            metric["changed_pixel_fraction"]>0.25):
            raise lab.LabError(f"backend mismatch in {mode}: {metric}")
        parity[mode]=metric
    summary={"status":"PASS","scope":"H3.6A sky-background fog/cloud preview",
             "capture_paths":captures,"backend_measurements":reports,
             "cross_backend":parity,
             "limitations":"fog currently sky background only; clouds procedural low-sample layer; no material fog, cloud shadows, weather animation or ground geometry"}
    lab.save_json(out/"weather_acceptance.json",summary)
    print(json.dumps({"status":"PASS","d3d12":reports["d3d12"]["metrics"],
                      "vulkan":reports["vulkan"]["metrics"],
                      "cross_backend_rgb_mae":{
                          mode:parity[mode]["mean_abs_channel"] for mode in MODES}},indent=2))
    return 0

if __name__=="__main__":
    try:sys.exit(main())
    except (lab.LabError,OSError,ValueError,KeyError,subprocess.SubprocessError) as exc:
        report_error("black_horizon_weather_verify","BLACK_HORIZON_WEATHER_FAIL",exc)
        sys.exit(1)
