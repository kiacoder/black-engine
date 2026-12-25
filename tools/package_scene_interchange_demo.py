'''Create a local source-free scene/cache runtime package for the selected import profiles.
Authoring SDKs and raw source formats are intentionally absent; release evidence
distinguishes actual Windows graphics from portable Linux CPU playback.
'''
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import tempfile
from package_character_demo import manifest,verify,sha,ROOT

def build(runtime,output,platform,inputs):
    runtime=runtime.resolve(strict=True);output=output.absolute()
    if output.exists():raise FileExistsError(output)
    output.parent.mkdir(parents=True,exist_ok=True)
    stage=Path(tempfile.mkdtemp(prefix=output.name+'-stage-',dir=output.parent));done=False
    try:
        (stage/'assets').mkdir();(stage/'licenses').mkdir()
        ext='.exe' if platform=='windows' else ''
        names=['black_geometry_cache','black_character_player']
        if platform=='windows':names+=['black_geometry_cache_preview','black_skin_preview']
        for name in names:shutil.copy2(runtime/(name+ext),stage/(name+ext))
        for name,src in inputs.items():shutil.copy2(src.resolve(strict=True),stage/'assets'/name)
        licenses={'BlackEngine-LICENSE.txt':ROOT/'LICENSE',
                  'Alembic-LICENSE.txt':ROOT/'engine/alembic_vendor/ALEMBIC-LICENSE.txt',
                  'Imath-LICENSE.md':ROOT/'engine/alembic_vendor/IMATH-LICENSE.md',
                  'Alembic-source-provenance.md':ROOT/'engine/alembic_vendor/README.md'}
        for name,src in licenses.items():shutil.copy2(src,stage/'licenses'/name)
        shutil.copy2(ROOT/'THIRD_PARTY_NOTICES.md',stage/'licenses'/'THIRD_PARTY_NOTICES.md')
        shutil.copy2(ROOT/'third-party-native.cdx.json',stage/'third-party-native.cdx.json')
        (stage/'licenses'/'libjpeg-turbo').mkdir()
        for name in ('LICENSE.md','README.ijg'):
            shutil.copy2(ROOT/'engine/third_party/libjpeg-turbo'/name,stage/'licenses'/'libjpeg-turbo'/name)
        shutil.copy2(ROOT/'engine/third_party/ufbx/LICENSE',stage/'licenses'/'ufbx-LICENSE.txt')
        if any(name.startswith('warehouse-') for name in inputs):
            (stage/'licenses'/'warehouse-attribution.txt').write_text(
                'Warehouse test scene: adapted Box geometry by Cesium (2017), CC BY 4.0. '
                'Source: https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/Box\n'
                'License: https://creativecommons.org/licenses/by/4.0/\n'
                'Modifications: replicated geometry, altered transforms/materials, original tessellated panels, Blender DCC export and Black Engine native cooked conversion. No endorsement implied.\n',encoding='utf-8')

        if platform=='windows':
            from audit_windows_pe_dependencies import audit,is_crt_import
            system32=Path(os.environ['SystemRoot'])/'System32'
            reports=[]
            for name in names:
                result=audit(stage/(name+ext),system32,name.endswith('preview'))
                if any(r['status']=='unclassified-external' or is_crt_import(r['dll']) for r in result['dependencies']):
                    raise RuntimeError(f'Unexpected runtime dependency in {name}')
                reports.append(result)
            (stage/'windows-dependencies.json').write_text(json.dumps(reports,indent=2)+'\n',encoding='utf-8')
            launchers={'USD sample animation.cmd':'black_geometry_cache_preview.exe assets\\usd.bgcache --vulkan',
                              'Alembic geometry cache.cmd':'black_geometry_cache_preview.exe assets\\alembic.bgcache --vulkan',
                              'Blender rig playback.cmd':'black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\blender-animated.bchar',
                              'Blender static preview.cmd':'black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\blender-static.bchar'}
            if 'usd-composed.bgcache' in inputs:
                launchers['USD composed scene.cmd']='black_geometry_cache_preview.exe assets\\usd-composed.bgcache --vulkan'
            if 'blender-mixed.bchar' in inputs:
                launchers['Blender mixed scene.cmd']='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\blender-mixed.bchar'
            if 'usd-textured.bgcache' in inputs:
                launchers['USD PBR textures.cmd']='black_geometry_cache_preview.exe assets\\usd-textured.bgcache --vulkan'
            if 'usd-dcc-base.bchar' in inputs:
                launchers['USD Blender DCC color.cmd']='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\usd-dcc-base.bchar'
            if 'usd-dcc-normal.bchar' in inputs:
                launchers['USD Blender DCC normals.cmd']='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\usd-dcc-normal.bchar'
            for key, title in (
                ('blender-evaluated.bchar', 'Blender evaluated modifiers.cmd'),
                ('blender-compressed.bchar', 'Blender compressed PBR.cmd'),
                ('blender-multirig.bchar', 'Blender independent rigs.cmd'),
            ):
                if key in inputs:
                    launchers[title]='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\'+key
            for key, title in (
                ('alembic-affine.bgcache', 'Alembic deforming affine scene.cmd'),
                ('alembic-visibility.bgcache', 'Alembic animated visibility.cmd'),
                ('alembic-empty-visibility.bgcache', 'Alembic disappearance and reappearance.cmd'),
                ('alembic-visibility-sdk.bgcache', 'Alembic irregular SDK event visibility.cmd'),
            ):
                if key in inputs:
                    launchers[title]='black_geometry_cache_preview.exe assets\\'+key+' --vulkan --stream'
            for key, title in (
                ('warehouse-usd.bgcache','Warehouse USD stress scene.cmd'),
                ('warehouse-alembic.bgcache','Warehouse Alembic stress scene.cmd'),
            ):
                if key in inputs:
                    launchers[title]='black_geometry_cache_preview.exe assets\\'+key+' --vulkan --stream'
            if 'warehouse-blender.bchar' in inputs:
                launchers['Warehouse Blender stress scene.cmd']='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\warehouse-blender.bchar'
            for key in inputs:
                if key.startswith(('usd-dqs-','usd-mixed-indexed','blender-shape','alembic-instance','usd-uv-')):
                    launcher=key.rsplit('.',1)[0]+('-cache.cmd' if key.endswith('.bgcache') else '-character.cmd')
                    if key.endswith('.bgcache'): launchers[launcher]='black_geometry_cache_preview.exe assets\\'+key+' --vulkan --stream'
                    else: launchers[launcher]='black_skin_preview.exe --packaged --vulkan --gpu-skin --pbr --asset assets\\'+key
            for name,args in launchers.items():
                (stage/name).write_text('@echo off\ncd /d "%~dp0"\n'+args+'\nif errorlevel 1 pause\n',encoding='ascii')
        (stage/'README.txt').write_text(
            'BLACK ENGINE | scene/cache interchange release candidate\n'
            f'All {len(inputs)} assets are self-contained native cooked data. Authoring routes: pinned OpenUSD SDK bridge, native optional Alembic SDK, trusted-local installed Blender bridge.\n'
            'Default geometry cache uses exact authored sample/previous sample hold. Newer runtime builds may expose explicit index-correspondence interpolation; no GPU cache decoding claim.\n'+
            ('Windows ordinary native Vulkan/D3D12 raster playback with CPU cache decode; graphics driver and OS components required.\n' if platform=='windows' else 'Linux portable CPU runtime only; no native graphical application claim.\n')+
            'Full composition, arbitrary Blender scenes, arbitrary Alembic schemas and clean-machine physical Linux GPU remain unqualified.\n',
            encoding='utf-8')
        meta={'format':'black-character-runtime-package-v1','profile':'scene-interchange-'+platform,'assets':[
            {'path':f'assets/{name}','sha256':sha(stage/'assets'/name)} for name in sorted(inputs)],'files':manifest(stage)}
        (stage/'manifest.json').write_text(json.dumps(meta,sort_keys=True,indent=2)+'\n',encoding='utf-8')
        count=verify(stage)
        with tempfile.TemporaryDirectory(prefix='black-scene-cwd-') as tmp:
            for name in sorted(inputs):
                exe='black_geometry_cache' if name.endswith('.bgcache') else 'black_character_player'
                flags=['play'] if name.endswith('.bgcache') else []
                subprocess.run([str(stage/(exe+ext)),*flags,str(stage/'assets'/name)],cwd=tmp,check=True,timeout=90)
        if verify(stage)!=count:raise RuntimeError('Package mutated during playback')
        if output.exists():raise FileExistsError(output)
        os.rename(stage,output);done=True
        print(f'PACKAGE_SCENE_INTERCHANGE PASS: {platform}, {count} immutable files, {len(inputs)} assets')
    finally:
        if not done:shutil.rmtree(stage)

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--runtime-dir',required=True,type=Path)
    parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--platform',required=True,choices=['windows','linux'])
    for name in ('usd-cache','alembic-cache','blender-static','blender-animated'):parser.add_argument('--'+name,required=True,type=Path)
    parser.add_argument('--usd-composed',type=Path)
    parser.add_argument('--blender-mixed',type=Path)
    parser.add_argument('--usd-textured',type=Path)
    parser.add_argument('--usd-dcc-base',type=Path)
    parser.add_argument('--usd-dcc-normal',type=Path)
    for name in ('blender-evaluated','blender-compressed','blender-multirig'):
        parser.add_argument('--'+name,type=Path)
    for name in ('alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk'):
        parser.add_argument('--'+name,type=Path)
    args=parser.parse_args()
    inputs={'usd.bgcache':args.usd_cache,'alembic.bgcache':args.alembic_cache,
            'blender-static.bchar':args.blender_static,'blender-animated.bchar':args.blender_animated}
    if args.usd_composed:inputs['usd-composed.bgcache']=args.usd_composed
    if args.blender_mixed:inputs['blender-mixed.bchar']=args.blender_mixed
    if args.usd_textured:inputs['usd-textured.bgcache']=args.usd_textured
    if args.usd_dcc_base:inputs['usd-dcc-base.bchar']=args.usd_dcc_base
    if args.usd_dcc_normal:inputs['usd-dcc-normal.bchar']=args.usd_dcc_normal
    for name in ('blender-evaluated','blender-compressed','blender-multirig'):
        value=getattr(args,name.replace('-','_'))
        if value: inputs[name+'.bchar']=value
    for name in ('alembic-affine','alembic-visibility','alembic-empty-visibility','alembic-visibility-sdk'):
        value=getattr(args,name.replace('-','_'))
        if value: inputs[name+'.bgcache']=value
    build(args.runtime_dir,args.output,args.platform,inputs)
if __name__=='__main__':main()
