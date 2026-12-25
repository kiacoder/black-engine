"""Confined OpenUSD layer/image snapshots; no SDK opens an original dependency path."""
from contextlib import contextmanager
import hashlib
import io
import math
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import tempfile
import zipfile
import zlib

MAX_LAYERS = 32
MAX_IMAGES = 32
MAX_BYTES = 64 * 1024 * 1024
MAX_IMAGE_BYTES = 8 * 1024 * 1024
MAX_IMAGE_DIMENSION = 4096
MAX_IMAGE_PIXELS = 16 * 1024 * 1024
MAX_TOTAL_IMAGE_PIXELS = 32 * 1024 * 1024
MAX_ARCS = 128
MAX_DEPTH = 8
LAYER_SUFFIXES = {".usd", ".usda", ".usdc"}
IMAGE_SUFFIXES = {".png", ".jpg", ".jpeg"}
DEPENDENCY_SUFFIXES = LAYER_SUFFIXES | IMAGE_SUFFIXES
SEGMENT = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_. -]{0,127}\Z")
RESERVED = {"CON", "PRN", "AUX", "NUL", *("COM"+str(i) for i in range(1,10)), *("LPT"+str(i) for i in range(1,10))}

def portable_relative(value, require, suffixes=LAYER_SUFFIXES):
    # No resolver search paths, URLs, channels, package identifiers, traversal,
    # Windows alternate streams/drive-relative names or platform aliases.
    require(isinstance(value, str) and len(value)<=512, "invalid local dependency path")
    if value.startswith("./"):
        value=value[2:]
    pieces=value.split("/")
    require(1<=len(pieces)<=16 and all(SEGMENT.fullmatch(p) and p[-1] not in " ."
            and p.split(".")[0].upper() not in RESERVED for p in pieces),
            f"unsafe local dependency path: {value!r}")
    path=PurePosixPath(value)
    require(path.suffix.lower() in suffixes,"unsupported dependency suffix")
    return path

def checked_path(base, relative, require, is_link):
    cursor=base
    for component in relative.parts:
        cursor=cursor/component
        require(cursor.exists() and not is_link(cursor),"missing or linked local dependency")
    require(cursor.is_file() and cursor.resolve().is_relative_to(base.resolve()),"dependency outside source tree")
    return cursor

def digest(data):
    return hashlib.sha256(data).hexdigest()

def bounded_read(path,require,limit=MAX_BYTES):
    with path.open("rb") as stream:
        data=stream.read(limit+1)
    require(0<len(data)<=limit,"dependency byte budget exceeded")
    return data

def aligned_member(archive,info,require):
    # USDZ actual member data starts at a 64-byte boundary. Inspect the same
    # immutable package byte stream whose SHA256 is recorded, not original disk.
    with archive.open(info):
        # ZipFile verifies name, local signature and entry offsets itself.
        pass
    archive.fp.seek(info.header_offset)
    header=archive.fp.read(30)
    require(len(header)==30 and header[:4]==b"PK\x03\x04","invalid USDZ local member header")
    name,extra=struct.unpack_from("<HH",header,26)
    require((info.header_offset+30+name+extra)%64==0,"USDZ member alignment invalid")

def image_dimension(width,height,require,max_pixels=MAX_IMAGE_PIXELS):
    require(0<width<=MAX_IMAGE_DIMENSION and 0<height<=MAX_IMAGE_DIMENSION and
            width*height<=max_pixels,"texture dimensions/pixel budget exceeded")
    return width,height

