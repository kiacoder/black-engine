"""Read-only, bounded Windows x64 PE import/delay-import audit.

This checks the supplied artifact, not a clean Windows install. It never loads
a DLL, searches PATH, installs prerequisites, or infers driver support.
"""
import argparse
import json
import os
from pathlib import Path
import struct
import sys

MAX_FILE = 512 * 1024 * 1024
MAX_DESCRIPTORS = 4096
SYSTEM = frozenset("""
advapi32 bcrypt cabinet comctl32 comdlg32 crypt32 d3d12 d3d11 d3d9 d3dcompiler_47
dbghelp dxgi dxguid gdi32 imm32 kernel32 kernelbase ntdll ole32 oleaut32
opengl32 powrprof psapi rpcrt4 secur32 setupapi shell32 shlwapi user32
userenv uxtheme version winhttp winmm ws2_32 normaliz ucrtbase wintrust dwmapi
""".split())


def imports(path):
    if path.stat().st_size > MAX_FILE:
        raise ValueError("PE exceeds audit file bound")
    data = path.read_bytes()
    def unpack(fmt, off):
        if off < 0 or off + struct.calcsize(fmt) > len(data):
            raise ValueError("truncated PE")
        return struct.unpack_from(fmt, data, off)
    if data[:2] != b'MZ':
        raise ValueError("missing DOS signature")
    pe, = unpack('<I', 0x3c)
    if data[pe:pe+4] != b'PE\x00\x00':
        raise ValueError("missing PE signature")
    machine, count, _, _, _, opt_size, _ = unpack('<HHIIIHH', pe+4)
    if machine != 0x8664 or not 1 <= count <= 96:
        raise ValueError("expected bounded x64 PE")
    opt = pe+24
    magic, = unpack('<H', opt)
    if magic != 0x20b or opt_size < 112 or opt+opt_size > len(data):
        raise ValueError("expected PE32+ optional header")
    image_base, = unpack('<Q', opt+24)
    headers, = unpack('<I', opt+60)
    ndirs, = unpack('<I', opt+108)
    if ndirs > (opt_size-112)//8:
        raise ValueError("invalid data directory count")
    sections = []
    for i in range(count):
        off = opt+opt_size+i*40
        virtual_size, va, raw_size, raw = unpack('<IIII', off+8)
        if raw_size and raw+raw_size > len(data):
            raise ValueError("truncated section")
        sections.append((va, raw_size, raw, virtual_size))
    def rva(addr, n=1):
        if addr < headers and addr+n <= min(headers, len(data)):
            return addr
        for va, size, raw, _ in sections:
            if va <= addr and addr+n <= va+size:
                return raw+addr-va
        raise ValueError(f"unmapped RVA {addr:#x}")
    def name(addr):
        off = rva(addr)
        end = data.find(b'\x00', off, off+256)
        if end < 0:
            raise ValueError("unterminated DLL name")
        result = data[off:end].decode('ascii').lower()
        if not result.endswith('.dll') or not result or any(c in result for c in '/\\:'):
            raise ValueError("invalid DLL name")
        return result
    def directory(index, words, offset):
        if index >= ndirs:
            return []
        start, size = unpack('<II', opt+112+index*8)
        if not start and not size:
            return []
        width = words*4
        if not start or size < width or size//width > MAX_DESCRIPTORS:
            raise ValueError("invalid descriptor directory")
        names = []
        for i in range(size//width):
            fields = unpack('<'+'I'*words, rva(start+i*width, width))
            if not any(fields):
                return sorted(set(names))
            addr = fields[offset]
            if index == 13:
                # delay import attributes bit 0 selects RVA, otherwise VA.
                if fields[0] & ~1:
                    raise ValueError("unknown delay import attributes")
                if not fields[0]:
                    addr -= image_base
            names.append(name(addr))
        raise ValueError("missing null import descriptor")
    return directory(1,5,3), directory(13,8,1)


def audit(path, system32=None, vulkan=False):
    path = path.resolve(strict=True)
    packaged = {p.name.lower(): p for p in path.parent.iterdir() if p.is_file()}
    visited, rows = set(), []
    pending = [path]
    while pending:
        file = pending.pop()
        if file in visited:
            continue
        visited.add(file)
        if len(visited)>128:
            raise ValueError("packaged module count exceeds bound")
        regular, delay = imports(file)
        for kind, names in [('import',regular),('delay-import',delay)]:
            for dll in names:
                if dll in packaged:
                    status='packaged'
                    pending.append(packaged[dll])
                elif dll.startswith(('api-ms-win-', 'ext-ms-win-')):
                    status='windows-api-contract'
                elif dll[:-4] in SYSTEM:
                    status='windows-system'
                elif dll.startswith(('msvcp','msvcr','vcruntime','concrt','vcomp')):
                    status='vc-runtime-external'
                elif dll=='vulkan-1.dll':
                    status='vulkan-loader-external'
                else:
                    status='unclassified-external'
                rows.append(dict(module=file.name,dll=dll,kind=kind,status=status,
                    observed_system32=(system32/dll).is_file() if system32 else None))
    if vulkan:
        rows.append(dict(module=path.name,dll='vulkan-1.dll',kind='runtime-dynamic',
            status='vulkan-loader-external',observed_system32=(system32/'vulkan-1.dll').is_file() if system32 else None))
    external=sorted({r['dll'] for r in rows if r['status'].endswith('-external')})
    return dict(artifact=path.name, modules=len(visited), dependencies=rows,
        external=external, clean_machine_verified=False,
        note='Actual Windows runtime/driver presence and clean-machine execution require independent testing.')


def is_crt_import(dll):
    # A dynamically linked C-only binary can lack MSVCP/VCRUNTIME yet
    # still import the Universal CRT through API-set contracts.
    return dll.startswith(('msvcp','msvcr','vcruntime','concrt','vcomp','api-ms-win-crt-')) or dll=='ucrtbase.dll'


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('artifact',type=Path)
    parser.add_argument('--vulkan',action='store_true',help='Include the known explicitly loaded Vulkan loader')
    parser.add_argument('--require-static-crt',action='store_true')
    args=parser.parse_args()
    system32=Path(os.environ['SystemRoot'])/'System32' if sys.platform=='win32' else None
    result=audit(args.artifact,system32,args.vulkan)
    print(json.dumps(result,indent=2))
    bad=any(r['status']=='unclassified-external' or
        (args.require_static_crt and is_crt_import(r['dll']))
        for r in result['dependencies'])
    return int(bad)


if __name__=='__main__':
    raise SystemExit(main())
