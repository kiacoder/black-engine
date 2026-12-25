"""CPU-only synthetic Project Horizon package and path closure tests."""
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import package_horizon_preview as p

EXE = os.environ.get("BLACK_HORIZON_TEST_EXE")


def make_glb(obj=None):
    raw=json.dumps(obj or {"asset":{"version":"2.0"}}).encode("ascii")
    raw+=b" "*((-len(raw))%4)
    return struct.pack("<4sIIII",b"glTF",2,20+len(raw),len(raw),0x4e4f534a)+raw


def scene(names):
    rows=[f"{name} 0 0 0 1 1 0" for name in names+names[:47]]
    return ("HORIZON_SCENE_V3 151\n0 0 0 1 0 0 70 .12 105 28 20 clear\n"+
            "\n".join(rows)+"\n0\n").encode("ascii")


class HorizonPackageTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
        self.names=[f"architecture/test/mesh_{i}.glb" for i in range(104)]
        self.scene=scene(self.names)
        for name in self.names:
            self.write(p.WORLD+name,make_glb())
        self.write(p.SCENE,self.scene)
        self.write(p.SKY[0],b"BLACK_BAKED_SKY_V1\natlas project-horizon-cumulus.png\n")
        self.write(p.SKY[1],b"\x89PNG\r\n\x1a\n"+struct.pack(">I4sII",13,b"IHDR",3072,4096)+b"\x08\x06\0\0\0")
        for path in p.NOTICES.values():self.write(path,b"fixture notice\n")
        self.write("black_engine.exe",b"MZsynthetic-not-runnable")
    def tearDown(self):
        self.temp.cleanup()
    def write(self,name,data):
        path=self.root/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
    def test_strict_scene_and_resource_bounds(self):
        self.assertEqual(len(p.inspect(self.root)),107)
        bad=self.scene.replace(b"architecture/test/mesh_0.glb",b"../outside.glb")
        with self.assertRaises(ValueError):p.parse_scene(bad)
        bad=self.scene.replace(b"architecture/test/mesh_0.glb",b"architecture/test/CON.glb")
        with self.assertRaises(ValueError):p.parse_scene(bad)
        raw=make_glb({"asset":{"version":"2.0"},"images":[{"uri":"https://example.invalid/asset.png"}]})
        with self.assertRaises(ValueError):p.check_glb(io.BytesIO(raw),len(raw))
        (self.root/p.WORLD/self.names[0]).unlink()
        with self.assertRaises(OSError):p.inspect(self.root)
    def test_round_trip_exact_membership_and_hashes(self):
        out=self.root/"candidate.zip"
        identity={"base_commit":"a"*40,"tracked_diff_sha256":"b"*64,"tracked_dirty":True,"distribution_scope":"local-only"}
        with patch.object(p,"provenance",return_value=identity):
            result=p.package(self.root,self.root/"black_engine.exe",out)
        self.assertEqual(result["assets"],104)
        self.assertEqual(result,p.verify(out))
        with self.assertRaises(ValueError):p.package(self.root,self.root/"black_engine.exe",out)
        # Recomputed ZIP CRC isn't enough to pass per-member inventory.
        tampered=self.root/"tampered.zip"
        with zipfile.ZipFile(out) as src,zipfile.ZipFile(tampered,"w") as dst:
            for n in src.namelist():
                dst.writestr(n,b"MZother" if n==p.EXE else src.read(n))
        with self.assertRaises(ValueError):p.verify(tampered)
        with zipfile.ZipFile(tampered,"a") as z:z.writestr("../outside",b"no")
        with self.assertRaises(ValueError):p.verify(tampered)
    @unittest.skipUnless(EXE,"native CPU resolver only when explicit executable supplied")
    def test_native_resolver_no_graphics(self):
        env=os.environ.copy()
        env["BLACK_ENGINE_HORIZON_ROOT"]=str(self.root)
        env.pop("BLACK_HORIZON_PLAYABLE_REMASTER",None)
        r=subprocess.run([EXE,"--verify-horizon-assets"],env=env,cwd=self.root,timeout=30)
        self.assertEqual(r.returncode,0)
        self.assertFalse((self.root/"project_horizon_boot.log").exists())
        (self.root/p.WORLD/self.names[0]).unlink()
        r=subprocess.run([EXE,"--verify-horizon-assets"],env=env,cwd=self.root,timeout=30)
        self.assertNotEqual(r.returncode,0)


if __name__=="__main__":
    unittest.main()
