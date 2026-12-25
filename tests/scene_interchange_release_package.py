"""Package the final bounded scene-interchange profile, verify fresh archive contents."""
from pathlib import Path
import argparse,hashlib,json,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
from package_scene_interchange_demo import build
from package_character_demo import verify,sha
def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("runtime","previous","stress","output","raw-blend","raw-alembic"):
        p.add_argument("--"+n,type=Path,required=True)
    p.add_argument("--platform",choices=("windows","linux"),required=True)
    a=p.parse_args()
    prior=a.previous.resolve(strict=True);verify(prior)
    stress=a.stress.resolve(strict=True);manifest=json.loads((prior/"manifest.json").read_text())
    inputs={Path(item["path"]).name:prior/item["path"] for item in manifest["assets"]}
    assert len(inputs)==16
    inputs.update({"warehouse-usd.bgcache":stress/"usdz.bgcache","warehouse-alembic.bgcache":stress/"abc.bgcache",
                   "warehouse-blender.bchar":stress/"blend.bchar"})
    base=a.output.absolute();base.mkdir(exist_ok=False)
    package=base/"package";fresh=base/"fresh";proof=base/"proof"
    build(a.runtime,package,a.platform,inputs)
    archive=Path(shutil.make_archive(str(base/("BlackEngine-Scene-Interchange-B8-"+a.platform)),"zip",root_dir=package))
    shutil.unpack_archive(archive,fresh)
    if a.platform=="linux":
        for name in ("black_character_player","black_geometry_cache"):
            fp=fresh/name;fp.chmod(fp.stat().st_mode|0o111)
    verify(fresh)
    subprocess.run([sys.executable,str(ROOT/"tools/verify_scene_interchange_package.py"),str(fresh),str(proof),
                    "--platform",a.platform,"--raw-blend",str(a.raw_blend.resolve(strict=True)),
                    "--raw-alembic",str(a.raw_alembic.resolve(strict=True))],check=True)
    tests=json.loads((proof/"results.json").read_text());assert all(x["passed"] for x in tests)
    meta=json.loads((fresh/"manifest.json").read_text())
    licenses=[x for x in meta["files"] if x.get("path","").startswith("licenses/")]
    required={"licenses/BlackEngine-LICENSE.txt","licenses/Alembic-LICENSE.txt","licenses/Imath-LICENSE.md",
        "licenses/Alembic-source-provenance.md","licenses/libjpeg-turbo/LICENSE.md","licenses/libjpeg-turbo/README.ijg",
        "licenses/ufbx-LICENSE.txt","licenses/warehouse-attribution.txt"}
    assert required<={x["path"] for x in licenses}
    assert {"licenses/THIRD_PARTY_NOTICES.md", "third-party-native.cdx.json"} <= {x["path"] for x in meta["files"]}
    assert (fresh/"third-party-native.cdx.json").read_bytes() == (ROOT/"third-party-native.cdx.json").read_bytes()

    receipt={"archive_sha256":sha(archive),"bytes":archive.stat().st_size,"checks":len(tests),"assets":meta["assets"],
             "manifest_entries":len(meta["files"]),"license_entries":len(licenses)}
    (base/"receipt.json").write_text(json.dumps(receipt,indent=2,sort_keys=True)+"\n",encoding="utf-8")
    print("BATCH8 FRESH PACKAGE PASS",a.platform,len(tests),len(meta["assets"]),flush=True)
if __name__=="__main__":main()
