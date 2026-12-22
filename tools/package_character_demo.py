'''Create a new self-contained Black Engine character runtime package.
Offline runtime consumes only native .bchar files. Source import happens here.
No source, Blender, Python or asset converter is needed after packaging.
'''
from pathlib import Path
from tempfile import mkdtemp
import argparse
import hashlib
import json
import os
import shutil
import subprocess

ROOT=Path(__file__).resolve().parents[1]
ASSETS={
    'locomotion': 'tests/assets/interchange_skin/blender_locomotion.glb',
    'face': 'tests/assets/interchange_morph/blender_face.glb',
    'eight': 'tests/assets/interchange_skin8/eight_morph.gltf',
    'fbx_rig': 'tests/assets/interchange_fbx_skin_fidelity/rig_embedded.fbx',
    'fbx_morph': 'tests/assets/interchange_fbx_skin_fidelity/morph_only.fbx',
    'quantized': 'tests/assets/interchange_quantization/quantized_skin_morph.gltf',
}
STATIC_ASSETS={
    'obj_mtl': 'tests/assets/interchange_obj_mtl/mirrored_opaque.obj',
    'box_glb': 'tests/assets/interchange_corpus/khronos/Box/Box.glb',
    'box_gltf': 'tests/assets/interchange_corpus/khronos/Box/Box.gltf',
    'fbx_static': 'tests/assets/interchange_parts/panels.fbx',
    'texture_transform': 'tests/assets/interchange_corpus/khronos/TextureTransformTest/TextureTransformTest.gltf',
}
# Exact relative dependencies for this deliberately fixed packaging corpus.
# This is not a general arbitrary-source dependency discovery service.
CORPUS_DEPENDENCIES={
    'obj_mtl': ['tests/assets/interchange_obj_mtl/'+x for x in ('mirrored_opaque.mtl','albedo_opaque.png','normal.png')],
    'box_gltf': ['tests/assets/interchange_corpus/khronos/Box/Box0.bin'],
    'texture_transform': ['tests/assets/interchange_corpus/khronos/TextureTransformTest/'+x for x in
                          ('TextureTransformTest.bin','Arrow.png','Correct.png','Error.png','NotSupported.png','UV.png')],
}
def sha(path):
    h=hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda:f.read(1024*1024),b''):
            h.update(chunk)
    return h.hexdigest()
def manifest(directory):
    paths=(p for p in directory.rglob('*') if p.is_file()
           and p.relative_to(directory).as_posix()!='manifest.json'
           and p.relative_to(directory).parts[0]!='projects')
    # Path ordering itself is platform dependent (WindowsPath is case-folded).
    # Canonicalize on the case-preserving portable path strings.
    return [{'path':p.relative_to(directory).as_posix(),'bytes':p.stat().st_size,'sha256':sha(p)}
            for p in sorted(paths,key=lambda p:p.relative_to(directory).as_posix())]
def verify(directory):
    meta=json.loads((directory/'manifest.json').read_text(encoding='utf-8'))
    expected=meta.get('files')
    if meta.get('format')!='black-character-runtime-package-v1' or not isinstance(expected,list):
        raise RuntimeError('Package manifest invalid')
    if len({r['path'] for r in expected})!=len(expected) or manifest(directory)!=sorted(expected,key=lambda r:r['path']):
        raise RuntimeError('Package manifest mismatch')
    if not any((directory/'assets').glob('*.bchar')):
        raise RuntimeError('No cooked character assets')
    if any(p.suffix.lower() in {'.gltf','.glb','.fbx','.obj','.mtl','.blend'} for p in directory.rglob('*')):
        raise RuntimeError('Raw source detected in package')
    return len(meta['files'])
