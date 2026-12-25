"""Rebuild the canonical Vulkan SPIR-V for Black-Horizon atmosphere background.

Vulkan RHI intentionally matches GLSL source text and uses checked-in SPIR-V.
Editing *_sources.h alone would produce a stale visual result on Vulkan.
Run --write to update GLSL .frag, .spv and generated uint32 header together;
run --check to validate they are synchronized without modifying files.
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

ROOT=pathlib.Path(__file__).resolve().parents[1]
SHADERS=ROOT/"engine"/"shaders"
SOURCE=SHADERS/"black_horizon_atmosphere_background_sources.h"
FRAG=SHADERS/"black_horizon_atmosphere_background.frag"
SPV=SHADERS/"black_horizon_atmosphere_background_frag.spv"
ARRAY=SHADERS/"generated"/"black_horizon_atmosphere_background_frag.h"

def find_tool(name: str)->pathlib.Path:
    resolved=shutil.which(name)
    if resolved:return pathlib.Path(resolved)
    ndk=pathlib.Path.home()/"AppData"/"Local"/"Android"/"Sdk"/"ndk"
    for candidate in sorted(ndk.glob("*/shader-tools/windows-x86_64/"+name+".exe"),reverse=True):
        if candidate.is_file():return candidate
    raise RuntimeError(f"Missing shader tool {name}; install Android NDK shader-tools or put it on PATH")

def canonical()->str:
    text=SOURCE.read_text(encoding="utf-8")
    found=re.search(r'kAtmosphereBackgroundPixelGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',text,re.S)
    if not found:raise RuntimeError("Canonical kAtmosphereBackgroundPixelGlsl not found")
    return found.group(1)

def generated_header(data:bytes)->str:
    if len(data)%4 or data[:4]!=bytes.fromhex("03022307"):
        raise RuntimeError("Invalid SPIR-V byte stream")
    words=struct.unpack("<"+str(len(data)//4)+"I",data)
    lines=[]
    for i in range(0,len(words),4):
        lines.append(",".join(f"0x{w:08x}" for w in words[i:i+4])+",")
    return "{\n"+"\n".join(lines)+"\n}\n"

def main()->int:
    parser=argparse.ArgumentParser()
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write",action="store_true")
    mode.add_argument("--check",action="store_true")
    args=parser.parse_args()
    raw=canonical()
    compiler=find_tool("glslc")
    validator=find_tool("spirv-val")
    with tempfile.TemporaryDirectory(prefix="black-horizon-spirv-") as temp:
        folder=pathlib.Path(temp)
        src=folder/"atmosphere_background.frag"
        dst=folder/"atmosphere_background.spv"
        src.write_text(raw,encoding="utf-8",newline="\n")
        subprocess.run([str(compiler),"--target-env=vulkan1.0",
                        "-fshader-stage=frag",str(src),"-o",str(dst)],
                       check=True,capture_output=True,text=True)
        subprocess.run([str(validator),"--target-env","vulkan1.0",str(dst)],
                       check=True,capture_output=True,text=True)
        bytesout=dst.read_bytes()
        header=generated_header(bytesout)
        if args.write:
            FRAG.write_text(raw,encoding="utf-8",newline="\n")
            SPV.write_bytes(bytesout)
            ARRAY.write_text(header,encoding="ascii",newline="\n")
            print(f"Updated {FRAG.name}, {SPV.name}, generated/{ARRAY.name} ({len(bytesout)} SPIR-V bytes)")
            return 0
        valid=(FRAG.read_text(encoding="utf-8")==raw and
               SPV.read_bytes()==bytesout and
               output_matches(ARRAY,header))
        print("Canonical Vulkan atmosphere background SPIR-V:", "SYNCED" if valid else "STALE")
        return 0 if valid else 1

if __name__=="__main__":
    try:sys.exit(main())
    except (OSError,ValueError,RuntimeError,subprocess.CalledProcessError) as exc:
        print(f"Preview shader build failed: {exc}",file=sys.stderr)
        sys.exit(2)
