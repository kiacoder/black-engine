"""Canonical H3.6B-005 weather dual-sampled GLSL -> checked-in SPIR-V.

Run --write after editing the canonical GLSL; run --check for CI.
Requires Android NDK glslc and spirv-val (no runtime shader compiler).
"""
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

ROOT = pathlib.Path(__file__).resolve().parents[1]
SHADERS = ROOT / "engine" / "shaders"
SRC = SHADERS / "black_horizon_sampled_sources.h"
FRAG = SHADERS / "black_horizon_weather_dual.frag"
SPV = SHADERS / "black_horizon_weather_dual_frag.spv"
HEADER = SHADERS / "generated" / "black_horizon_weather_dual_frag.h"

def tool(name: str) -> pathlib.Path:
    if path := shutil.which(name):
        return pathlib.Path(path)
    ndk = pathlib.Path.home() / "AppData" / "Local" / "Android" / "Sdk" / "ndk"
    for candidate in sorted(ndk.glob(f"*/shader-tools/windows-x86_64/{name}.exe"), reverse=True):
        if candidate.is_file():
            return candidate
    raise RuntimeError(f"Missing {name}; install Android NDK shader-tools")

def canonical() -> str:
    source = SRC.read_text(encoding="utf-8")
    match = re.search(
        r'kWeatherDualHdrDepthPixelGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',
        source, re.DOTALL)
    if not match:
        raise RuntimeError("Weather dual sampled canonical source not found")
    return match.group(1)

def header_bytes(spv: bytes) -> str:
    if len(spv) % 4 or spv[:4] != bytes.fromhex("03022307"):
        raise RuntimeError("Invalid SPIR-V bytes")
    words = struct.unpack("<" + str(len(spv)//4) + "I", spv)
    lines = [
        ",".join(f"0x{word:08x}" for word in words[i:i+4]) + ","
        for i in range(0,len(words),4)
    ]
    return "{\n" + "\n".join(lines) + "\n}\n"

def main() -> int:
    parser = argparse.ArgumentParser()
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--check", action="store_true")
    group.add_argument("--write", action="store_true")
    args = parser.parse_args()
    source = canonical()
    with tempfile.TemporaryDirectory(prefix="black-horizon-weather-") as temp:
        folder = pathlib.Path(temp)
        raw = folder / "weather.frag"
        binary = folder / "weather.spv"
        raw.write_text(source, encoding="utf-8", newline="\n")
        subprocess.run([str(tool("glslc")),"--target-env=vulkan1.0",
                        "-fshader-stage=frag",str(raw),"-o",str(binary)],
                       check=True, capture_output=True, text=True)
        subprocess.run([str(tool("spirv-val")),"--target-env","vulkan1.0",
                        str(binary)],check=True,capture_output=True,text=True)
        spv = binary.read_bytes()
        header = header_bytes(spv)
        if args.write:
            FRAG.write_text(source, encoding="utf-8", newline="\n")
            SPV.write_bytes(spv)
            HEADER.write_text(header, encoding="ascii", newline="\n")
            print(f"Weather GLSL/SPIR-V synced: {len(spv)} bytes")
            return 0
        ok = (FRAG.read_text(encoding="utf-8")==source and
              SPV.read_bytes()==spv and
              output_matches(HEADER,header))
        print("Weather dual sampled SPIR-V:", "SYNCED" if ok else "STALE")
        return 0 if ok else 1

if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,RuntimeError,subprocess.CalledProcessError) as e:
        print(f"Weather shader generation failed: {e}",file=sys.stderr)
        sys.exit(2)
