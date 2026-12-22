'''Run actual packaged native character playback without any source paths.
Creates proof outside the package with unrelated working directory.
'''
from pathlib import Path
import argparse
import json
import os
import subprocess
from package_character_demo import verify

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('package',type=Path)
    parser.add_argument('proof',type=Path)
    parser.add_argument('--backend',choices=['vulkan','d3d12','both'],default='both')
    parser.add_argument('--isolated-environment',action='store_true',help='Use OS-only PATH and fresh temp, without developer tool variables')
    parser.add_argument('--rig-editor',action='store_true',help='Verify native rig/weight authoring with the eight-influence asset')
    args=parser.parse_args()
    package=args.package.resolve(strict=True)
    proof=args.proof.resolve()
    files=verify(package)
    proof.mkdir(parents=True,exist_ok=False)
    cwd=proof/'isolated-cwd';cwd.mkdir()
    exe=package/'black_skin_preview.exe'
    env=os.environ.copy()
    if args.isolated_environment:
        # Keep the user's OS and graphics driver environment, but exclude toolchain
        # paths and inherited app settings. This is not a clean-Windows-VM claim.
        root=Path(os.environ['SystemRoot'])
        scratch=proof/'fresh-temp';scratch.mkdir()
        keys=('SystemRoot','WINDIR','SystemDrive','COMSPEC','PATHEXT','USERPROFILE','LOCALAPPDATA','APPDATA','PROGRAMDATA','USERNAME','PROCESSOR_ARCHITECTURE','NUMBER_OF_PROCESSORS','COMPUTERNAME')
        env={k:os.environ[k] for k in keys if k in os.environ}
        env.update(PATH=str(root/'System32')+';'+str(root),TEMP=str(scratch),TMP=str(scratch))
    env['BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS']='1'
    env['BLACK_ENGINE_D3D12_OFFLINE_SHADERS']='1'
    results=[]
    def invoke(label,flags,expected=0):
        proc=subprocess.run([str(exe),*flags],cwd=cwd,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                            text=True,errors='replace',timeout=300)
        (proof/(label+'.log')).write_text(proc.stdout,encoding='utf-8')
        ok=proc.returncode==expected
        results.append({'case':label,'exit':proc.returncode,'expected':expected,'passed':ok})
        print(label,'PASS' if ok else 'FAIL',f'code={proc.returncode}',flush=True)
        if not ok:print(proc.stdout,flush=True)
    # A missing external .bchar and arbitrary raw source path cannot escape
    # package-mode validation. No real external source file is opened.
    invoke('external-cooked-rejected',['--packaged','--asset',str(proof/'outside.bchar')],2)
    invoke('raw-source-rejected',['--packaged','--asset',str(package/'assets'/'not-cooked.fbx')],2)
    backends=['vulkan','d3d12'] if args.backend=='both' else [args.backend]
    for backend in backends:
        for mode in ('cpu-skin','gpu-skin'):
            kind=f'{backend}-{mode}'
            for name in ('locomotion','eight','fbx_rig','fbx_morph','quantized','fox','fbx_mixed'):
                label=f'{kind}-{name}'
                flags=['--packaged','--'+backend,'--'+mode,'--pbr','--asset',str(package/'assets'/f'{name}.bchar')]
                if name=='locomotion':flags+=['--verify-transitions']
                if name=='fox':flags+=['--clip','1']
                flags+=['--verify',str(proof/label)]
                invoke(label,flags)
            for name in ('obj_mtl','box_glb','box_gltf','fbx_static','texture_transform'):
                label=f'{kind}-{name}'
                flags=['--packaged','--'+backend,'--'+mode,'--pbr','--asset',str(package/'assets'/f'{name}.bchar'),
                       '--verify-static','--verify',str(proof/label)]
                invoke(label,flags)
            label=f'{kind}-editor'
            flags=['--packaged','--'+backend,'--'+mode,'--pbr','--asset',str(package/'assets'/'face.bchar'),
                   '--clip','2','--editor',str(proof/(label+'.bedit')),'--verify-editor','--verify',str(proof/label)]
            invoke(label,flags)
            if args.rig_editor and results[-1]['passed'] and 'NATIVE_EDITOR_BLEND_PROOF' not in (proof/(label+'.log')).read_text(encoding='utf-8'):
                results[-1]['passed']=False;print(label,'FAIL missing native editor blend proof',flush=True)
            if args.rig_editor:
                label=f'{kind}-rig-editor'
                flags=['--packaged','--'+backend,'--'+mode,'--pbr','--asset',str(package/'assets'/'eight.bchar'),
                       '--clip','0','--editor',str(proof/(label+'.bedit')),'--verify-editor','--verify',str(proof/label)]
                invoke(label,flags)
                if results[-1]['passed'] and not all(token in (proof/(label+'.log')).read_text(encoding='utf-8') for token in ('NATIVE_WEIGHT_RENDER_PROOF','NATIVE_BONE_RENDER_PROOF')):
                    results[-1]['passed']=False;print(label,'FAIL missing native bone/weight render proof',flush=True)
    if verify(package)!=files:raise RuntimeError('Package changed during verification')
    (proof/'results.json').write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
    failures=sum(not r['passed'] for r in results)
    print(f'{len(results)-failures}/{len(results)} package entry checks passed')
    return 1 if failures else 0
if __name__=='__main__':raise SystemExit(main())
