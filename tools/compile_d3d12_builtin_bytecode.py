"""BEP-01: offline DXBC for exact built-in HLSL source/entry/profile tuples.

Windows only, uses the same D3DCompiler_47 API and strictness flags as RHI.
Generated source snapshots are intentional: runtime memcmp rejects stale
bytecode after any source edit. No external shader compiler dependency.
--check validates archive integrity and current source snapshots without D3DCompile.
--check-archive validates the published table even if current source has evolved.
--write compiles and atomically publishes the full table only on success.
--reuse-existing reuses bytecode only for exact verified prior source identities.
"""
from __future__ import annotations
import argparse
import ctypes as C
import hashlib
import io
import zipfile
import pathlib
import re
import time
from concurrent.futures import ThreadPoolExecutor

ROOT=pathlib.Path(__file__).resolve().parents[1]
SHADERS=ROOT/"engine"/"shaders"
HEADER_NAME="black_d3d12_builtin_bytecode.h"
OUT=SHADERS/"generated"/"black_d3d12_builtin_bytecode.zip"
MAX_HEADER_BYTES=128*1024*1024

def archive_bytes(raw: bytes) -> bytes:
    """Create the two-member reproducible distribution without source copies."""
    if not raw or len(raw)>MAX_HEADER_BYTES:
        raise ValueError("Offline DXBC header size invalid")
    digest=(hashlib.sha256(raw).hexdigest()+"\n").encode("ascii")
    stream=io.BytesIO()
    with zipfile.ZipFile(stream,"w") as archive:
        for name,data in ((HEADER_NAME,raw),(HEADER_NAME+".sha256",digest)):
            info=zipfile.ZipInfo(name,date_time=(1980,1,1,0,0,0))
            info.create_system=3
            info.external_attr=0o100644<<16
            # LZMA compresses the repeated hex/source header more effectively.
            # The two members and SHA-256 contract are unchanged; native CMake
            # extraction is verified without introducing a Python dependency.
            archive.writestr(info,data,compress_type=zipfile.ZIP_LZMA)
    return stream.getvalue()

def read_header(path: pathlib.Path = OUT) -> str:
    """Read only the exact expected archive members and verify the digest."""
    with zipfile.ZipFile(path) as archive:
        members=archive.infolist()
        if [m.filename for m in members]!=[HEADER_NAME,HEADER_NAME+".sha256"]:
            raise ValueError("Invalid offline DXBC archive inventory")
        if not 0<members[0].file_size<=MAX_HEADER_BYTES or members[1].file_size!=65:
            raise ValueError("Invalid offline DXBC archive sizes")
        raw=archive.read(members[0])
        digest=archive.read(members[1])
    if digest!=(hashlib.sha256(raw).hexdigest()+"\n").encode("ascii"):
        raise ValueError("Offline DXBC header SHA-256 mismatch")
    return raw.decode("utf-8")

def write_header(text: str, path: pathlib.Path = OUT) -> None:
    raw=text.encode("utf-8")
    compressed=archive_bytes(raw)
    tmp=path.with_suffix(".tmp")
    try:
        tmp.write_bytes(compressed)
        if read_header(tmp)!=text:
            raise ValueError("Offline DXBC archive round trip failed")
        tmp.replace(path)
    finally:
        if tmp.exists():
            tmp.unlink()

FLAGS=1<<11  # D3DCOMPILE_ENABLE_STRICTNESS
PATTERN=re.compile(r'inline constexpr char (k\w+Hlsl)\[\]\s*=\s*R"(\w*)\((.*?)\)\2"',re.S)
def sources():
    result=[]
    for path in sorted(SHADERS.glob("*_sources.h")):
        for name,_,src in PATTERN.findall(path.read_text(encoding="utf-8")):
            if "Vulkan" in name:
                continue
            if re.search(r"\bVSMain\s*\(",src):
                entry,target="VSMain","vs_5_0"
            elif re.search(r"\bPSMain\s*\(",src):
                entry,target="PSMain","ps_5_0"
            elif re.search(r"\bvoid\s+main\s*\(",src):
                entry,target="main","cs_5_0"
            else:
                raise ValueError(f"Unknown entry point for {path.name}:{name}")
            result.append((name,src,entry,target))
    if not result or len({r[0] for r in result})!=len(result):
        raise ValueError("Empty or duplicate shader inventory")
    return result

