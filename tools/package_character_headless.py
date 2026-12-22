'''Build a Linux CPU-only package from verified cooked assets of the native package.
This does not claim Linux GUI, Vulkan hardware or Windows executable portability.
'''
from pathlib import Path
from tempfile import mkdtemp
import argparse
import json
import os
import shutil
import subprocess
from package_character_demo import manifest,verify

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--player',type=Path,required=True)
    parser.add_argument('--cooked-package',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    source=args.cooked_package.resolve(strict=True);verify(source)
    output=args.output.resolve()
    if output.exists():raise FileExistsError('Refusing to overwrite an existing package')
    output.parent.mkdir(parents=True,exist_ok=True)
    stage=Path(mkdtemp(prefix=output.name+'-staged-',dir=output.parent));success=False
    try:
        shutil.copy2(args.player.resolve(strict=True),stage/'black_character_player')
        shutil.copytree(source/'assets',stage/'assets')
        shutil.copytree(source/'licenses',stage/'licenses')
        (stage/'README.txt').write_text('Black Engine cooked character CPU-only playback package. Run black_character_player assets/locomotion.bchar. No source assets or authoring program needed. No graphics, editor or physical GPU qualification. Tested on Ubuntu WSL GCC; compatible host C++ runtime required.\n',encoding='utf-8')
        meta={'format':'black-character-runtime-package-v1','profile':'linux-headless-cpu','files':manifest(stage)}
        (stage/'manifest.json').write_text(json.dumps(meta,sort_keys=True,indent=2)+'\n',encoding='utf-8')
        files=verify(stage)
        for asset in sorted((stage/'assets').glob('*.bchar')):
            subprocess.run([str(stage/'black_character_player'),str(asset)],cwd='/tmp',check=True,timeout=90)
        if verify(stage)!=files:raise RuntimeError('Package modified while playing')
        if output.exists():raise FileExistsError('Package destination already exists')
        os.rename(stage,output);success=True
        print(f'Portable CPU package verified: {files} files, {len(list((output/"assets").glob("*.bchar")))} assets')
    finally:
        if not success and stage.exists():shutil.rmtree(stage)
if __name__=='__main__':main()
