"""Reproducible Batch27 release qualification from prior verified cooked artifacts."""
import argparse, json, shutil, subprocess, sys, tempfile, zipfile
from pathlib import Path
from package_scene_interchange_demo import build
from package_character_demo import verify, sha

def main():
    p=argparse.ArgumentParser();p.add_argument('--build-root',type=Path,required=True);p.add_argument('--runtime-dir',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--platform',choices=['windows','linux'],required=True); a=p.parse_args()
    root=a.build_root.resolve(strict=True); out=a.output.resolve(); out.mkdir(parents=True,exist_ok=False)
    platform=a.platform; short='win' if platform=='windows' else 'linux'
    old=root/'Scene-Interchange-Batch8'/('release-'+platform)/'package'; verify(old)
    assets={f.name:f for f in (old/'assets').iterdir() if f.is_file()}
    b22=root/'Scene-Interchange-Batch22'; b23=root/'Scene-Interchange-Batch23'/'gpu'; b24=root/'Scene-Interchange-Batch24'/'Blender'; b25=root/'Scene-Interchange-Batch25'
    assets.update({'usd-dqs-rigid.bchar':b22/(short+'-final')/'RigidDQS.bchar','usd-dqs-rigid.bgcache':b22/(short+'-final')/'RigidDQS.bgcache','usd-dqs-affine.bgcache':b22/(short+'-final')/'AffineDQS.bgcache','usd-mixed-indexed.bchar':b22/(short+'-regression')/'MixedIndexedMorph.bchar','usd-mixed-indexed.bgcache':b22/(short+'-regression')/'MixedIndexedMorph.bgcache','blender-shape.bchar':b24/(short+'53')/'shape.bchar','blender-shape-rig.bchar':b24/(short+'53')/'shape-rig.bchar','alembic-instance.bgcache':b25/('instance-'+short+'.bgcache'),'usd-uv-axis.bgcache':b23/'AxisAligned-graph'/'asset.bgcache','usd-uv-rotation.bgcache':b23/'FreeRotation-graph'/'asset.bgcache','usd-uv-partition.bgcache':b23/'PartitionedCharts-graph'/'asset.bgcache'})
    package=out/'package'; build(a.runtime_dir,package,platform,assets); n=verify(package)
    archive=out/'scene-runtime.zip'
    with zipfile.ZipFile(archive,'x',compression=zipfile.ZIP_DEFLATED,compresslevel=5) as z:
        for f in sorted(package.rglob('*')):
            if f.is_file(): z.write(f,f.relative_to(package).as_posix())
    extracted=out/'fresh'; extracted.mkdir()
    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None: raise RuntimeError('ZIP CRC failure')
        z.extractall(extracted)
    if verify(extracted)!=n: raise RuntimeError('Extracted manifest mismatch')
    if platform=='windows':
        for name in assets:
            if name.startswith(('usd-dqs-','usd-mixed-indexed','blender-shape','alembic-instance','usd-uv-')):
                launcher=extracted/(name.rsplit('.',1)[0]+('-cache.cmd' if name.endswith('.bgcache') else '-character.cmd'))
                if not launcher.is_file() or name not in launcher.read_text(): raise RuntimeError('Missing or incorrect launcher '+name)
    licenses={f.name:sha(f) for f in (extracted/'licenses').rglob('*') if f.is_file()}
    if not {'BlackEngine-LICENSE.txt','Alembic-LICENSE.txt','Imath-LICENSE.md','LICENSE.md','README.ijg','ufbx-LICENSE.txt','warehouse-attribution.txt'}<=set(licenses): raise RuntimeError('Missing licenses')
    proof=out/'proof'; cmd=[sys.executable,str(Path(__file__).with_name('verify_scene_interchange_package.py')),str(extracted),str(proof),'--platform',platform,'--raw-alembic',str(Path(__file__).resolve().parents[1]/'tests/assets/interchange_alembic/instance_sdk.abc')]
    result=subprocess.run(cmd,check=False); cases=json.loads((proof/'results.json').read_text())
    report={'platform':platform,'manifest_files':n,'archive_sha256':sha(archive),'archive_bytes':archive.stat().st_size,'manifest_sha256':sha(extracted/'manifest.json'),'assets':{name:sha(path) for name,path in assets.items()},'licenses':licenses,'passed':sum(c['passed'] for c in cases),'total':len(cases),'exit':result.returncode,'commands':cmd}
    (out/'batch27-proof.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2)); return result.returncode
if __name__=='__main__':raise SystemExit(main())