def manifest(items):
    h=hashlib.sha256()
    for name,src,entry,target in items:
        for value in (name,src,entry,target,str(FLAGS)):
            raw=value.encode("utf-8");h.update(len(raw).to_bytes(8,"little"));h.update(raw)
    return h.hexdigest()

def compile_shader(src,entry,target):
    dll=C.WinDLL("d3dcompiler_47.dll")
    fn=dll.D3DCompile
    fn.argtypes=[C.c_void_p,C.c_size_t,C.c_char_p,C.c_void_p,C.c_void_p,
                 C.c_char_p,C.c_char_p,C.c_uint,C.c_uint,C.POINTER(C.c_void_p),C.POINTER(C.c_void_p)]
    fn.restype=C.c_long
    blob=C.c_void_p();err=C.c_void_p()
    data=src.encode("utf-8")
    def method(obj,index,restype,*args):
        table=C.cast(obj,C.POINTER(C.POINTER(C.c_void_p)))[0]
        return C.WINFUNCTYPE(restype,C.c_void_p,*args)(table[index])
    def bytes_of(obj):
        if not obj:return b""
        ptr=method(obj,3,C.c_void_p)(obj)
        size=method(obj,4,C.c_size_t)(obj)
        return C.string_at(ptr,size)
    try:
        hr=fn(data,len(data),b"BlackEngine",None,None,entry.encode(),target.encode(),FLAGS,0,C.byref(blob),C.byref(err))
        if hr<0 or not blob:
            raise RuntimeError(f"D3DCompile {target} HRESULT {hr & 0xffffffff:08x}: {bytes_of(err).decode(errors='replace')}")
        dxbc=bytes_of(blob)
        if dxbc[:4]!=b"DXBC" or len(dxbc)<32 or int.from_bytes(dxbc[24:28],"little")!=len(dxbc):
            raise RuntimeError("Invalid DXBC container")
        return dxbc
    finally:
        for obj in (blob,err):
            if obj:method(obj,2,C.c_ulong)(obj)

def previous_bytecode():
    """Trust only a complete prior generated table with a valid manifest."""
    if not OUT.exists():
        return {}
    text=read_header(OUT)
    source=re.findall(r'inline constexpr char (k\w+Hlsl)Source\[\]=R"BEPDXBC\((.*?)\)BEPDXBC";',text,re.S)
    entries=re.findall(r'\{(k\w+Hlsl)Source,sizeof\(\1Source\)-1,"([^"]+)","([^"]+)",\1Bytes,sizeof\(\1Bytes\)\}',text)
    lookup=dict(source)
    if len(source)!=len(lookup) or len(entries)!=len(source):
        raise ValueError("Malformed prior DXBC table; use --write without reuse")
    items=[(name,lookup[name],entry,target) for name,entry,target in entries]
    if len({i[0] for i in items})!=len(items) or "// Source manifest SHA256: "+manifest(items) not in text:
        raise ValueError("Prior DXBC manifest invalid; use --write without reuse")
    result={}
    for name,src,entry,target in items:
        pattern=r'inline constexpr std::uint8_t '+re.escape(name)+r'Bytes\[\]=\{(.*?)\};'
        m=re.search(pattern,text,re.S)
        if not m:raise ValueError("Missing prior DXBC bytes: "+name)
        data=bytes(int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2})',m.group(1)))
        if data[:4]!=b"DXBC" or len(data)<32 or int.from_bytes(data[24:28],"little")!=len(data):
            raise ValueError("Invalid prior DXBC container: "+name)
        result[(name,src,entry,target)]=data
    return result

