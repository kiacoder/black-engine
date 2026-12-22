"""Confined OpenUSD layer snapshotting. No SDK opens an original dependency path."""
from contextlib import contextmanager
import hashlib
import math
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import struct
import tempfile
import zipfile

MAX_LAYERS = 32
MAX_BYTES = 64 * 1024 * 1024
MAX_ARCS = 128
MAX_DEPTH = 8
LAYER_SUFFIXES = {".usd", ".usda", ".usdc"}
SEGMENT = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_. -]{0,127}\Z")
RESERVED = {"CON", "PRN", "AUX", "NUL", *("COM"+str(i) for i in range(1,10)), *("LPT"+str(i) for i in range(1,10))}

def portable_relative(value, require):
    # No resolver search paths, URLs, channels, package identifiers, traversal,
    # Windows alternate streams/drive-relative names or platform aliases.
    require(isinstance(value, str) and len(value)<=512, "invalid local layer path")
    if value.startswith("./"):
        value=value[2:]
    pieces=value.split("/")
    require(1<=len(pieces)<=16 and all(SEGMENT.fullmatch(p) and p[-1] not in " ."
            and p.split(".")[0].upper() not in RESERVED for p in pieces),
            f"unsafe local layer path: {value!r}")
    path=PurePosixPath(value)
    require(path.suffix.lower() in LAYER_SUFFIXES,"dependency must be a USD layer")
    return path

def checked_path(base, relative, require, is_link):
    cursor=base
    for component in relative.parts:
        cursor=cursor/component
        require(cursor.exists() and not is_link(cursor),"missing or linked local layer dependency")
    require(cursor.is_file() and cursor.resolve().is_relative_to(base.resolve()),"dependency outside source tree")
    return cursor

def digest(data):
    return hashlib.sha256(data).hexdigest()

def bounded_read(path,require):
    with path.open("rb") as stream:
        data=stream.read(MAX_BYTES+1)
    require(0<len(data)<=MAX_BYTES,"layer byte budget exceeded")
    return data

def aligned_member(archive,info,require):
    # USDZ stores each local member's actual data at a 64-byte boundary.
    with archive.open(info) as reader:
        # ZipFile verifies name, local signature and entry offsets itself.
        pass
    with Path(archive.filename).open("rb") as f:
        f.seek(info.header_offset)
        header=f.read(30)
        require(len(header)==30 and header[:4]==b"PK\x03\x04","invalid USDZ local member header")
        name,extra=struct.unpack_from("<HH",header,26)
        require((info.header_offset+30+name+extra)%64==0,"USDZ member alignment invalid")

def validate_offset(offset, require):
    require(math.isfinite(offset.offset) and abs(offset.offset)<=1e9 and
            math.isfinite(offset.scale) and 0<offset.scale<=1e6,
            "unsupported layer offset")

@contextmanager
def stage_snapshot(source, Sdf, require, is_link, recognized_header, inspect_layer):
    """Copy the statically discovered graph, then yield only the staged root.

    Never open a composed stage until *all* authored variant/reference edges
    have been inspected. Inactive variant dependencies are deliberately
    validated too. No asset paths other than layer arcs are permitted.
    """
    base=source.absolute().parent
    source_hash=digest(bounded_read(source,require))
    packaged=source.suffix.lower()==".usdz"
    with tempfile.TemporaryDirectory(prefix="black-usd-snapshot-") as tmp:
        snapshot=Path(tmp)
        receipts={}
        visiting=set()
        seen_case={}
        verified=set()
        expansion={}
        total_bytes=0
        total_specs=0
        total_arcs=0
        members={}
        archive=None
        try:
            if packaged:
                archive=zipfile.ZipFile(source,"r")
                entries=archive.infolist()
                require(1<=len(entries)<=MAX_LAYERS,"USDZ layer count exceeds budget")
                for info in entries:
                    rel=portable_relative(info.filename, require)
                    key=rel.as_posix()
                    require(key.casefold() not in seen_case and not info.is_dir(),"duplicate/unsafe USDZ member")
                    seen_case[key.casefold()]=key
                    mode=info.external_attr>>16
                    require(not stat.S_ISLNK(mode) and stat.S_IFMT(mode) in {0,stat.S_IFREG},"non-regular USDZ member")
                    require(not info.flag_bits&1 and info.compress_type==zipfile.ZIP_STORED
                            and 0<info.file_size<=MAX_BYTES,"unsupported encrypted/compressed/oversized package layer")
                    aligned_member(archive,info,require)
                    members[key]=info
                require(sum(i.file_size for i in entries)<=MAX_BYTES,"USDZ expanded byte budget exceeded")
                root=portable_relative(entries[0].filename,require)
                require(len(root.parts)==1,"USDZ root layer must be at package root")
            else:
                root=portable_relative(source.name,require)

            def copy_layer(rel,depth):
                nonlocal total_bytes,total_specs,total_arcs
                require(depth<=MAX_DEPTH,"USD composition depth exceeded")
                key=rel.as_posix()
                require(key not in visiting,"cyclic USD composition graph")
                if key in verified:
                    return expansion[key]
                require(len(receipts)<MAX_LAYERS,"layer count budget exceeded")
                previous=seen_case.get(key.casefold())
                require(previous is None or previous==key,"ambiguous layer path casing")
                seen_case[key.casefold()]=key
                visiting.add(key)
                if packaged:
                    require(key in members,"USDZ dependency not present in package")
                    data=archive.read(members[key]) # verifies CRC
                else:
                    original=checked_path(base,rel,require,is_link)
                    require(0<original.stat().st_size<=MAX_BYTES,"dependency size exceeds budget")
                    data=bounded_read(original,require)
                require(data and recognized_header(data[:16],rel.suffix.lower()),"dependency has incorrect USD signature")
                total_bytes+=len(data)
                require(total_bytes<=MAX_BYTES,"composition expanded byte budget exceeded")
                receipts[key]={"file":key,"bytes":len(data),"sha256":digest(data)}
                target=snapshot/Path(*rel.parts)
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(data)
                layer=Sdf.Layer.FindOrOpen(str(target))
                require(layer is not None,"USD dependency did not parse")
                dependencies,spec_count=inspect_layer(layer,Sdf)
                total_specs+=spec_count
                total_arcs+=len(dependencies)
                require(total_specs<=32768 and total_arcs<=MAX_ARCS,"USD authored graph budget exceeded")
                expanded=spec_count
                for dep in dependencies:
                    child=portable_relative(dep,require)
                    expanded+=copy_layer(rel.parent/child,depth+1)
                    require(expanded<=32768,"USD composition expansion budget exceeded")
                visiting.remove(key)
                verified.add(key)
                expansion[key]=expanded
                return expanded
            copy_layer(root,0)
            require(not packaged or set(members)==verified,"USDZ has unreferenced package members")
            def verify_receipts():
                require(digest(bounded_read(source,require))==source_hash,"source changed during conversion")
                if not packaged:
                    for rel,receipt in receipts.items():
                        original=checked_path(base,PurePosixPath(rel),require,is_link)
                        require(original.stat().st_size==receipt["bytes"] and
                                digest(bounded_read(original,require))==receipt["sha256"],"dependency changed during conversion")
            yield snapshot/Path(*root.parts), list(receipts.values()), verify_receipts
        finally:
            if archive is not None:
                archive.close()