def png_dimensions(data,require,*,max_pixels=MAX_IMAGE_PIXELS,material=False):
    require(data.startswith(b"\x89PNG\r\n\x1a\n"),"texture PNG signature mismatch")
    cursor=8
    dimensions=None
    color=None
    palette=0
    transparency=False
    idat=False
    ended_idat=False
    chunks=0
    compressed=[]
    ancillary=set()
    while cursor<len(data):
        chunks+=1
        require(chunks<=8192 and cursor+12<=len(data),"malformed/excessive PNG chunks")
        length,kind=struct.unpack_from(">I4s",data,cursor)
        first=cursor+8
        end=first+length
        require(end+4<=len(data) and re.fullmatch(rb"[A-Za-z]{4}",kind) and not kind[2]&0x20,
                "malformed PNG chunk")
        payload=memoryview(data)[first:end]
        crc=struct.unpack_from(">I",data,end)[0]
        require(zlib.crc32(payload,zlib.crc32(kind))==crc,"texture PNG CRC mismatch")
        if dimensions is None:
            require(kind==b"IHDR" and length==13,"PNG IHDR must be first")
            w,h,depth,color,compression,filtering,interlace=struct.unpack(">IIBBBBB",payload)
            dimensions=image_dimension(w,h,require,max_pixels)
            require(depth==8 and color in (0,2,3,4,6) and compression==filtering==interlace==0,
                    "only noninterlaced 8-bit PNG textures supported")
            if material:
                require(color in (0,2,6),"unsupported image precision/mode/dimensions")
        elif kind==b"IHDR":
            require(False,"duplicate PNG IHDR")
        elif kind==b"PLTE":
            require(not palette and not idat and 0<length<=768 and length%3==0 and color not in (0,4),
                    "invalid PNG palette")
            palette=length//3
        elif kind==b"tRNS":
            require(not material,"PNG tRNS color-key transparency unsupported; use explicit RGBA")
            require(not transparency and not idat and
                    ((color==0 and length==2) or (color==2 and length==6) or
                     (color==3 and 0<length<=palette)),"invalid PNG transparency")
            transparency=True
        elif kind==b"IDAT":
            require(not ended_idat and (color!=3 or palette),"invalid PNG image data order")
            idat=True
            compressed.append(payload)
        elif kind==b"IEND":
            require(idat and length==0 and end+4==len(data),"invalid PNG ending/trailing data")
            width,height=dimensions
            row=1+width*{0:1,2:3,3:1,4:2,6:4}[color]
            expected=row*height
            require(expected<=64*1024*1024,"PNG decoded byte budget exceeded")
            try:
                inflater=zlib.decompressobj()
                raw=inflater.decompress(b"".join(compressed),expected+1)
            except zlib.error as e:
                require(False,f"invalid PNG compressed stream: {e}")
            require(len(raw)==expected and inflater.eof and not inflater.unused_data and
                    not inflater.unconsumed_tail,"invalid PNG decoded byte count or trailing compressed stream")
            require(all(raw[i]<=4 for i in range(0,len(raw),row)),"invalid PNG scanline filter")
            return dimensions
        else:
            # Pillow processes some ancillary chunks on Image.open(), before
            # application-level metadata inspection. Only fixed-size metadata
            # with no compressed/text/XML/EXIF payload is admitted here.
            ancillary_sizes={b"sRGB":1,b"gAMA":4,b"cHRM":32,b"pHYs":9,b"tIME":7,
                             b"sBIT":{0:1,2:3,3:3,4:2,6:4}[color],
                             b"bKGD":{0:2,2:6,3:1,4:2,6:6}[color]}
            require(kind in ancillary_sizes,
                    f"unsupported PNG metadata/critical chunk: {kind.decode('ascii')}")
            require(kind not in ancillary and length==ancillary_sizes[kind] and
                    (not idat or kind==b"tIME"),"invalid PNG metadata placement/size")
            ancillary.add(kind)
            if kind==b"sRGB":
                require(payload[0]<=3,"invalid PNG sRGB intent")
            elif kind==b"gAMA":
                require(struct.unpack(">I",payload)[0]>0,"invalid PNG gamma")
            elif kind==b"pHYs":
                require(payload[8]<=1,"invalid PNG pixel unit")
            elif kind==b"sBIT":
                require(all(0<x<=8 for x in payload),"invalid PNG significant bits")

        if idat and kind!=b"IDAT":
            ended_idat=True
        cursor=end+4
    require(False,"PNG missing IEND")

