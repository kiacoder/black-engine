'''Create reproducible ZIPs and verify fresh extraction of cooked asset packages.
No external compressor, installer, admin rights, or authoring program is needed.
This proves archive integrity and isolation, not a clean operating-system install.
'''
from pathlib import Path, PurePosixPath
import argparse
import hashlib
import json
import os
import shutil
import stat
import tempfile
import zipfile
from package_character_demo import verify, manifest, sha

MAX_FILES = 4096
MAX_BYTES = 512 * 1024 * 1024
RESERVED = {'con','prn','aux','nul',*(f'com{i}' for i in range(1,10)),*(f'lpt{i}' for i in range(1,10))}

def portable_name(name):
    if not name or '\\' in name or name.startswith('/') or ':' in name or any(ord(c)<32 for c in name):
        raise ValueError(f'Unsafe archive name: {name!r}')
    parts=name.split('/')
    if any(not x or x in ('.','..') or x.endswith((' ','.')) or
           x.split('.')[0].casefold() in RESERVED for x in parts):
        raise ValueError(f'Unsafe archive name: {name!r}')
    return PurePosixPath(*parts)

def make_archive(package, archive):
    package=package.resolve(strict=True)
    verify(package)
    archive=archive.resolve()
    if archive.exists(): raise FileExistsError(archive)
    if package in archive.parents: raise ValueError('Archive cannot be inside the package')
    paths=['manifest.json']+[r['path'] for r in manifest(package)]
    if len(paths)>MAX_FILES: raise ValueError('Archive file count exceeds limit')
    archive.parent.mkdir(parents=True,exist_ok=True)
    fd,tmp=tempfile.mkstemp(prefix=archive.name+'.',dir=archive.parent)
    os.close(fd)
    try:
        with zipfile.ZipFile(tmp,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9,allowZip64=False) as z:
            seen=set();total=0
            for name in sorted(paths):
                path=portable_name(name)
                if name.casefold() in seen: raise ValueError('Case-colliding paths')
                seen.add(name.casefold())
                src=package.joinpath(*path.parts)
                if src.is_symlink() or not src.is_file(): raise ValueError('Not a regular package file')
                total+=src.stat().st_size
                if total>MAX_BYTES: raise ValueError('Archive size exceeds limit')
                info=zipfile.ZipInfo(name,date_time=(1980,1,1,0,0,0))
                info.create_system=3;info.external_attr=(stat.S_IFREG|0o644)<<16
                # Linux executable needs its portable execute bit after extraction.
                if name in ('black_character_player','black_geometry_cache'): info.external_attr=(stat.S_IFREG|0o755)<<16
                info.compress_type=zipfile.ZIP_DEFLATED
                with src.open('rb') as srcfile,z.open(info,'w') as dst:
                    shutil.copyfileobj(srcfile,dst,1024*1024)
        verify(package)
        # Hard-link the completed temp file to an exclusive destination, so
        # readers never observe a partially written archive and no file is replaced.
        os.link(tmp,archive)
        return sha(archive)
    finally:
        Path(tmp).unlink(missing_ok=True)

def extract_verified(archive,dest):
    archive=archive.resolve(strict=True);dest=dest.resolve()
    if dest.exists():raise FileExistsError(dest)
    dest.parent.mkdir(parents=True,exist_ok=True)
    temp=Path(tempfile.mkdtemp(prefix=dest.name+'-verify-',dir=dest.parent))
    success=False
    try:
        with zipfile.ZipFile(archive) as z:
            entries=z.infolist();seen=set();total=0
            if len(entries)>MAX_FILES:raise ValueError('Archive file count exceeds limit')
            for info in entries:
                path=portable_name(info.filename)
                mode=(info.external_attr>>16)&0xffff
                if info.is_dir() or stat.S_ISLNK(mode) or stat.S_IFMT(mode) not in (0,stat.S_IFREG):
                    raise ValueError('Archive contains unsupported nonregular entry')
                if info.flag_bits&1:raise ValueError('Encrypted entries not supported')
                folded=info.filename.casefold()
                if folded in seen:raise ValueError('Duplicate/case-colliding archive entry')
                seen.add(folded)
                total+=info.file_size
                if total>MAX_BYTES:raise ValueError('Archive expanded size exceeds limit')
                output=temp.joinpath(*path.parts);output.parent.mkdir(parents=True,exist_ok=True)
                with z.open(info) as src,output.open('xb') as dst:
                    shutil.copyfileobj(src,dst,1024*1024)
                if output.stat().st_size!=info.file_size:raise ValueError('Archive size mismatch')
                if info.filename in ('black_character_player','black_geometry_cache'):output.chmod(0o755)
            if 'manifest.json' not in seen:raise ValueError('No package manifest')
        files=verify(temp)
        if (temp/'black_skin_preview.exe').exists():(temp/'projects').mkdir(exist_ok=True)
        if dest.exists():raise FileExistsError(dest)
        os.rename(temp,dest);success=True
        return files
    finally:
        if not success:shutil.rmtree(temp)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('action',choices=['create','extract'])
    parser.add_argument('source',type=Path);parser.add_argument('destination',type=Path)
    args=parser.parse_args()
    if args.action=='create':print('ZIP SHA256:',make_archive(args.source,args.destination))
    else:print('Fresh extraction verified:',extract_verified(args.source,args.destination),'immutable files')
if __name__=='__main__':main()
