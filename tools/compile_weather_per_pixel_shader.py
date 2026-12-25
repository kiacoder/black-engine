"""H3.6B-006 canonical perspective weather GLSL -> checked-in validated SPIR-V."""
from __future__ import annotations
from shaders.spirv_artifacts import output_matches
import argparse
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT=pathlib.Path(__file__).resolve().parents[1]
SHADERS=ROOT/"engine"/"shaders"
SOURCE=SHADERS/"black_horizon_weather_per_pixel_sources.h"
FRAG=SHADERS/"black_horizon_weather_per_pixel.frag"
SPV=SHADERS/"black_horizon_weather_per_pixel_frag.spv"
ARRAY=SHADERS/"generated"/"black_horizon_weather_per_pixel_frag.h"

def tool(name: str) -> pathlib.Path:
    if match:=shutil.which(name):
        return pathlib.Path(match)
    ndk=pathlib.Path.home()/"AppData"/"Local"/"Android"/"Sdk"/"ndk"
    for candidate in sorted(ndk.glob(f"*/shader-tools/windows-x86_64/{name}.exe"),reverse=True):
        if candidate.is_file():return candidate
    raise RuntimeError(f"Missing {name}")

def canonical() -> str:
    source=SOURCE.read_text(encoding="utf-8")
    match=re.search(r'kWeatherPerPixelGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',source,re.S)
    if not match:raise RuntimeError("Cannot locate canonical GLSL")
    return match.group(1)

def header(data: bytes) -> str:
    if len(data)%4 or data[:4]!=bytes.fromhex("03022307"):
        raise RuntimeError("Invalid SPIR-V")
    words=struct.unpack("<"+str(len(data)//4)+"I",data)
    return "{\n"+"\n".join(
        ",".join(f"0x{w:08x}" for w in words[i:i+4])+","
        for i in range(0,len(words),4))+"\n}\n"

def main() -> int:
    parser=argparse.ArgumentParser()
    group=parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--write",action="store_true")
    group.add_argument("--check",action="store_true")
    args=parser.parse_args()
    text=canonical()
    with tempfile.TemporaryDirectory(prefix="bh-weather-pixel-") as temp:
        folder=pathlib.Path(temp)
        src=folder/"weather.frag"
        dst=folder/"weather.spv"
        src.write_text(text,encoding="utf-8",newline="\n")
        subprocess.run([str(tool("glslc")),"--target-env=vulkan1.0",
                        "-fshader-stage=frag",str(src),"-o",str(dst)],
                       capture_output=True,text=True,check=True)
        subprocess.run([str(tool("spirv-val")),"--target-env","vulkan1.0",str(dst)],
                       capture_output=True,text=True,check=True)
        data=dst.read_bytes()
        generated=header(data)
        if args.write:
            FRAG.write_text(text,encoding="utf-8",newline="\n")
            SPV.write_bytes(data)
            ARRAY.write_text(generated,encoding="ascii",newline="\n")
            print(f"Per-pixel shader synchronized: {len(data)} SPIR-V bytes")
            return 0
        valid=FRAG.read_text(encoding="utf-8")==text and SPV.read_bytes()==data and output_matches(ARRAY,generated)
        print("Per-pixel shader:", "SYNCED" if valid else "STALE")
        return 0 if valid else 1

if __name__=="__main__":
    try:sys.exit(main())
    except (OSError,RuntimeError,ValueError,subprocess.CalledProcessError) as e:
        print(f"Shader generation error: {e}",file=sys.stderr)
        sys.exit(2)
