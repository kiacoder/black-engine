"""Composition and confinement gate for the actual USD bridge executable."""
from pathlib import Path
import hashlib
import shutil
import sys
import tempfile
import unittest
import zipfile
import subprocess
import argparse
import json

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
sys.path.insert(0,str(ROOT/"tests"))
import usd_import_bridge as bridge
from usd_import_bridge_tests import poses,bounds
from pxr import Sdf

FIX=ROOT/"tests/assets/interchange_usd/composition"
INSPECTOR=None

class TestComposition(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
        self.fixture=self.root/"source"
        shutil.copytree(FIX,self.fixture)
    def tearDown(self):
        self.temp.cleanup()
    def run_cli(self,src,dst):
        return subprocess.run([sys.executable,str(ROOT/"tools/usd_import_bridge.py"),str(src),"--output",str(dst)],
                              text=True,capture_output=True,timeout=30)
    def test_composed_local_and_package_native(self):
        layer=Sdf.Layer.FindOrOpen(str(self.fixture/"composed.usda"))
        for ext in (".usd",".usdc"):
            self.assertTrue(layer.Export(str(self.fixture/("composed"+ext))))
        hashes=set()
        for ext in (".usd",".usda",".usdc",".usdz"):
            with self.subTest(ext=ext):
                out=self.root/("out"+ext)
                p=self.run_cli(self.fixture/("composed"+ext),out)
                self.assertEqual(p.returncode,0,p.stdout+p.stderr)
                m=json.loads((out/"manifest.json").read_text())
                self.assertEqual(len(m["layer_dependencies"]),3)
                for rec in m["layer_dependencies"]:
                    if ext!=".usdz":
                        expected=(self.fixture/rec["file"]).read_bytes()
                    else:
                        with zipfile.ZipFile(self.fixture/"composed.usdz") as z:
                            expected=z.read(rec["file"])
                    self.assertEqual(hashlib.sha256(expected).hexdigest(),rec["sha256"])
                    self.assertEqual(len(expected),rec["bytes"])
                frame=out/m["frames"][0]["file"]
                hashes.add(m["frames"][0]["sha256"])
                decoded=poses(frame)
                self.assertEqual(set(decoded),{"/Root/Copy"})
                self.assertEqual(bounds(decoded["/Root/Copy"]["POSITION"]),((10.,0.,0.),(12.,0.,2.)))
                if INSPECTOR:
                    q=subprocess.run([str(INSPECTOR),"--parts",str(frame)],text=True,capture_output=True,timeout=30)
                    self.assertEqual(q.returncode,0,q.stderr+q.stdout)
                    self.assertIn("Parts: 1",q.stdout)
                    self.assertIn("Total vertices: 3",q.stdout)
                    self.assertIn("Total triangles: 1",q.stdout)
        self.assertEqual(len(hashes),1)
    def test_local_path_escape_and_missing_dependency(self):
        source=self.fixture/"composed.usda"
        original=source.read_text()
        for i,path in enumerate(("../outside.usda","/root/elsewhere.usda","C:/other.usda",
                                "https://example.invalid/elsewhere.usda","\\\\server/share/elsewhere.usda",
                                "missing.usda","./CON.usda","./base.usda:stream")):
            with self.subTest(path=path):
                source.write_text(original.replace("./base.usda",path))
                dst=self.root/("bad"+str(i))
                with self.assertRaises(bridge.BridgeError):
                    bridge.import_asset(source,dst)
                self.assertFalse(dst.exists())
    def test_graph_cycle_and_depth(self):
        src=self.fixture/"composed.usda"
        original=src.read_text()
        src.write_text(original.replace("./base.usda","./composed.usda"))
        with self.assertRaisesRegex(bridge.BridgeError,"cyclic"):
            bridge.import_asset(src,self.root/"cycle")
        src.write_text(original.replace("./base.usda","./layer0.usda"))
        for i in range(10):
            (self.fixture/f"layer{i}.usda").write_text(f'#usda 1.0\n( subLayers = [@./layer{i+1}.usda@] )\n')
        with self.assertRaisesRegex(bridge.BridgeError,"depth"):
            bridge.import_asset(src,self.root/"deep")
        self.assertFalse((self.root/"deep").exists())
    def test_inactive_variant_dependency_and_unselected_variant(self):
        source=self.fixture/"base.usda"
        original=source.read_text()
        source.write_text(original.replace('over "Copy"','over "Copy" ( prepend references = @../forbidden.usda@</Model> )',1))
        with self.assertRaises(bridge.BridgeError):
            bridge.import_asset(self.fixture/"composed.usda",self.root/"variantdep")
        self.assertFalse((self.root/"variantdep").exists())
        source.write_text(original.replace('string size = "small"','string size = "invalid"'))
        root=self.fixture/"composed.usda"
        root.write_text(root.read_text().replace('string size = "large"','string size = "absent"'))
        with self.assertRaisesRegex(bridge.BridgeError,"variant"):
            bridge.import_asset(root,self.root/"variant")
    def test_missing_reference_target(self):
        base=self.fixture/"base.usda"
        base.write_text(base.read_text().replace("</Model>","</Nonexistent>"))
        with self.assertRaisesRegex(bridge.BridgeError,"composition errors"):
            bridge.import_asset(self.fixture/"composed.usda",self.root/"target")
    def test_preview_surface_explicit_defaults_and_coverage(self):
        base=(ROOT/"tests/assets/interchange_usd/stage_static.usda").read_text()
        # Explicit float32 default, new opacityMode token, and distinct modes.
        marker="float inputs:metallic = 0.25"
        self.assertIn(marker,base)
        inputs={
            "presence": 'token inputs:opacityMode = "presence"\nfloat inputs:opacity = 0.4',
            "mask": 'token inputs:opacityMode = "transparent"\nfloat inputs:opacity = 0.4\nfloat inputs:opacityThreshold = 0.5',
            "opaque": 'token inputs:opacityMode = "transparent"',
        }
        for mode,body in inputs.items():
            src=self.fixture/(mode+".usda")
            src.write_text(base.replace(marker,marker+"\nfloat inputs:clearcoatRoughness = 0.01\n"+body))
            dst=self.root/mode
            status=self.run_cli(src,dst)
            self.assertEqual(status.returncode,0,status.stdout+status.stderr)
            frame=dst/"frame-000000.glb"
            decoded=poses(frame)
            mat=decoded["/World/Concave"]["material"]
            self.assertEqual(mat.get("alphaMode","OPAQUE"),{"presence":"BLEND","mask":"MASK","opaque":"OPAQUE"}[mode])
            self.assertAlmostEqual(mat["pbrMetallicRoughness"]["baseColorFactor"][3],1 if mode=="opaque" else .4)
            if mode=="mask":
                self.assertAlmostEqual(mat["alphaCutoff"],.5)
            if INSPECTOR:
                q=subprocess.run([str(INSPECTOR),"--parts",str(frame)],text=True,capture_output=True,timeout=30)
                self.assertEqual(q.returncode,0,q.stderr+q.stdout)
                self.assertIn("Parts: 3",q.stdout)
        src=self.fixture/"unsupported.usda"
        src.write_text(base.replace(marker,marker+'\nfloat inputs:opacity = 0.4'))
        with self.assertRaisesRegex(bridge.BridgeError,"physical transparent"):
            bridge.import_asset(src,self.root/"unsupported")
    def test_bad_archive_guards(self):
        src=self.fixture/"bad.usdz"
        # Malformed archive that a generic ZIP library accepts but USDZ may not.
        data=(self.fixture/"composed.usda").read_bytes()
        with zipfile.ZipFile(src,"w",compression=zipfile.ZIP_STORED) as z:
            z.writestr("root.usda",data)
        with self.assertRaisesRegex(bridge.BridgeError,"alignment"):
            bridge.import_asset(src,self.root/"misaligned")
        self.assertFalse((self.root/"misaligned").exists())

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("--inspector",type=Path)
    args,remaining=p.parse_known_args()
    INSPECTOR=args.inspector
    unittest.main(argv=[sys.argv[0],*remaining])
