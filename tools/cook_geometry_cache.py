'''Cook bridge-produced baked GLB samples into a self-contained native geometry cache.

Accepts only the bounded manifest contract; no source scripts are executed. Frame
GLBs are copied to a fresh temporary staging area without external sidecars and
validated by the engine's existing native static importer. Runtime read is CPU
sample/hold, not Alembic/USD live composition, interpolation, or GPU deformation.
'''
from pathlib import Path
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import hashlib
import json
import math
import os
import re
import shutil
import stat
import subprocess
import tempfile

SCHEMAS={'black.usd-bridge.v1':'usd-bridge','black.alembic-bridge.v1':'alembic-bridge'}
MAX_MANIFEST=1024*1024
MAX_SAMPLES=4096
MAX_FRAME=128*1024*1024
MAX_TOTAL=256*1024*1024
HASH=re.compile(r'[0-9a-f]{64}\Z')
NAME=re.compile(r'[A-Za-z0-9_-][A-Za-z0-9_.-]{0,94}\.glb\Z')
def unique_keys(items):
    result={}
    for k,v in items:
        if k in result:raise ValueError('Duplicate manifest key: '+k)
        result[k]=v
    return result
def ensure_regular(p):
    info=p.lstat()
    if not stat.S_ISREG(info.st_mode) or p.is_symlink() or getattr(info,'st_file_attributes',0)&0x400:
        raise ValueError('Refusing link, reparse point or non-regular file')
    return info
def sha(p):
    with p.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()
def load_manifest(path):
    if ensure_regular(path).st_size>MAX_MANIFEST:raise ValueError('Manifest too large')
    m=json.loads(path.read_text(encoding='utf-8'),object_pairs_hook=unique_keys)
    if not isinstance(m,dict) or m.get('schema') not in SCHEMAS:raise ValueError('Unsupported bridge manifest')
    if not isinstance(m.get('source_sha256'),str) or not HASH.fullmatch(m['source_sha256']):
        raise ValueError('Missing source digest')
    if 'deformation' in m and (m['schema']!='black.usd-bridge.v1' or m['deformation'] not in {'usdskel-lbs-baked','usdskel-dqs-baked'}):
        raise ValueError('Unsupported bridge deformation profile')
    if 'bake_step_time_codes' in m:
        step=m['bake_step_time_codes']
        if m.get('deformation') not in {'usdskel-lbs-baked','usdskel-dqs-baked'} or type(step) not in (int,float) or not math.isfinite(step) or not 0<step<=1e9:raise ValueError('Invalid skeletal resampling receipt')
    frames=m.get('frames')
    if not isinstance(frames,list) or not 1<=len(frames)<=MAX_SAMPLES:raise ValueError('Frame count outside bounds')
    previous=None;first=None;seen=set();total=0
    for frame in frames:
        if not isinstance(frame,dict):raise ValueError('Invalid frame object')
        t=frame.get('seconds')
        if type(t) not in (int,float) or not math.isfinite(t) or abs(t)>1e9 or (previous is not None and t<=previous):
            raise ValueError('Frame times must be finite and strictly increasing')
        if first is None:first=t
        if t-first>3600:raise ValueError('Cache timeline exceeds one hour')
        previous=t
        name=frame.get('file')
        if not isinstance(name,str) or not NAME.fullmatch(name) or '..' in name or name.casefold() in seen:
            raise ValueError('Unsafe or duplicate frame path')
        seen.add(name.casefold())
        if not isinstance(frame.get('sha256'),str) or not HASH.fullmatch(frame['sha256']):
            raise ValueError('Missing frame digest')
        n=frame.get('bytes')
        if type(n) is not int or not 1<=n<=MAX_FRAME:raise ValueError('Frame byte size outside bounds')
        total+=n
        if total>MAX_TOTAL:raise ValueError('Aggregate input exceeds byte budget')
    return m
def cook(manifest,cache_exe,output):
    manifest=manifest.absolute()
    m=load_manifest(manifest)
    input_root=manifest.parent.resolve(strict=True)
    exe=cache_exe.resolve(strict=True)
    output=output.absolute()
    if output.suffix.lower()!='.bgcache' or output.exists():raise ValueError('Require new .bgcache output')
    output.parent.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory(prefix='black-cache-stage-',dir=output.parent) as stage:
        stage=Path(stage)
        seq=stage/'sequence.tsv'
        lines=['BLACK_GEOMETRY_CACHE_V1',SCHEMAS[m['schema']]]
        for frame in m['frames']:
            p=input_root/frame['file']
            info=ensure_regular(p)
            if info.st_size!=frame['bytes'] or p.resolve(strict=True).parent!=input_root:
                raise ValueError('Frame path or size mismatch')
            staged=stage/frame['file']
            h=hashlib.sha256()
            remaining=frame['bytes']
            with p.open('rb') as src,staged.open('xb') as dst:
                while remaining:
                    data=src.read(min(remaining,1024*1024))
                    if not data:raise ValueError('Frame truncated during staging')
                    dst.write(data);h.update(data);remaining-=len(data)
                if src.read(1):raise ValueError('Frame changed size during staging')
            if h.hexdigest()!=frame['sha256']:raise ValueError('Frame digest mismatch')
            lines.append(str(frame['seconds'])+'\t'+frame['file'])
        seq.write_text('\n'.join(lines)+'\n',encoding='ascii')
        candidate=stage/'candidate.bgcache'
        subprocess.run([str(exe),'pack',str(seq),str(candidate)],cwd=stage,check=True,timeout=300)
        # Native pack completed; remove private temporary frame inputs, then qualify
        # replay from the self-contained candidate alone.
        for frame in m['frames']:(stage/frame['file']).unlink()
        seq.unlink()
        subprocess.run([str(exe),'play',str(candidate)],cwd=stage,check=True,timeout=300)
        result={'format':'black.geometry-cache.v1','bridge_schema':m['schema'],'source_sha256':m['source_sha256'],
                'samples':len(m['frames']),'cache_sha256':sha(candidate),'bytes':candidate.stat().st_size}
        if 'deformation' in m:result['deformation']=m['deformation']
        if 'bake_step_time_codes' in m:result['bake_step_time_codes']=m['bake_step_time_codes']
        # Publish only a complete validated artifact; never overwrite existing file.
        os.link(candidate,output)
        print(json.dumps(result,sort_keys=True))
    return result

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest',type=Path)
    parser.add_argument('--cache-exe',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parse_cli(parser,"geometry-cache")
    cook(args.manifest,args.cache_exe,args.output)
if __name__=='__main__':
    try:
        main()
    except (OSError,ValueError,RuntimeError,KeyError,subprocess.SubprocessError) as exc:
        report_error('geometry-cache','cook failed',exc)
        raise SystemExit(1)