def build(runtime,cook,output,hz):
    runtime=runtime.resolve(strict=True);cook=cook.resolve(strict=True)
    output=output.resolve()
    if output.exists():raise FileExistsError('Refusing to overwrite an existing package')
    output.parent.mkdir(parents=True,exist_ok=True)
    temp=Path(mkdtemp(prefix=output.name+'-staged-',dir=output.parent))
    success=False
    try:
        (temp/'assets').mkdir()
        (temp/'licenses').mkdir()
        (temp/'projects').mkdir()
        shutil.copy2(runtime,temp/'black_skin_preview.exe')
        for name,src in ASSETS.items():
            dest=temp/'assets'/f'{name}.bchar'
            subprocess.run([str(cook),'cook',str(ROOT/src),str(dest),'--hz',str(hz)],check=True)
            if not dest.is_file():raise RuntimeError('Cook did not produce output '+name)
        for name,src in STATIC_ASSETS.items():
            dest=temp/'assets'/f'{name}.bchar'
            subprocess.run([str(cook),'cook-static',str(ROOT/src),str(dest)],check=True)
            if not dest.is_file():raise RuntimeError('Static cook did not produce output '+name)
        licenses={'BlackEngine-LICENSE.txt':ROOT/'LICENSE',
                  'Interchange-corpus-ATTRIBUTION.md':ROOT/'tests/assets/interchange_corpus/README.md',
                  'Khronos-source-MANIFEST.json':ROOT/'tests/assets/interchange_corpus/khronos/MANIFEST.json',
                  'ufbx-LICENSE.txt':ROOT/'engine/third_party/ufbx/LICENSE',
                  'libjpeg-turbo-LICENSE.md':ROOT/'engine/third_party/libjpeg-turbo/LICENSE.md'}
        for name,src in licenses.items():shutil.copy2(src,temp/'licenses'/name)
        launchers={
            'Play PBR Character.cmd':'--packaged --vulkan --gpu-skin --pbr --locomotion',
            'Play CPU Character.cmd':'--packaged --vulkan --cpu-skin --pbr --locomotion',
            'Edit Facial Animation.cmd':'--packaged --vulkan --gpu-skin --pbr --asset assets\\face.bchar --clip 2 --editor projects\\character-editor.bedit',
            'Play Textured FBX.cmd':'--packaged --vulkan --gpu-skin --pbr --asset assets\\fbx_rig.bchar --clip 0',
            'View OBJ Material.cmd':'--packaged --vulkan --gpu-skin --pbr --asset assets\\obj_mtl.bchar',
            'View GLTF Texture Transform.cmd':'--packaged --vulkan --gpu-skin --pbr --asset assets\\texture_transform.bchar',
        }
        for name,args in launchers.items():
            (temp/name).write_text('@echo off\ncd /d "%~dp0"\n"%~dp0black_skin_preview.exe" '+args+'\n',encoding='ascii')
        (temp/'README.txt').write_text(
            'BLACK ENGINE | COOKED CHARACTER RUNTIME V1\n\n'
            'Launch Play PBR Character.cmd for native Vulkan PBR animation, N selects next state.\n'
            'Play CPU Character.cmd is the explicit CPU deformation fallback.\n'
            'Edit Facial Animation.cmd opens the native settings inspector and self-contained baked face asset.\n'
            'Play Textured FBX.cmd loads cooked rig + morph + textures; no FBX source is required.\n\n'
            'Windows 64-bit, compatible native GPU/driver and installed Microsoft Visual C++ runtime required.\n'
            'Package tested on THINKCOCO; no clean OS install or automatic redistribution of system DLLs claimed.\n'
            'The .bchar material, geometry, skeleton and baked samples are self-contained; original authored curves are approximated between uniform samples.\n'
            'This is a declared character runtime profile, not full production engine/editor or all-format conformance.\n'
            'The editor writes a .bedit settings file inside the separate projects folder; project files are intentionally outside the immutable manifest.\n'
            'Original package manifest covers immutable shipped contents, source/dependency hashes for this fixed corpus, and may be checked after creating user project files.\n',
            encoding='utf-8')
        provenance=[{'cooked':f'assets/{name}.bchar','source':src,'source_sha256':sha(ROOT/src),
                      'mode':'static' if name in STATIC_ASSETS else 'sampled-animation',
                      'dependencies':[{'path':dep,'sha256':sha(ROOT/dep)} for dep in CORPUS_DEPENDENCIES.get(name,[])],
                      'cooked_sha256':sha(temp/'assets'/f'{name}.bchar')}
                     for name,src in sorted((ASSETS|STATIC_ASSETS).items())]
        meta={'format':'black-character-runtime-package-v1','bake_hz':hz,'source_provenance':provenance,
              'files':manifest(temp)}
        (temp/'manifest.json').write_text(json.dumps(meta,sort_keys=True,indent=2)+'\n',encoding='utf-8')
        files=verify(temp)
        # Atomic directory publication on the same filesystem; no preexisting package is touched.
        if output.exists():raise FileExistsError('Refusing to overwrite an existing package')
        os.rename(temp,output);success=True
        print(f'Package verified ({files} files) at {output}')
    finally:
        if not success and temp.exists():shutil.rmtree(temp)
def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--runtime',type=Path)
    parser.add_argument('--cook',type=Path)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--hz',type=int,default=120)
    parser.add_argument('--verify-only',action='store_true')
    args=parser.parse_args()
    if args.verify_only:
        print(f'Package verified ({verify(args.output)} files)');return
    if not args.runtime or not args.cook or not 1<=args.hz<=120:parser.error('runtime, cook and valid sample frequency required')
    build(args.runtime,args.cook,args.output,args.hz)
if __name__=='__main__':main()
