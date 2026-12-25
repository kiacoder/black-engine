"""Compiler-free canonical SPIR-V inventory and materialization parity.

Supply --materialized-dir to verify the actual CMake-generated headers.
Source-only generated headers (without a matching binary) remain untouched.
"""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import sys
from spirv_artifacts import header_bytes,module_header_name

ROOT=Path(__file__).resolve().parents[2]
SHADERS=ROOT/"engine"/"shaders"
WORD=re.compile(r"0x[0-9a-fA-F]{8}")

def decode_header(text: str) -> bytes:
    text=text.strip()
    if not text.startswith("{") or not text.endswith("}"):
        raise ValueError("expected a braced SPIR-V word array")
    tokens=[token.strip() for token in text[1:-1].split(",")]
    if not tokens or tokens[-1]:
        raise ValueError("expected a trailing SPIR-V word delimiter")
    words=tokens[:-1]
    if not words or any(not WORD.fullmatch(word) for word in words):
        raise ValueError("invalid SPIR-V word")
    return struct.pack("<"+str(len(words))+"I",*(int(word,16) for word in words))

def check(shaders: Path=SHADERS, materialized_dir: Path|None=None):
    pairs=0
    binary_bytes=0
    header_total=0
    for binary in sorted(shaders.glob("*.spv")):
        data=binary.read_bytes()
        expected=header_bytes(data)
        raw=(materialized_dir/module_header_name(binary)).read_bytes() if materialized_dir else expected
        if raw!=expected or decode_header(raw.decode("ascii"))!=data:
            raise ValueError("SPIR-V/header byte mismatch: "+binary.name)
        pairs+=1
        binary_bytes+=len(data)
        header_total+=len(raw)
    if pairs==0:
        raise ValueError("empty SPIR-V inventory")
    return pairs,binary_bytes,header_total

def reject_tracked_duplicates():
    result=subprocess.run(["git","ls-files","-z","engine/shaders/generated"],cwd=ROOT,
                          capture_output=True,check=True)
    tracked=set(result.stdout.decode("utf-8").split("\0"))
    for binary in SHADERS.glob("*.spv"):
        header="engine/shaders/generated/"+module_header_name(binary)
        if header in tracked:
            raise ValueError("Duplicate generated header is tracked: "+header)

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--materialized-dir",type=Path)
    args=parser.parse_args()
    try:
        # Source release archives may be exported without Git metadata.
        if (ROOT/".git").exists():
            reject_tracked_duplicates()
        pairs,binary,header=check(materialized_dir=args.materialized_dir)
        print(f"Verified {pairs} canonical SPIR-V modules: {binary:,} binary bytes; {header:,} derived header bytes")
    except (OSError,ValueError,subprocess.CalledProcessError) as error:
        print(f"SPIR-V inventory failed: {error}",file=sys.stderr)
        raise SystemExit(1)