def jpeg_dimensions(data,require,*,max_pixels=MAX_IMAGE_PIXELS):
    require(data.startswith(b"\xff\xd8"),"texture JPEG signature mismatch")
    # Walk marker segments and entropy-coded scans (escaped FF00 and restart
    # markers), without full pixel decompression, including progressive scans.
    cursor=2
    dimensions=None
    scanned=False
    markers=0
    entropy=False
    while cursor<len(data):
        if entropy:
            marker_start=data.find(b"\xff",cursor)
            require(marker_start!=-1,"JPEG entropy missing terminal marker")
            cursor=marker_start
        require(cursor<len(data) and data[cursor]==255,"invalid JPEG marker boundary")
        cursor+=1
        while cursor<len(data) and data[cursor]==255:
            cursor+=1
        require(cursor<len(data),"truncated JPEG marker")
        marker=data[cursor];cursor+=1
        if entropy and (marker==0 or 0xd0<=marker<=0xd7):
            continue
        entropy=False
        markers+=1
        require(markers<=8192,"excessive JPEG markers")
        if marker==0xd9:
            require(dimensions is not None and scanned and cursor==len(data),"invalid JPEG ending/trailing data")
            return dimensions
        require(marker not in (0,1,0xd8) and not 0xd0<=marker<=0xd7 and cursor+2<=len(data),
                "unsupported/invalid JPEG marker")
        length=struct.unpack_from(">H",data,cursor)[0]
        require(length>=2 and cursor+length<=len(data),"truncated JPEG segment")
        first=cursor+2
        if 0xe0<=marker<=0xef or marker==0xfe:
            # No XML, ICC, EXIF, Photoshop/IPTC, thumbnails or comments.
            # JFIF/Adobe fixed wrappers are sufficient for supported RGB/gray.
            if marker==0xe0:
                require(length==16 and data[first:first+5]==b"JFIF\0" and
                        data[first+12:first+14]==b"\0\0","unsupported JPEG APP0 metadata/thumbnail")
            elif marker==0xee:
                require(length==14 and data[first:first+5]==b"Adobe","unsupported JPEG APP14 metadata")
            else:
                require(False,"unsupported JPEG APP/COM metadata")

        if marker in (0xc0,0xc2):
            require(dimensions is None and length>=8,"duplicate/truncated JPEG frame")
            precision,h,w,components=struct.unpack_from(">BHHB",data,first)
            require(precision==8 and components in (1,3) and length==8+3*components,
                    "unsupported JPEG frame encoding/components")
            dimensions=image_dimension(w,h,require,max_pixels)
        elif 0xc0<=marker<=0xcf and marker!=0xc4:
            require(False,"unsupported JPEG frame encoding")
        elif marker==0xda:
            require(dimensions is not None and length>=6,"invalid JPEG scan")
            scanned=True
            entropy=True
        cursor+=length
    require(False,"JPEG missing EOI")

def validate_image(data,suffix,require,*,max_pixels=MAX_IMAGE_PIXELS,material=False):
    require(suffix in {".png",".jpg",".jpeg"},"unsupported image payload")
    require(0<len(data)<=MAX_IMAGE_BYTES,"texture compressed byte budget exceeded")
    require(0<=max_pixels<=MAX_IMAGE_PIXELS,"invalid texture pixel budget")
    if suffix==".png":
        return png_dimensions(data,require,max_pixels=max_pixels,material=material)
    return jpeg_dimensions(data,require,max_pixels=max_pixels)

def validate_offset(offset, require):
    require(math.isfinite(offset.offset) and abs(offset.offset)<=1e9 and
            math.isfinite(offset.scale) and 0<offset.scale<=1e6,
            "unsupported layer offset")

