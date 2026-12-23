'''Verify extracted source-free scene/cache packages on their declared runtime platform.'''
from pathlib import Path
import argparse
import json
import os
import subprocess
from package_character_demo import verify,sha

def main():
    p=argparse.ArgumentParser()
    p.add_argument('package',type=Path);p.add_argument('proof',type=Path)
    p.add_argument('--platform',required=True,choices=['windows','linux'])
    p.add_argument('--raw-blend',type=Path,help='Optional genuine external .blend for format refusal test')
    p.add_argument('--raw-alembic',type=Path,help='Optional genuine external .abc for format refusal test')
    args=p.parse_args()
    package=args.package.resolve(strict=True);proof=args.proof.resolve()
    count=verify(package)
    metadata=json.loads((package/'manifest.json').read_text(encoding='utf-8'))
    mandatory={'usd.bgcache','alembic.bgcache','blender-static.bchar','blender-animated.bchar'}
    optional={'usd-composed.bgcache','blender-mixed.bchar','usd-textured.bgcache','usd-dcc-base.bchar','usd-dcc-normal.bchar','blender-evaluated.bchar','blender-compressed.bchar','blender-multirig.bchar','alembic-affine.bgcache','alembic-visibility.bgcache','alembic-empty-visibility.bgcache','alembic-visibility-sdk.bgcache','warehouse-usd.bgcache','warehouse-alembic.bgcache','warehouse-blender.bchar'}
    optional.update({'usd-dqs-rigid.bchar','usd-dqs-rigid.bgcache','usd-dqs-affine.bgcache','usd-mixed-indexed.bchar','usd-mixed-indexed.bgcache','blender-shape.bchar','blender-shape-rig.bchar','alembic-instance.bgcache','usd-uv-axis.bgcache','usd-uv-rotation.bgcache','usd-uv-partition.bgcache'})
    names={p.name for p in (package/'assets').iterdir() if p.is_file()}
    if not mandatory<=names<=mandatory|optional:
        raise RuntimeError('Unexpected packaged scene asset inventory')
    if {a['path'] for a in metadata['assets']}!={f'assets/{n}' for n in names}:
        raise RuntimeError('Scene asset manifest mismatch')
    for record in metadata['assets']:
        if sha(package/record['path'])!=record['sha256']:raise RuntimeError('Scene asset digest mismatch')
    cache_names=sorted(n[:-8] for n in names if n.endswith('.bgcache'))
    character_names=sorted(n[:-6] for n in names if n.endswith('.bchar'))
    static_characters={'blender-static','usd-dcc-base','usd-dcc-normal','blender-evaluated','blender-compressed','warehouse-blender'}
    proof.mkdir(parents=True,exist_ok=False)
    cwd=proof/'unrelated cwd';cwd.mkdir()
    temp=proof/'fresh temp';temp.mkdir()
    win=args.platform=='windows'
    ext='.exe' if win else ''
    if win:
        root=Path(os.environ['SystemRoot'])
        env={k:os.environ[k] for k in ('SystemRoot','WINDIR','SystemDrive','COMSPEC','PATHEXT','USERPROFILE','LOCALAPPDATA','APPDATA','PROGRAMDATA','USERNAME','PROCESSOR_ARCHITECTURE','NUMBER_OF_PROCESSORS','COMPUTERNAME') if k in os.environ}
        env.update(PATH=str(root/'System32')+';'+str(root),TEMP=str(temp),TMP=str(temp),
                   BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS='1',BLACK_ENGINE_D3D12_OFFLINE_SHADERS='1')
    else:env={'PATH':'/usr/bin:/bin','LANG':'C.UTF-8','HOME':str(temp),'TMPDIR':str(temp)}
    results=[]
    def invoke(label,name,flags,expected,marker=''):
        proc=subprocess.run([str(package/(name+ext)),*map(str,flags)],cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace',timeout=300)
        (proof/(label+'.log')).write_text(proc.stdout,encoding='utf-8')
        ok=proc.returncode==expected and marker in proc.stdout
        results.append({'case':label,'exit':proc.returncode,'expected':expected,'passed':ok})
        print(label,'PASS' if ok else 'FAIL',f'code={proc.returncode}',flush=True)
        if not ok:print(proc.stdout,flush=True)
    for n in cache_names:
        invoke('cpu-'+n,'black_geometry_cache',['play',package/'assets'/(n+'.bgcache')],0,'SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS')
        if n in ('alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk','warehouse-usd','warehouse-alembic','alembic-instance','usd-dqs-rigid','usd-dqs-affine','usd-mixed-indexed'):
            invoke('stream-'+n,'black_geometry_cache',['stream-play',package/'assets'/(n+'.bgcache')],0,'SELF_CONTAINED_GEOMETRY_CACHE_PLAYBACK PASS')
    for n in character_names:
        invoke('cpu-'+n,'black_character_player',[package/'assets'/(n+'.bchar')],0,'SELF_CONTAINED_CPU_PLAYBACK PASS')
    invoke('raw-cache-refused','black_geometry_cache',['play',package/'assets'/'not-cooked.abc'],1)
    if args.raw_alembic:
        real=args.raw_alembic.resolve(strict=True)
        if real.suffix.lower()!='.abc' or not real.is_file() or real.stat().st_size==0 or package in real.parents:
            raise RuntimeError('Expected genuine external Alembic source')
        invoke('existing-raw-alembic-refused','black_geometry_cache',['play',real],1,'Geometry cache load requires .bgcache')
    if args.raw_blend:
        real=args.raw_blend.resolve(strict=True)
        if real.suffix.lower()!='.blend' or not real.is_file() or real.stat().st_size==0 or package in real.parents:
            raise RuntimeError('Expected genuine external Blender source')
        invoke('existing-raw-blend-player-refused','black_character_player',[real],2,'Only cooked .bchar allowed')
        if win:
            invoke('existing-raw-blend-preview-refused','black_skin_preview',['--packaged','--asset',real],2,'Package accepts only cooked .bchar assets')
    if win:
        invoke('raw-blender-refused','black_skin_preview',['--packaged','--asset',package/'assets'/'not-cooked.blend'],2)
        for backend in ('vulkan','d3d12'):
            for n in cache_names:
                label=f'{backend}-{n}'
                flags=[package/'assets'/(n+'.bgcache'),'--'+backend,'--verify',proof/label]
                if n in ('usd','alembic','alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk','alembic-instance','usd-dqs-rigid','usd-dqs-affine','usd-mixed-indexed'):flags.append('--expect-motion')
                if n in ('alembic-empty-visibility','alembic-visibility-sdk'):flags.append('--verify-visibility')
                if n in ('alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk','warehouse-usd','warehouse-alembic','alembic-instance','usd-dqs-rigid','usd-dqs-affine','usd-mixed-indexed'):flags.extend(['--stream','--verify-all'])
                invoke(label,'black_geometry_cache_preview',flags,0,'NATIVE_CACHE_RENDER PASS')
                if n in ('alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk','warehouse-usd','warehouse-alembic','alembic-instance','usd-dqs-rigid','usd-dqs-affine','usd-mixed-indexed'):
                    log=(proof/(label+'.log')).read_text(encoding='utf-8')
                    if 'NATIVE_CACHE_STREAM_RENDER PASS' not in log or (n in ('alembic-empty-visibility','alembic-visibility-sdk') and 'NATIVE_CACHE_VISIBILITY_RENDER PASS' not in log):
                        results[-1]['passed']=False
                        print(label,'FAIL: source-free streaming/visibility proof missing',flush=True)
            for mode in ('cpu-skin','gpu-skin'):
                for n in character_names:
                    label=f'{backend}-{mode}-{n}'
                    flags=['--packaged','--'+backend,'--'+mode,'--pbr','--asset',package/'assets'/(n+'.bchar'),'--verify',proof/label]
                    if n in static_characters:flags.append('--verify-static')
                    invoke(label,'black_skin_preview',flags,0,'STATIC_COOKED_RENDER_PROOF' if n in static_characters else 'capture=2')
                    if n=='blender-multirig' and mode=='gpu-skin':
                        log=(proof/(label+'.log')).read_text(encoding='utf-8')
                        if 'gpu_scene_meshes=2 gpu_scene_vertices=168 gpu_palette_bytes=240 gpu_status_verified=1' not in log:
                            results[-1]['passed']=False
                            print(label,'FAIL: independent two-palette GPU accounting',flush=True)
    for suffix,exe,flags,expected in (('.bgcache','black_geometry_cache',['play'],1),('.bchar','black_character_player',[],1)):
        original=next((package/'assets').glob('*'+suffix))
        bad=proof/('corrupt'+suffix)
        raw=bytearray(original.read_bytes());raw[-1]^=1;bad.write_bytes(raw)
        invoke('corrupt-'+suffix[1:],exe,[*flags,bad],expected)
    if verify(package)!=count:raise RuntimeError('Package mutated during verification')
    (proof/'results.json').write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
    n=sum(r['passed'] for r in results)
    print(f'{n}/{len(results)} package checks passed',flush=True)
    return int(n!=len(results))
if __name__=='__main__':raise SystemExit(main())
