"""Compile and validate the standalone final SDR display adjustment pass."""
from shaders.spirv_artifacts import output_matches
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from compile_preview_shader import find_tool, generated_header, SHADERS

p = argparse.ArgumentParser()
m = p.add_mutually_exclusive_group(required=True)
m.add_argument("--write", action="store_true")
m.add_argument("--check", action="store_true")
args = p.parse_args()
name = "black_display_adjustment"
src = re.search(r'kDisplayAdjustmentPixelGlsl\[\]\s*=\s*R"BH\((.*?)\)BH"',
                (SHADERS / "black_horizon_sampled_sources.h").read_text(), re.S).group(1)
with tempfile.TemporaryDirectory() as tmp:
    a = Path(tmp) / "display.frag"
    b = Path(tmp) / "display.spv"
    a.write_text(src, encoding="utf-8", newline="\n")
    subprocess.run([str(find_tool("glslc")), "--target-env=vulkan1.0",
                    "-fshader-stage=frag", str(a), "-o", str(b)], check=True)
    subprocess.run([str(find_tool("spirv-val")), "--target-env", "vulkan1.0", str(b)], check=True)
    data = b.read_bytes()
for k, v in {SHADERS / (name + ".frag"): src.encode(),
             SHADERS / (name + "_frag.spv"): data,
             SHADERS / ("generated/" + name + "_frag.h"): generated_header(data).encode()}.items():
    if args.write:
        k.write_bytes(v)
    elif not output_matches(k, v):
        raise SystemExit("stale display adjustment shader: " + str(k))
print("Display adjustment SPIR-V validated", len(data), "bytes")
