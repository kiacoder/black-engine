"""Verify or regenerate the four canonical Horizon material SPIR-V pairs.

--check verifies the GLSL source literals, standalone binaries, embedded word
arrays and generation manifest without requiring compiler installation.
--compile-check additionally recompiles using the recorded compiler version.
--write generates and validates all four pairs before updating tracked files.
"""
from __future__ import annotations

from spirv_artifacts import output_matches
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SHADERS = ROOT / "engine" / "shaders"
MANIFEST = SHADERS / "generated" / "black_horizon_material_spirv_manifest.json"
PAIRS = (
    ("black_horizon_uv_textured_pbr", "black_horizon_uv_textured_pbr_sources.h", "kUvTexturedPbrPixelGlsl"),
    ("black_horizon_normal_mapped_pbr", "black_horizon_normal_mapped_pbr_sources.h", "kNormalMappedPbrPixelGlsl"),
    ("black_horizon_uv_emissive_pbr", "black_horizon_emissive_pbr_sources.h", "kUvEmissivePbrPixelGlsl"),
    ("black_horizon_normal_emissive_pbr", "black_horizon_emissive_pbr_sources.h", "kNormalEmissivePbrPixelGlsl"),
)
FLAGS = ["--target-env=vulkan1.0", "-fshader-stage=frag"]


def tool(name: str, explicit: str | None) -> str:
    if explicit and (path := shutil.which(explicit)):
        return path
    if explicit and Path(explicit).is_file():
        return explicit
    if explicit and explicit != name:
        raise RuntimeError(f"Missing specified {name}: {explicit}")
    if path := shutil.which(name):
        return path
    ndk = Path.home() / "AppData" / "Local" / "Android" / "Sdk" / "ndk"
    candidates = sorted(ndk.glob(f"*/shader-tools/windows-x86_64/{name}.exe"), reverse=True)
    if candidates:
        return str(candidates[0])
    raise RuntimeError(f"Missing {name}; use the recorded NDK shader toolchain")


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def source(stem: str, header: str, symbol: str) -> bytes:
    text = (SHADERS / header).read_text(encoding="utf-8")
    match = re.search(r"\b" + symbol + r'\[\]\s*=\s*R"BH\((.*?)\)BH"', text, re.S)
    if not match:
        raise RuntimeError(f"Canonical source missing: {symbol}")
    exact = match.group(1).encode("utf-8")
    if (SHADERS / (stem + ".frag")).read_text(encoding="utf-8").encode("utf-8") != exact:
        raise RuntimeError(f"Standalone GLSL differs from canonical source: {stem}")
    return exact


def header_bytes(binary: bytes) -> str:
    if len(binary) < 20 or len(binary) % 4 or binary[:4] != bytes.fromhex("03022307"):
        raise RuntimeError("Invalid SPIR-V module header")
    words = struct.unpack("<" + str(len(binary) // 4) + "I", binary)
    lines = [",".join(f"0x{word:08x}" for word in words[i:i+4]) + ","
             for i in range(0, len(words), 4)]
    return "{\n" + "\n".join(lines) + "\n}\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--compile-check", action="store_true")
    mode.add_argument("--write", action="store_true")
    parser.add_argument("--glslc")
    parser.add_argument("--spirv-val")
    args = parser.parse_args()
    pairs = [(stem, source(stem, header, symbol)) for stem, header, symbol in PAIRS]
    generated = {}
    if args.write or args.compile_check:
        compiler = tool("glslc", args.glslc)
        validator = tool("spirv-val", args.spirv_val)
        version = subprocess.run([compiler, "--version"], check=True, capture_output=True, text=True).stdout.strip()
        with tempfile.TemporaryDirectory(prefix="black-horizon-pbr-") as tmp:
            for stem, _ in pairs:
                raw = SHADERS / (stem + ".frag")
                out = Path(tmp) / (stem + ".spv")
                subprocess.run([compiler, *FLAGS, str(raw), "-o", str(out)], check=True)
                subprocess.run([validator, "--target-env", "vulkan1.0", str(out)], check=True)
                generated[stem] = out.read_bytes()
        manifest = {"compiler": version, "flags": FLAGS, "pairs": {
            stem: {"sourceSha256": digest(src), "spirvSha256": digest(generated[stem])}
            for stem, src in pairs}}
        if args.write:
            # Every shader has compiled and passed validation before writing.
            for stem, _ in pairs:
                binary = generated[stem]
                (SHADERS / (stem + "_frag.spv")).write_bytes(binary)
                (SHADERS / "generated" / (stem + "_frag.h")).write_text(
                    header_bytes(binary), encoding="ascii", newline="\n")
            MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    recorded = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if recorded["flags"] != FLAGS or set(recorded["pairs"]) != {stem for stem, _ in pairs}:
        raise RuntimeError("Shader generation manifest differs from required inventory")
    if args.compile_check and recorded["compiler"] != manifest["compiler"]:
        raise RuntimeError("Compiler differs from recorded toolchain; use the recorded version")
    for stem, src in pairs:
        binary = (SHADERS / (stem + "_frag.spv")).read_bytes()
        if not output_matches(SHADERS / "generated" / (stem + "_frag.h"), header_bytes(binary)):
            raise RuntimeError(f"SPIR-V/header mismatch: {stem}")
        if recorded["pairs"][stem] != {"sourceSha256": digest(src), "spirvSha256": digest(binary)}:
            raise RuntimeError(f"Regeneration required: {stem}")
        if args.compile_check and generated[stem] != binary:
            raise RuntimeError(f"Fresh compile differs: {stem}")
        print(f"PASS {stem}: {len(binary)} bytes")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"Shader sync failed: {error}")