def render(items,reuse=False,jobs=1):
    prior=previous_bytecode() if reuse else {}
    def get(item):
        name,src,entry,target=item
        start=time.perf_counter()
        dxbc=prior.get(item)
        if dxbc is not None:
            print(f"{name} {target} {len(dxbc)} bytes reused",flush=True)
        else:
            dxbc=compile_shader(src,entry,target)
            print(f"{name} {target} {len(dxbc)} bytes {1000*(time.perf_counter()-start):.1f} ms",flush=True)
        return dxbc
    # Keep publication deterministic regardless of compile completion order.
    with ThreadPoolExecutor(max_workers=jobs) as pool:
        compiled=list(pool.map(get,items))

    lines=["#pragma once","// Generated by tools/compile_d3d12_builtin_bytecode.py; do not edit.",
           "// Source manifest SHA256: "+manifest(items),
           "#include <cstddef>","#include <cstdint>",
           "namespace black::rhi::builtin_dxbc {",
           "struct Entry { const char* source; std::size_t sourceSize; const char* entry; const char* target;",
           "    const std::uint8_t* bytes; std::size_t byteCount; };",
           "inline constexpr unsigned kCompileFlags=2048;"]
    names=[]
    for (name,src,entry,target),dxbc in zip(items,compiled):
        if ')BEPDXBC"' in src:raise ValueError("Raw string delimiter collision")
        lines.append('inline constexpr char '+name+'Source[]=R"BEPDXBC('+src+')BEPDXBC";')
        lines.append("inline constexpr std::uint8_t "+name+"Bytes[]={")
        lines.extend("    "+",".join(f"0x{x:02x}" for x in dxbc[i:i+24])+"," for i in range(0,len(dxbc),24))
        lines.append("};")
        names.append(f'    {{{name}Source,sizeof({name}Source)-1,"{entry}","{target}",{name}Bytes,sizeof({name}Bytes)}},')
    lines+=["inline constexpr Entry kEntries[]={",*names,"};","}",""]
    return "\n".join(lines)

def main():
    ap=argparse.ArgumentParser()
    g=ap.add_mutually_exclusive_group(required=True);g.add_argument("--write",action="store_true");g.add_argument("--check",action="store_true");g.add_argument("--check-archive",action="store_true")
    ap.add_argument("--reuse-existing",action="store_true")
    ap.add_argument("--jobs",type=int,default=1)
    args=ap.parse_args();items=sources()
    if args.jobs<1 or args.jobs>4:ap.error("--jobs must be between 1 and 4")
    if not args.write and (args.reuse_existing or args.jobs!=1):ap.error("compile options require --write")
    if args.check_archive:
        if not OUT.exists():raise SystemExit("Missing offline DXBC archive")
        prior=previous_bytecode()
        if not prior:raise SystemExit("Offline DXBC table empty")
        print(f"Offline DXBC archive integrity verified: {len(prior)} shader containers")
        return 0
    if args.check:
        if not OUT.exists():raise SystemExit("Missing offline DXBC table")
        text=read_header(OUT)
        if "// Source manifest SHA256: "+manifest(items) not in text:raise SystemExit("Offline DXBC source manifest stale; run --write")
        for name,src,entry,target in items:
            if 'inline constexpr char '+name+'Source[]=R"BEPDXBC('+src+')BEPDXBC";' not in text:
                raise SystemExit("Stale shader source snapshot: "+name)
            if f'{{{name}Source,sizeof({name}Source)-1,"{entry}","{target}",{name}Bytes,sizeof({name}Bytes)}}' not in text:
                raise SystemExit("Missing shader identity: "+name)
        # Also validate every DXBC container and exactly accounted source tuple.
        prior=previous_bytecode()
        if set(prior)!=set(items):
            raise SystemExit("Offline DXBC bytecode table inventory mismatch")
        print(f"Offline DXBC source identities and archive synchronized: {len(items)} shaders")
    else:
        text=render(items,args.reuse_existing,args.jobs)
        write_header(text,OUT)
        print(f"Published {len(items)} built-in shaders: {OUT.name}")
    return 0
if __name__=="__main__":raise SystemExit(main())