@contextmanager
def stage_snapshot(source, Sdf, require, is_link, recognized_header, inspect_layer):
    """Copy the statically discovered graph, then yield only the staged root.

    All authored variant/reference/texture edges are checked before composing,
    including inactive branches. Image bytes are snapshot assets, not layers;
    no SDK parser is invoked for images. Caller owns allowed asset semantics.
    """
    base=source.absolute().parent
    original_source=bounded_read(source,require)
    source_hash=digest(original_source)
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
        layer_count=0
        image_count=0
        total_pixels=0
        members={}
        archive=None

        def register_case(key):
            folded=key.casefold()
            previous=seen_case.get(folded)
            require(previous is None or previous==key,"ambiguous dependency path casing")
            for other in seen_case:
                require(other==folded or not (other.startswith(folded+"/") or folded.startswith(other+"/")),
                        "dependency collides with directory path")
            # Refuse differently cased ancestor directory spellings as well.
            pieces=key.split("/")
            for old in seen_case.values():
                for a,b in zip(pieces,old.split("/")):
                    if a.casefold()!=b.casefold():
                        break
                    require(a==b,"ambiguous dependency directory casing")
            seen_case[folded]=key

        try:
            if packaged:
                archive=zipfile.ZipFile(io.BytesIO(original_source),"r")
                entries=archive.infolist()
                require(1<=len(entries)<=MAX_LAYERS+MAX_IMAGES,"USDZ member count exceeds budget")
                for info in entries:
                    rel=portable_relative(info.filename, require, DEPENDENCY_SUFFIXES)
                    key=rel.as_posix()
                    require(info.orig_filename==info.filename==key and key not in members and not info.is_dir(),
                            "duplicate/unsafe USDZ member")
                    register_case(key)
                    mode=info.external_attr>>16
                    require(not stat.S_ISLNK(mode) and stat.S_IFMT(mode) in {0,stat.S_IFREG},"non-regular USDZ member")
                    limit=MAX_IMAGE_BYTES if rel.suffix.lower() in IMAGE_SUFFIXES else MAX_BYTES
                    require(not info.flag_bits&1 and info.compress_type==zipfile.ZIP_STORED
                            and 0<info.file_size<=limit and info.compress_size==info.file_size,
                            "unsupported encrypted/compressed/oversized package dependency")
                    aligned_member(archive,info,require)
                    members[key]=info
                require(sum(i.file_size for i in entries)<=MAX_BYTES,"USDZ expanded byte budget exceeded")
                root=portable_relative(entries[0].filename,require)
                require(len(root.parts)==1,"USDZ root layer must be at package root")
            else:
                root=portable_relative(source.name,require)

            def copy_dependency(rel,depth):
                nonlocal total_bytes,total_specs,total_arcs,layer_count,image_count,total_pixels
                require(depth<=MAX_DEPTH,"USD composition depth exceeded")
                key=rel.as_posix()
                require(len(key)<=512 and len(rel.parts)<=16,"expanded dependency path exceeds budget")
                require(key not in visiting,"cyclic USD composition graph")
                if key in verified:
                    return expansion[key]
                register_case(key)
                suffix=rel.suffix.lower()
                is_image=suffix in IMAGE_SUFFIXES
                limit=MAX_IMAGE_BYTES if is_image else MAX_BYTES
                if is_image:
                    image_count+=1
                    require(image_count<=MAX_IMAGES,"texture dependency count exceeded")
                else:
                    layer_count+=1
                    require(layer_count<=MAX_LAYERS,"layer count budget exceeded")
                visiting.add(key)
                if packaged:
                    require(key in members,"USDZ dependency not present in package")
                    try:
                        data=archive.read(members[key]) # verifies CRC
                    except (zipfile.BadZipFile,RuntimeError) as e:
                        require(False,f"invalid USDZ member: {e}")
                elif key==root.as_posix():
                    data=original_source
                else:
                    original=checked_path(base,rel,require,is_link)
                    require(0<original.stat().st_size<=limit,"dependency size exceeds budget")
                    data=bounded_read(original,require,limit)
                total_bytes+=len(data)
                require(total_bytes<=MAX_BYTES,"composition expanded byte budget exceeded")
                if is_image:
                    width,height=validate_image(data,suffix,require)
                    total_pixels+=width*height
                    require(total_pixels<=MAX_TOTAL_IMAGE_PIXELS,"aggregate texture pixel budget exceeded")
                else:
                    require(data and recognized_header(data[:16],suffix),"dependency has incorrect USD signature")
                receipts[key]={"file":key,"bytes":len(data),"sha256":digest(data)}
                target=snapshot/Path(*rel.parts)
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(data)
                expanded=0
                if not is_image:
                    layer=Sdf.Layer.FindOrOpen(str(target))
                    require(layer is not None,"USD dependency did not parse")
                    dependencies,spec_count=inspect_layer(layer,Sdf)
                    total_specs+=spec_count
                    total_arcs+=len(dependencies)
                    require(total_specs<=32768 and total_arcs<=MAX_ARCS,"USD authored graph budget exceeded")
                    expanded=spec_count
                    for dep in dependencies:
                        child=portable_relative(dep,require,DEPENDENCY_SUFFIXES)
                        expanded+=copy_dependency(rel.parent/child,depth+1)
                        require(expanded<=32768,"USD composition expansion budget exceeded")
                visiting.remove(key)
                verified.add(key)
                expansion[key]=expanded
                return expanded
            copy_dependency(root,0)
            require(not packaged or set(members)==verified,"USDZ has unreferenced package members")
            def verify_receipts():
                require(digest(bounded_read(source,require))==source_hash,"source changed during conversion")
                if not packaged:
                    for rel,receipt in receipts.items():
                        relative=PurePosixPath(rel)
                        original=checked_path(base,relative,require,is_link)
                        limit=MAX_IMAGE_BYTES if relative.suffix.lower() in IMAGE_SUFFIXES else MAX_BYTES
                        require(original.stat().st_size==receipt["bytes"] and
                                digest(bounded_read(original,require,limit))==receipt["sha256"],
                                "dependency changed during conversion")
            yield snapshot/Path(*root.parts), list(receipts.values()), verify_receipts
        finally:
            if archive is not None:
                archive.close()
