"""Build and validate the canonical certified mixed frontier compute shader."""
from shaders.spirv_artifacts import output_matches
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from compile_preview_shader import find_tool, SHADERS

p = argparse.ArgumentParser(description=__doc__)
m = p.add_mutually_exclusive_group(required=True)
m.add_argument("--write", action="store_true")
m.add_argument("--check", action="store_true")
args = p.parse_args()
name = "black_mesh_certified_frontier"
embedded = (SHADERS / (name + "_sources.h")).read_text(encoding="utf-8")
def source(symbol):
    match = re.search(r'inline constexpr char ' + symbol + r'\[\] = R"SH\((.*?)\)SH";', embedded, re.S)
    if not match:
        raise ValueError("Missing canonical shader source: " + symbol)
    return match.group(1).encode("utf-8")
for name, symbol in (("black_mesh_certified_frontier", "kCertifiedFrontier"),
                     ("black_mesh_certified_resident_args", "kCertifiedResidentArgs")):
    hlsl = source(symbol + "Hlsl")
    glsl = source(symbol + "Glsl")
    with tempfile.TemporaryDirectory() as tmp:
        a = Path(tmp) / (name + ".comp")
        b = Path(tmp) / (name + ".spv")
        a.write_bytes(glsl)
        subprocess.run([str(find_tool("glslc")), "--target-env=vulkan1.0",
                        "-fshader-stage=comp", str(a), "-o", str(b)], check=True)
        subprocess.run([str(find_tool("spirv-val")), "--target-env", "vulkan1.0", str(b)], check=True)
        data = b.read_bytes()
    for path, candidate in {SHADERS / (name + ".hlsl"): hlsl,
                            SHADERS / (name + ".comp"): glsl,
                            SHADERS / (name + "_comp.spv"): data}.items():
        if args.write:
            path.write_bytes(candidate)
        elif not output_matches(path, candidate):
            raise SystemExit("stale certified shader: " + str(path))
    print(name, "SPIR-V validated", len(data), "bytes")
