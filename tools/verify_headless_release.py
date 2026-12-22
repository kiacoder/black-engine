'''Cook and test a standalone CPU player in a new temporary package.
Runs on independent hosted Windows/Linux images; graphics are not qualified here.
'''
from pathlib import Path
import argparse,os,shutil,subprocess,tempfile
from package_character_demo import ASSETS,STATIC_ASSETS,CORPUS_DEPENDENCIES,ROOT

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--player',type=Path,required=True)
    parser.add_argument('--cook',type=Path,required=True)
    args=parser.parse_args()
    cook=args.cook.resolve(strict=True);player=args.player.resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix='black-headless-release-') as name:
        base=Path(name);source=base/'authoring';source.mkdir()
        package=base/'runtime';package.mkdir()
        scratch=base/'unrelated CWD';scratch.mkdir()
        temp=base/'private temp';temp.mkdir()
        if os.name=='nt':
            root=Path(os.environ['SystemRoot'])
            env={k:os.environ[k] for k in ('SystemRoot','WINDIR','SystemDrive','COMSPEC','PATHEXT','USERPROFILE','LOCALAPPDATA','APPDATA','PROGRAMDATA') if k in os.environ}
            env.update(PATH=str(root/'System32')+';'+str(root),TEMP=str(temp),TMP=str(temp))
        else:
            env={'PATH':'/usr/bin:/bin','HOME':str(temp),'TMPDIR':str(temp),'LANG':'C.UTF-8'}
        shutil.copy2(player,package/player.name)
        for label,relative in (ASSETS|STATIC_ASSETS).items():
            for rel in [relative,*CORPUS_DEPENDENCIES.get(label,[])]:
                dst=source/rel;dst.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(ROOT/rel,dst)
            dest=package/(label+'.bchar')
            flags=['cook-static'] if label in STATIC_ASSETS else ['cook']
            if label not in STATIC_ASSETS: rate=['--hz','120']
            else:rate=[]
            subprocess.run([str(cook),*flags,str(source/relative),str(dest),*rate],check=True,cwd=scratch,env=env,timeout=90)
        # Delete only the fresh, private authoring copies created above.
        shutil.rmtree(source)
        for asset in sorted(package.glob('*.bchar')):
            subprocess.run([str(package/player.name),str(asset)],check=True,cwd=scratch,env=env,timeout=90)
        print('INDEPENDENT HEADLESS PACKAGE PASS',len(list(package.glob('*.bchar'))),'assets; no graphics claim')
if __name__=='__main__':main()
