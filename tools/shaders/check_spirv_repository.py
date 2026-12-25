"""Compiler-free inventory and byte parity of canonical SPIR-V/header pairs.

This checks the currently retained duplicate representations; it does not
claim source/toolchain reproducibility or rewrite published Git history.
"""
from pathlib import Path
import re
import struct
import sys

SHADERS=Path(__file__).resolve().parents[2]/"engine"/"shaders"
LEGACY={"black_horizon_lit.spv":"black_horizon_lit_frag.h"}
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

def check(shaders: Path=SHADERS):
    pairs=0
    binary_bytes=0
    header_bytes=0
    for binary in sorted(shaders.glob("*.spv")):
        header=shaders/"generated"/LEGACY.get(binary.name,binary.stem+".h")
        data=binary.read_bytes()
        if len(data)<20 or len(data)%4 or data[:4]!=bytes.fromhex("03022307"):
            raise ValueError("invalid SPIR-V header: "+binary.name)
        raw=header.read_bytes()
        if decode_header(raw.decode("ascii"))!=data:
            raise ValueError("SPIR-V/header byte mismatch: "+binary.name)
        pairs+=1
        binary_bytes+=len(data)
        header_bytes+=len(raw)
    if pairs==0:
        raise ValueError("empty SPIR-V inventory")
    return pairs,binary_bytes,header_bytes

if __name__=="__main__":
    try:
        pairs,binary,header=check()
        print(f"Verified {pairs} exact SPIR-V/header pairs: {binary:,} binary bytes; {header:,} generated header bytes")
    except (OSError,ValueError) as error:
        print(f"SPIR-V inventory failed: {error}",file=sys.stderr)
        raise SystemExit(1)
