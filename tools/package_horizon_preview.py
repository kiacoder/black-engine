"""Local-only Project Horizon v63 package; never uploads or runs a graphics app."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WORLD = "artifacts/project-horizon/"
SCENE = WORLD + "scenes/v63_operations_repaired/scene.txt"
SKY = ("assets/horizon/project-horizon-cumulus.sky", "assets/horizon/project-horizon-cumulus.png")
EXE = "Black-Engine-Project-Horizon.exe"
MARKER = "HORIZON-PACKAGE.json"
MAX_GLB = 64 * 1024 * 1024
MAX_TOTAL = 512 * 1024 * 1024
NOTICES = {
    "LICENSE": "LICENSE",
    "THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
    "third-party-native.cdx.json": "third-party-native.cdx.json",
    "ufbx-LICENSE.txt": "engine/third_party/ufbx/LICENSE",
    "libjpeg-turbo-LICENSE.md": "engine/third_party/libjpeg-turbo/LICENSE.md",
    "README.ijg": "engine/third_party/libjpeg-turbo/README.ijg",
    "ALEMBIC-LICENSE.txt": "engine/alembic_vendor/ALEMBIC-LICENSE.txt",
    "IMATH-LICENSE.md": "engine/alembic_vendor/IMATH-LICENSE.md",
}
READ_ME = """Project Horizon mountain-base v63 local Windows preview
Double-click Black-Engine-Project-Horizon.exe or Play Project Horizon.cmd.
WASD moves; Shift runs; Space jumps; hold right mouse or press T to toggle look;
R resets player position; Escape releases mouse. Close the window to quit.
Requires Windows 10/11 x64, compatible Vulkan driver/loader (default) or
Direct3D 12-capable GPU (launcher d3d12 argument), and installed Microsoft
Visual C++ x64 runtime if the executable uses the dynamic CRT. No separate
world download is required for this complete local package.
Run the launcher with --verify to check asset resolution without a GPU.
This candidate is not automatically a public release or a clean-machine
qualification. No executable Authenticode or package Sigstore signature is
claimed here. Consult the package inventory for the authorized distribution scope.
"""
PROVENANCE = """Project Horizon v63 local-world provenance (not redistribution authorization)

