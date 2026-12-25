"""Compiler-free canonical SPIR-V conversion and legacy output comparison."""
from pathlib import Path
import struct

LEGACY_HEADER={"black_horizon_lit.spv":"black_horizon_lit_frag.h"}
LEGACY_MODULE={header:module for module,header in LEGACY_HEADER.items()}

def module_header_name(module: Path) -> str:
    return LEGACY_HEADER.get(module.name,module.stem+".h")

def canonical_module(header: Path) -> Path | None:
    if header.parent.name!="generated" or header.suffix!=".h":
        return None
    module=header.parent.parent/LEGACY_MODULE.get(header.name,header.stem+".spv")
    return module if module.is_file() else None

def header_bytes(binary: bytes) -> bytes:
    if len(binary)<20 or len(binary)%4 or binary[:4]!=bytes.fromhex("03022307"):
        raise ValueError("Invalid SPIR-V module")
    words=struct.unpack("<"+str(len(binary)//4)+"I",binary)
    lines=[",".join(f"0x{word:08x}" for word in words[i:i+4])+"," for i in range(0,len(words),4)]
    return ("{\n"+"\n".join(lines)+"\n}\n").encode("ascii")

def output_matches(path: Path, candidate: bytes | str) -> bool:
    """Compare independently generated candidate with the authoritative output.

    A derived SPIR-V header is computed in memory from the tracked binary;
    source-only generated headers and all other artifacts retain the existing
    physical file comparison. No source path is written by a --check.
    """
    module=canonical_module(path)
    if module is not None:
        expected=candidate.encode("ascii") if isinstance(candidate,str) else candidate
        return header_bytes(module.read_bytes())==expected
    try:
        if isinstance(candidate,str):
            return path.read_text(encoding="ascii")==candidate
        return path.read_bytes()==candidate
    except FileNotFoundError:
        return False
