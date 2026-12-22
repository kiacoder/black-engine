"""Acceptance tests for bounded SDK subprocess and atomic parent publication."""
from pathlib import Path
import copy
import hashlib
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import usd_import_bridge as trusted
import usd_worker_supervisor as worker

FIX=ROOT/"tests/assets/interchange_usd"
SCRIPT=ROOT/"tools/usd_import_bridge.py"

class SupervisorTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.root=Path(self.temp.name)
    def tearDown(self):
        self.temp.cleanup()
    def cli(self,src,dst,*args):
        return subprocess.run([sys.executable,str(SCRIPT),str(src),"--output",str(dst),*args],
                            capture_output=True,text=True,timeout=90)
    def no_private_leak(self):
        self.assertFalse(list(self.root.glob(".black-usd-worker-*")))
    def test_exact_output_parity_and_publication(self):
        for src,options in ((FIX/"stage_animated.usdz",("--all-samples",)),
                            (FIX/"composition/composed.usda",())):
            with self.subTest(src=src):
                a=self.root/("direct-"+src.stem);b=self.root/("bounded-"+src.stem)
                expected=trusted.import_asset(src,a,all_samples=bool(options))
                result=self.cli(src,b,*options)
                self.assertEqual(result.returncode,0,result.stdout+result.stderr)
                actual=json.loads((b/"manifest.json").read_text())
                self.assertEqual(expected,actual)
                self.assertEqual({p.name:p.read_bytes() for p in a.iterdir()},
                                 {p.name:p.read_bytes() for p in b.iterdir()})
        self.no_private_leak()
    def test_actual_sdk_timeout_and_recovery(self):
        src=FIX/"stage_animated.usdz";dst=self.root/"timeout"
        result=self.cli(src,dst,"--all-samples","--worker-timeout","0.01")
        self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertIn("timed out",result.stderr)
        self.assertFalse(dst.exists());self.no_private_leak()
        result=self.cli(src,dst,"--all-samples")
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        self.no_private_leak()
    def test_actual_malformed_usdc_and_usda_no_publish(self):
        for name,data in (
            ("broken.usdc",(FIX/"stage_static.usdc").read_bytes()[:24]),
            ("broken.usda",b'#usda 1.0\ndef Mesh "Bad" {\n float3[] points = [not_a_value]'),
            ("badTopology.usda",(FIX/"stage_static.usda").read_bytes().replace(b"faceVertexIndices = [0, 1, 2, 3, 4]",b"faceVertexIndices = [0, 1, 2, 3, 999999]")),
        ):
            with self.subTest(name=name):
                src=self.root/name;src.write_bytes(data)
                out=self.root/(name+"-out")
                result=self.cli(src,out)
                self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
                self.assertFalse(out.exists());self.no_private_leak()
    def test_actual_sdk_artifact_budget(self):
        # Repeated valid triangles produce a >1 MiB GLB without large source
        # input, heavy GPU work or corrupt parser behavior.
        src=self.root/"budget.usda"
        faces=15000
        src.write_text('#usda 1.0\ndef Mesh "Many" {\n'
            'uniform token subdivisionScheme = "none"\n'
            'point3f[] points = [(0,0,0),(1,0,0),(0,1,0)]\n'
            'int[] faceVertexCounts = ['+','.join(['3']*faces)+']\n'
            'int[] faceVertexIndices = ['+','.join(['0,1,2']*faces)+']\n}\n')
        dst=self.root/"artifact"
        result=self.cli(src,dst,"--worker-artifact-mib","1")
        self.assertNotEqual(result.returncode,0,result.stdout+result.stderr)
        self.assertIn("byte budget exceeded",result.stderr)
        self.assertFalse(dst.exists());self.no_private_leak()
    def test_worker_parent_rejects_tampered_output(self):
        source=FIX/"stage_static.usda";out=self.root/"direct"
        meta=trusted.import_asset(source,out)
        identity=worker.bounded_identity(source,worker.MAX_SNAPSHOT)
        self.assertEqual(worker.validate_output(out,source,identity,worker.MAX_ARTIFACT),meta)
        original=(out/"manifest.json").read_bytes()
        for change in (
            lambda m:m["frames"][0].update(file="../escape.glb"),
            lambda m:m["frames"][0].update(sha256="0"*64),
            lambda m:m["frames"][0].update(bytes=1),
            lambda m:m.update(source_sha256="0"*64),
            lambda m:m["layer_dependencies"][0].update(file="../escape.usda"),
            lambda m:m["layer_dependencies"][0].update(sha256="0"*64),
        ):
            broken=copy.deepcopy(meta);change(broken);(out/"manifest.json").write_text(json.dumps(broken))
            with self.assertRaises(worker.WorkerError):worker.validate_output(out,source,identity,worker.MAX_ARTIFACT)
        (out/"manifest.json").write_bytes(original)
        (out/"unverified.txt").write_text("extra")
        with self.assertRaises(worker.WorkerError):worker.validate_output(out,source,identity,worker.MAX_ARTIFACT)
        (out/"unverified.txt").unlink()
        frame=out/"frame-000000.glb";data=frame.read_bytes()
        frame.write_bytes(data[:-1]+bytes([data[-1]^3]))
        with self.assertRaises(worker.WorkerError):worker.validate_output(out,source,identity,worker.MAX_ARTIFACT)
    def fake_worker(self,code,**budget):
        path=self.root/"fake.py"
        path.write_text("import sys,time\nassert sys.stdin.buffer.read(1)==b'1'\n"+code)
        defaults={"timeout":4.,"memory":256*1024*1024,"log_limit":1024}
        defaults.update(budget)
        return worker.bounded_run([sys.executable,str(path)],env=worker.worker_env(self.root),cwd=self.root,**defaults)
    def test_bound_diagnostic_output_and_memory(self):
        with self.assertRaisesRegex(worker.WorkerError,"output limit"):
            self.fake_worker("sys.stdout.write('x'*65536);sys.stdout.flush()\ntime.sleep(1)")
        result=self.fake_worker("x=bytearray(256*1024*1024)",memory=64*1024*1024)
        self.assertNotEqual(result.returncode,0,"memory-heavy worker escaped memory limit")
        result=self.fake_worker("print('recover')")
        self.assertEqual(result.returncode,0,result.stderr)
        self.assertEqual(result.stdout.strip(),"recover")
    def test_cancel_kills_worker_and_recovers(self):
        marker=self.root/"late-marker"
        child=f"time.sleep(.4)\nopen({str(marker)!r},'w').write('late')"
        with patch.object(worker,"_poll_sleep",side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                self.fake_worker(child)
        time.sleep(.6)
        self.assertFalse(marker.exists(),"cancelled child still running")
        self.assertEqual(self.fake_worker("print('ok')").returncode,0)
    def test_no_replace_atomic_publication(self):
        a=self.root/"source";b=self.root/"existing"
        a.mkdir();b.mkdir();(a/"file").write_text("new")
        with self.assertRaises(worker.WorkerError):worker.publish_no_replace(a,b)
        self.assertTrue(a.exists());self.assertEqual(list(b.iterdir()),[])
    def test_strict_profile_is_never_silent_fallback(self):
        src=FIX/"stage_animated.usdz";out=self.root/"strict"
        result=self.cli(src,out,"--all-samples","--strict-isolation")
        if sys.platform=="win32":
            self.assertNotEqual(result.returncode,0)
            self.assertIn("strict",result.stderr.lower())
            self.assertFalse(out.exists())
        else:
            if result.returncode!=0:
                if os.environ.get("BLACK_TEST_REQUIRE_STRICT")=="1":
                    self.fail("strict qualification required: "+result.stderr)
                # Any unavailable host must explicitly deny, never silently
                # publish an ordinary worker output.
                self.assertIn("strict",result.stderr.lower())
                self.assertFalse(out.exists())
            else:
                direct=self.root/"strict-oracle"
                trusted.import_asset(src,direct,all_samples=True)
                self.assertEqual({p.name:p.read_bytes() for p in out.iterdir()},
                                 {p.name:p.read_bytes() for p in direct.iterdir()})
                textured=FIX/"textures/stage_textured.usdz"
                strict_texture=self.root/"strict-texture"
                direct_texture=self.root/"direct-texture"
                converted=self.cli(textured,strict_texture,"--strict-isolation")
                self.assertEqual(converted.returncode,0,converted.stdout+converted.stderr)
                trusted.import_asset(textured,direct_texture)
                self.assertEqual({p.name:p.read_bytes() for p in strict_texture.iterdir()},
                                 {p.name:p.read_bytes() for p in direct_texture.iterdir()})
                strict_bad=self.root/"strict-bad.usdc"
                strict_bad.write_bytes((FIX/"stage_static.usdc").read_bytes()[:24])
                rejected=self.cli(strict_bad,self.root/"strict-bad-out","--strict-isolation")
                self.assertNotEqual(rejected.returncode,0)
                self.assertFalse((self.root/"strict-bad-out").exists())
                stopped=self.cli(src,self.root/"strict-timeout","--all-samples","--strict-isolation","--worker-timeout","0.01")
                self.assertNotEqual(stopped.returncode,0)
                self.assertIn("timed out",stopped.stderr.lower())
                self.assertFalse((self.root/"strict-timeout").exists())
                bare=self.root/"bare"
                denied=self.cli(FIX/"composition/composed.usda",bare,"--strict-isolation")
                self.assertNotEqual(denied.returncode,0,denied.stdout+denied.stderr)
                self.assertFalse(bare.exists())
        self.no_private_leak()

if __name__=="__main__":
    unittest.main()