The exact scene is scenes/v63_operations_repaired/scene.txt under the world root.
Geometry is user project material, with documented adapted photographic sources.
Local source metadata record CC0 for Poly Haven fir_sapling, rock_09,
painted_plaster_wall, concrete_floor_painted, blue_metal_plate, plywood and
poly_wool_herringbone; the research findings also cite rock_boulder_dry for an
earlier photographic source. Retain the source metadata in the authoring project.
Provider: https://polyhaven.com/ (CC0: https://creativecommons.org/publicdomain/zero/1.0/).
The exact chain from every adapted GLB back to original authoring/source assets
has not been independently fully qualified. The inventory records final bytes;
it does not assert all world content is 0BSD. Owner distribution authorization,
when supplied, applies only to the 104 exact scene-referenced models and sky.
"""
LAUNCHER = r"""@echo off
setlocal
cd /d "%~dp0"
set "BLACK_ENGINE_DEMO=project_horizon"
set "BLACK_ENGINE_BACKEND=vulkan"
set "BLACK_HORIZON_PLAYABLE_REMASTER="
set "BLACK_HORIZON_CLOUDS_OFF="
set "BLACK_HORIZON_CLOUDS_CAPTURE="
if /i "%~1"=="d3d12" set "BLACK_ENGINE_BACKEND=d3d12"
"%~dp0Black-Engine-Project-Horizon.exe" --verify-horizon-assets
if errorlevel 1 exit /b 1
if /i "%~1"=="--verify" exit /b 0
start "" "%~dp0Black-Engine-Project-Horizon.exe"
"""
GENERATED = {
    "START-HERE.txt": READ_ME.encode("ascii"),
    "ASSET-PROVENANCE.txt": PROVENANCE.encode("ascii"),
    "Play Project Horizon.cmd": LAUNCHER.replace("\n", "\r\n").encode("ascii"),
}
SAFE_PATH = re.compile(r"[A-Za-z0-9_-]+(?:/[A-Za-z0-9_-]+)+\.glb")
WINDOWS_RESERVED = {"con","prn","aux","nul", *(f"com{i}" for i in range(1,10)), *(f"lpt{i}" for i in range(1,10))}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def parse_scene(data):
    require(0 < len(data) <= 65536, "scene size")
    tokens = data.decode("ascii").split()
    require(len(tokens) >= 14 and tokens[0] == "HORIZON_SCENE_V3" and tokens[1] == "151", "not exact v63 scene profile")
    require(all(math.isfinite(float(x)) for x in tokens[2:13]) and tokens[13] == "clear", "invalid scene header")
    names = set()
    for i in range(151):
        row = tokens[14 + i*7:21 + i*7]
        require(len(row) == 7, "short asset row")
        name, *numbers, flag = row
        require(len(name) <= 240 and SAFE_PATH.fullmatch(name) and
                all(x.split(".")[0].lower() not in WINDOWS_RESERVED for x in name.split("/")), "unsafe GLB path")
        x,y,z,scale,normal = map(float,numbers)
        require(all(math.isfinite(v) for v in (x,y,z,scale,normal)) and
                .01 <= scale <= 100 and 0 <= normal <= 2 and flag in ("0","1"), "invalid asset row")
        names.add(WORLD + name)
    require(len(names) == 104 and len({n.casefold() for n in names}) == 104, "unexpected unique GLB set size")
    tail = tokens[14+151*7:]
    require(bool(tail), "missing lights")
    count = int(tail[0])
    require(0 <= count <= 64 and len(tail) == 1+count*8 and all(math.isfinite(float(x)) for x in tail[1:]), "invalid lights")
    return names


def check_glb(stream, size):
    require(20 <= size <= MAX_GLB, "GLB size")
    header = stream.read(20)
    magic, version, declared, length, kind = struct.unpack("<4sIIII", header)
    require(magic == b"glTF" and version == 2 and declared == size and kind == 0x4e4f534a
            and 0 < length <= min(size-20, 4*1024*1024), "invalid GLB header")
    obj = json.loads(stream.read(length))
    require(isinstance(obj,dict), "invalid GLB JSON")
    pending=[obj]
    while pending:
        node=pending.pop()
        if isinstance(node,dict):
            if "uri" in node:
                uri=node["uri"]
                require(uri is None or isinstance(uri,str) and uri.startswith("data:"), "external GLB resource")
            pending.extend(node.values())
        elif isinstance(node,list): pending.extend(node)


def check_sky(profile, image):
    require(len(profile)<=4096 and
            profile.decode("ascii").splitlines()[0]=="BLACK_BAKED_SKY_V1" and
            "atlas project-horizon-cumulus.png" in profile.decode("ascii").splitlines(),"unexpected sky profile")
    head=image.read(29)
    require(len(head)==29 and head[:8]==b"\x89PNG\r\n\x1a\n" and head[12:16]==b"IHDR"
            and struct.unpack(">II",head[16:24])==(3072,4096) and head[24:26]==b"\x08\x06","unexpected sky PNG layout")


def source_path(root, relative):
    root = root.resolve(strict=True)
    name = PurePosixPath(relative)
    require(not name.is_absolute() and ".." not in name.parts, "source path escape")
    item = root
    for part in name.parts:
        item /= part
        attr = item.lstat()
        require(not stat.S_ISLNK(attr.st_mode) and not getattr(attr,"st_file_attributes",0)&0x400, "source link/reparse refused")
    actual = item.resolve(strict=True)
    require(actual.is_relative_to(root) and actual.is_file(), "not a regular in-bundle file")
    return actual


def digest_stream(stream):
    h = hashlib.sha256()
    for chunk in iter(lambda:stream.read(1024*1024),b""):
        h.update(chunk)
    return h.hexdigest()


def entry(path, name):
    with path.open("rb") as f:
        return {"path":name,"bytes":path.stat().st_size,"sha256":digest_stream(f)}


def bytes_entry(data,name):
    return {"path":name,"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()}


def inspect(root):
    scene = source_path(root,SCENE)
    require(scene.stat().st_size<=65536,"scene size")
    names = parse_scene(scene.read_bytes())
    files={}
    for name in sorted(names):
        p = source_path(root,name)
        with p.open("rb") as f: check_glb(f,p.stat().st_size)
        files[name]=p
    files[SCENE]=scene
    for name in SKY:
        p=source_path(root,name)
        require(0<p.stat().st_size<=MAX_GLB,"sky size")
        files[name]=p
    require(files[SKY[0]].stat().st_size<=4096,"sky profile size")
    with files[SKY[1]].open("rb") as f: check_sky(files[SKY[0]].read_bytes(),f)
    require(sum(p.stat().st_size for p in files.values())<=MAX_TOTAL,"bundle size")
    return files


def provenance(root, source_commit=None, engine_sha=None, public=False):
    def git(*args):
        return subprocess.check_output(["git","-C",str(root),*args])
    diff=git("diff","--binary","HEAD")
    source_files=("CMakeLists.txt","apps/engine/main.cpp","apps/engine/project_horizon_game.h",
                  "apps/engine/project_horizon_assets.h","tools/package_horizon_preview.py")
    pins=[entry(source_path(root,name),name) for name in source_files]
    head=git("rev-parse","HEAD").decode("ascii").strip()
    if public:
        require(source_commit==head and not diff,"public candidate requires exact clean tracked source HEAD")
        for name in source_files: git("ls-files","--error-unmatch","--",name)
        require(re.fullmatch(r"[0-9a-f]{64}",engine_sha or "") is not None,"public candidate requires expected engine SHA256")
    return {"base_commit":head,
            "distribution_scope":"owner-authorized-release-candidate" if public else "local-only",
            "expected_engine_sha256":engine_sha if public else None,
            "selected_source_files":pins,
            "tracked_diff_sha256":hashlib.sha256(diff).hexdigest(),
            "tracked_dirty":bool(diff),
            "claim":"owner-authorized assembly from supplied exact engine bytes; source commit is not a package attestation" if public else "local working-tree candidate; base commit is not a signed build attestation",
            "world_profile":"v63/151 entities/104 GLBs; exact allowlisted package only"}


def package(root, exe, out, source_commit=None, engine_sha=None, public=False):
    root=root.resolve(strict=True)
    require(out.parent.is_dir() and not out.exists() and out.suffix.lower()==".zip","choose a new ZIP in an existing output directory")
    files=inspect(root)
    exe=exe.resolve(strict=True)
    require(exe.name.lower()=="black_engine.exe" and 0<exe.stat().st_size<=MAX_GLB,"expected existing black_engine.exe")
    with exe.open("rb") as f: require(f.read(2)==b"MZ","native Windows executable required")
    files[EXE]=exe
    for name,relative in NOTICES.items(): files[name]=source_path(root,relative)
    recs=[entry(p,n) for n,p in files.items()]+[bytes_entry(data,n) for n,data in GENERATED.items()]
    records=sorted(recs,key=lambda x:x["path"])
    require(sum(x["bytes"] for x in records)<=MAX_TOTAL,"package too large")
    source=provenance(root,source_commit,engine_sha,public)
    if public: require(next(r["sha256"] for r in records if r["path"]==EXE)==engine_sha,"engine SHA256 mismatch")
    metadata={"format":"black-project-horizon-local-v1","source":source,"files":records}
    created=False
    try:
        # Stored ZIP minimizes CPU heating and creates no staging tree.
        archive=zipfile.ZipFile(out,"x",compression=zipfile.ZIP_STORED,allowZip64=False)
        created=True
        with archive:
            def info(name):
                record=zipfile.ZipInfo(name,date_time=(1980,1,1,0,0,0))
                record.create_system=3
                record.external_attr=(stat.S_IFREG|0o644)<<16
                return record
            for name,p in sorted(files.items()):
                with p.open("rb") as src, archive.open(info(name),"w") as dst:
                    for chunk in iter(lambda:src.read(1024*1024),b""): dst.write(chunk)
            for name,data in sorted(GENERATED.items()):archive.writestr(info(name),data)
            archive.writestr(info(MARKER),json.dumps(metadata,indent=2,sort_keys=True)+"\n")
        return verify(out)
    except BaseException:
        if created: out.unlink(missing_ok=True)
        raise


def verify(out):
    require(out.is_file() and out.stat().st_size <= MAX_TOTAL + 1024*1024,"archive size")
    with zipfile.ZipFile(out) as z:
        members=z.infolist()
        names={i.filename for i in members}
        require(len(names)==len(members) and len({n.casefold() for n in names})==len(names),"duplicate archive member")
        for member in members:
            mode=stat.S_IFMT(member.external_attr>>16)
            require(not member.is_dir() and not member.flag_bits&1 and mode in (0,stat.S_IFREG),"nonregular archive member")
        require(MARKER in names and SCENE in names and z.getinfo(MARKER).file_size<1024*1024 and
                z.getinfo(SCENE).file_size<=65536,"missing/oversized manifest")
        expected=parse_scene(z.read(SCENE))|set(SKY)|{EXE,MARKER,SCENE}|set(NOTICES)|set(GENERATED)
        require(names==expected,"unexpected or missing package member: extra="+str(sorted(names-expected)[:4])+" missing="+str(sorted(expected-names)[:4]))
        require(sum(m.file_size for m in members)<=MAX_TOTAL,"uncompressed size")
        meta=json.loads(z.read(MARKER))
        require(meta.get("format")=="black-project-horizon-local-v1","package format")
        source=meta.get("source",{})
        require(re.fullmatch(r"[0-9a-f]{40}",source.get("base_commit","")) is not None and
                re.fullmatch(r"[0-9a-f]{64}",source.get("tracked_diff_sha256","")) is not None and
                isinstance(source.get("tracked_dirty"),bool),"invalid local source identity")
        records=meta.get("files",[])
        required=expected-{MARKER}
        require(isinstance(records,list) and len(records)==len(required) and {r["path"] for r in records}==required,"invalid inventory")
        scope=source.get("distribution_scope")
        require(scope in ("local-only","owner-authorized-release-candidate"),"unknown distribution scope")
        if scope=="owner-authorized-release-candidate":
            require(not source["tracked_dirty"] and source.get("expected_engine_sha256")==next(r["sha256"] for r in records if r["path"]==EXE),"public engine provenance mismatch")
        for r in records:
            name=r["path"]; m=z.getinfo(name)
            mode=stat.S_IFMT(m.external_attr>>16)
            require(not m.is_dir() and not m.flag_bits&1 and mode in (0,stat.S_IFREG) and
                    0<m.file_size<=MAX_GLB and m.file_size==r["bytes"],"invalid file member")
            with z.open(m) as f: require(digest_stream(f)==r["sha256"],"member digest mismatch: "+name)
            if name.endswith(".glb"):
                with z.open(m) as f: check_glb(f,m.file_size)
            if name in GENERATED: require(z.read(m)==GENERATED[name],"unexpected launcher/notice")
        require(z.testzip() is None,"archive CRC mismatch")
        with z.open(EXE) as f: require(f.read(2)==b"MZ","invalid executable")
        require(z.getinfo(SKY[0]).file_size<=4096,"sky profile size")
        with z.open(SKY[1]) as f: check_sky(z.read(SKY[0]),f)
    with out.open("rb") as f: archive_sha=digest_stream(f)
    return {"archive":str(out),"bytes":out.stat().st_size,"sha256":archive_sha,"members":len(expected),"assets":104}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root",type=Path,default=ROOT)
    modes=parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--inspect",action="store_true")
    modes.add_argument("--package",type=Path)
    modes.add_argument("--verify",type=Path)
    parser.add_argument("--exe",type=Path)
    scope=parser.add_mutually_exclusive_group()
    scope.add_argument("--local-only",action="store_true",help="acknowledge local review only; not redistribution")
    scope.add_argument("--publication-authorized",action="store_true",help="prepare owner-authorized exact package, never upload")
    parser.add_argument("--source-commit")
    parser.add_argument("--engine-sha256")
    a=parser.parse_args()
    if a.inspect:
        files=inspect(a.root)
        result={"world_files":len(files),"glbs":104,"bytes":sum(p.stat().st_size for p in files.values())}
    elif a.verify: result=verify(a.verify)
    else:
        if not (a.local_only or a.publication_authorized) or not a.exe: parser.error("packaging requires a distribution scope and --exe")
        result=package(a.root,a.exe,a.package,a.source_commit,a.engine_sha256,a.publication_authorized)
    print(json.dumps(result,indent=2))
if __name__=="__main__":
    main()
