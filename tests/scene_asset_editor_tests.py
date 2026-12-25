#!/usr/bin/env python3
"""Synthetic registry transaction regressions; real converters tested separately."""
from pathlib import Path
import copy
import hashlib
import io
from contextlib import redirect_stdout, redirect_stderr
import json
import os
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
import scene_asset_editor as editor

def identity(data):
    return {"bytes":len(data),"sha256":hashlib.sha256(data).hexdigest()}

class Transactions(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix="scene-editor-unit-")
        self.addCleanup(self.temp.cleanup)
        base=Path(self.temp.name).resolve()
        self.project=base/"project";self.project.mkdir()
        self.store=base/"library"
        self.registry=editor.Registry(self.store,"scene")
        self.src=self.project/"scene.blend";self.src.write_bytes(b"source A")
        self.recipe={"format":"blend","trust":"trusted-local","mode":"static",
                     "allow_compressed":False,"time":None,"all_samples":False}
        self.options=SimpleNamespace(trusted_local_project=True,force=False)
        self.tool_identity={"binary:fixture":identity(b"tool v1")}
        self.calls=0
        self.tools=patch.object(editor,"tool_fingerprints",side_effect=lambda *a,**k:self.tool_identity)
        self.tools.start();self.addCleanup(self.tools.stop)
        self.converter=patch.object(editor,"convert",side_effect=self.convert)
        self.converter.start();self.addCleanup(self.converter.stop)

    def convert(self,root,source,recipe,options,stage,operation,initial):
        self.calls+=1
        data=editor.project_path(root,source).read_bytes()
        candidate=stage/("candidate"+editor.SUFFIX[recipe["format"]])
        candidate.write_bytes(b"synthetic cooked bytes: "+data)
        return candidate,editor.identity(candidate,editor.MAX_OBJECT),editor.source_dependencies(
            root,source,initial),{"route":"synthetic-test-only"}

    def transaction(self,reimport=False):
        return self.registry.transact(self.project,self.src.name,self.recipe,self.options,reimport)

    def test_import_unchanged_reimport_rollback_and_overlay(self):
        first=self.transaction()
        self.assertEqual(self.calls,1)
        self.assertEqual(first["status"],"imported")
        self.assertEqual(first["overlay_fingerprint"],first["cooked_sha256"])
        path1=Path(first["path"]);overlay1=Path(first["overlay_path"])
        overlay1.write_bytes(b"old overlay retained")
        self.assertEqual(self.transaction(True)["status"],"unchanged")
        self.assertEqual(self.calls,1)
        self.src.write_bytes(b"source B")
        before=self.registry.read()
        self.assertEqual(editor.stale_reasons(self.project,before,editor.active(before)),["changed:scene.blend"])
        second=self.transaction(True)
        self.assertEqual(first["asset_id"],second["asset_id"])
        self.assertNotEqual(first["revision"],second["revision"])
        self.assertNotEqual(first["cooked_sha256"],second["cooked_sha256"])
        self.assertNotEqual(first["overlay_path"],second["overlay_path"])
        self.assertEqual(path1.read_bytes(),b"synthetic cooked bytes: source A")
        self.assertEqual(Path(second["path"]).read_bytes(),b"synthetic cooked bytes: source B")
        self.assertEqual(self.registry.rollback(first["revision"])["overlay_path"],str(overlay1))
        self.assertEqual(overlay1.read_bytes(),b"old overlay retained")
        self.assertEqual(self.src.read_bytes(),b"source B")
        third=self.transaction(True)
        self.assertEqual(third["revision"],second["revision"])
        self.assertEqual(len(self.registry.read()["revisions"]),2)
        self.assertEqual(third["generation"],4)

    def test_tool_change_invalidates_even_if_payload_unchanged(self):
        first=self.transaction()
        self.tool_identity={"binary:fixture":identity(b"tool v2")}
        r=self.registry.read()
        self.assertEqual(editor.stale_reasons(self.project,r,editor.active(r),self.tool_identity),
                         ["tool-changed:binary:fixture"])
        second=self.transaction(True)
        self.assertEqual(first["cooked_sha256"],second["cooked_sha256"])
        self.assertEqual(first["overlay_path"],second["overlay_path"])
        self.assertNotEqual(first["revision"],second["revision"])

    def test_dependency_invalidation_and_failure(self):
        self.src=self.project/"scene.usda";self.src.write_bytes(b"# synthetic source")
        self.recipe["format"]="usd"
        depdir=self.project/"nested";depdir.mkdir()
        texture=depdir/"pixels.png";texture.write_bytes(b"image A")
        def usd(root,source,recipe,options,stage,operation,initial):
            copied=editor.identity(texture,editor.MAX_SOURCE)
            manifest={"layer_dependencies":[{"file":"scene.usda",**initial},
                                             {"file":"nested/pixels.png",**copied}]}
            candidate=stage/"candidate.bgcache";candidate.write_bytes(b"cooked:"+texture.read_bytes())
            return candidate,editor.identity(candidate,editor.MAX_OBJECT),editor.source_dependencies(
                root,source,initial,manifest),{"route":"test-usd"}
        self.converter.stop()
        with patch.object(editor,"convert",side_effect=usd):
            first=self.transaction()
            texture.write_bytes(b"image B")
            record=self.registry.read()
            self.assertEqual(editor.stale_reasons(self.project,record,editor.active(record)),
                             ["changed:nested/pixels.png"])
            second=self.transaction(True)
            self.assertEqual(first["asset_id"],second["asset_id"])
            self.assertNotEqual(first["revision"],second["revision"])
            record=self.registry.read()
            texture.unlink()
            self.assertEqual(editor.stale_reasons(self.project,record,editor.active(record)),
                             ["missing-or-unsafe:nested/pixels.png"])
            before=self.registry.record.read_bytes()
            with self.assertRaises(OSError):
                self.transaction(True)
            self.assertEqual(self.registry.record.read_bytes(),before)
            self.assertEqual(self.registry.resolution(record)["path"],second["path"])

    def test_corrupted_existing_payload_refused_and_rollback(self):
        first=self.transaction()
        self.src.write_bytes(b"source B")
        second=self.transaction(True)
        Path(second["path"]).write_bytes(b"corrupt")
        with self.assertRaises(editor.Refused):self.registry.resolution(self.registry.read())
        self.assertEqual(self.registry.rollback(first["revision"])["path"],first["path"])
        saved=self.registry.record.read_bytes()
        with self.assertRaises(editor.Refused):self.registry.rollback(second["revision"])
        self.assertEqual(self.registry.record.read_bytes(),saved)

    def test_cancel_before_publication(self):
        first=self.transaction()
        self.src.write_bytes(b"source B")
        saved=self.registry.record.read_bytes()
        def cancelled(*a,**k):
            output=self.convert(*a,**k)
            receipt=editor.cancel(self.registry.base)
            self.assertEqual(receipt["status"],"cancel-requested")
            return output
        self.converter.stop()
        with patch.object(editor,"convert",side_effect=cancelled):
            with self.assertRaises(editor.Cancelled):self.transaction(True)
        self.assertEqual(self.registry.record.read_bytes(),saved)
        self.assertEqual(Path(first["path"]).read_bytes(),b"synthetic cooked bytes: source A")
        self.assertFalse((self.registry.base/"operation.json").exists())
        self.assertFalse(list(self.registry.base.glob("cancel-*")))

    def test_dependency_change_during_conversion(self):
        first=self.transaction()
        self.src.write_bytes(b"source B")
        saved=self.registry.record.read_bytes()
        def raced(*a,**k):
            output=self.convert(*a,**k)
            self.src.write_bytes(b"source C")
            return output
        self.converter.stop()
        with patch.object(editor,"convert",side_effect=raced):
            with self.assertRaises(editor.Refused):self.transaction(True)
        self.assertEqual(self.registry.record.read_bytes(),saved)
        self.assertEqual(Path(first["path"]).read_bytes(),b"synthetic cooked bytes: source A")

    def test_converter_failure_preserves_cooked_object_and_record(self):
        first=self.transaction()
        self.src.write_bytes(b"source B")
        saved=self.registry.record.read_bytes()
        self.converter.stop()
        with patch.object(editor,"convert",side_effect=editor.Refused("bad converter")):
            with self.assertRaises(editor.Refused):self.transaction(True)
        self.assertEqual(self.registry.record.read_bytes(),saved)
        self.assertEqual(Path(first["path"]).read_bytes(),b"synthetic cooked bytes: source A")
        self.assertFalse(list(self.registry.base.glob(".scene-import-*")))

    def test_metadata_commit_failure_recoverable(self):
        first=self.transaction()
        self.src.write_bytes(b"source B")
        previous=self.registry.record.read_bytes()
        original=os.replace
        def fail(src,dst):
            if Path(dst)==self.registry.record:raise OSError("test interrupted metadata publication")
            return original(src,dst)
        with patch.object(editor.os,"replace",side_effect=fail):
            with self.assertRaises(OSError):self.transaction(True)
        self.assertEqual(previous,self.registry.record.read_bytes())
        self.assertEqual(Path(first["path"]).read_bytes(),b"synthetic cooked bytes: source A")
        recovered=self.transaction(True)
        self.assertEqual(recovered["asset_id"],first["asset_id"])
        self.assertEqual(Path(recovered["path"]).read_bytes(),b"synthetic cooked bytes: source B")

    def test_record_tampering_refused(self):
        self.transaction()
        record=self.registry.read()
        record["revisions"][0]["cooked"]["sha256"]="0"*64
        self.registry.record.write_bytes(editor.canonical(record))
        with self.assertRaises(editor.Refused):self.registry.read()

    def test_explicit_trust_and_portable_paths(self):
        self.options.trusted_local_project=False
        with self.assertRaises(editor.Refused):self.transaction()
        for p in ("../escape","a/../b","C:/asset.usd","x\\y","a//b","CON.blend","a."):
            with self.subTest(p=p):
                with self.assertRaises(editor.Refused):editor.relative(p)
        with self.assertRaises(editor.Refused):editor.Registry(self.store,"con")

    def test_hardlink_rejected_and_separate_project(self):
        linked=self.project/"linked.blend"
        os.link(self.src,linked)
        try:
            with self.assertRaises(editor.Refused):self.transaction()
        finally:
            linked.unlink()
        local=editor.Registry(self.project/"bad-store","wrong")
        with self.assertRaises(editor.Refused):
            local.transact(self.project,self.src.name,self.recipe,self.options)

    def test_writer_lock_across_process(self):
        # No process takeover, no stale lock file after release.
        tools=Path(editor.__file__).parent
        code=("import sys;from pathlib import Path;sys.path.insert(0,sys.argv[1]);"
              "from scene_asset_editor import lock; "
              "exec('with lock(Path(sys.argv[2])):\\n print(\\\"acquired\\\")')")
        with editor.lock(self.registry.writer):
            denied=subprocess.run([sys.executable,"-c",code,str(tools),str(self.registry.writer)],
                                  capture_output=True,text=True,timeout=10)
        self.assertNotEqual(denied.returncode,0,denied.stdout+denied.stderr)
        self.assertIn("busy",denied.stderr)
        allowed=subprocess.run([sys.executable,"-c",code,str(tools),str(self.registry.writer)],
                               capture_output=True,text=True,timeout=10)
        self.assertEqual(allowed.returncode,0,allowed.stderr)

class CliProtocol(unittest.TestCase):
    def invoke(self, error=None, verbose=False):
        stdout,stderr=io.StringIO(),io.StringIO()
        argv=(["--verbose"] if verbose else [])+["--store","unused","history","scene"]
        with patch.object(editor,"Registry") as registry:
            registry.return_value.read.return_value={"status":"ok","asset":"scene"}
            if error is not None:
                registry.return_value.read.side_effect=error
            with redirect_stdout(stdout),redirect_stderr(stderr):
                rc=editor.main(argv)
        return rc,json.loads(stdout.getvalue()),stderr.getvalue()

    def test_json_and_success(self):
        rc,result,diagnostics=self.invoke()
        self.assertEqual(rc,0)
        self.assertEqual(result,{"status":"ok","asset":"scene"})
        self.assertEqual(diagnostics,"")
        rc,result,diagnostics=self.invoke(verbose=True)
        self.assertEqual(rc,0)
        self.assertIn("DEBUG scene-asset-editor: command=history",diagnostics)

    def test_refusal_and_cancel_protocol(self):
        rc,result,diagnostics=self.invoke(editor.Refused("fixture refusal"))
        self.assertEqual((rc,result),(2,{"status":"refused","message":"fixture refusal"}))
        self.assertIn("ERROR scene-asset-editor",diagnostics)
        rc,result,diagnostics=self.invoke(editor.Cancelled("fixture cancellation"))
        self.assertEqual((rc,result),(3,{"status":"cancelled","message":"fixture cancellation"}))
        self.assertIn("INFO scene-asset-editor",diagnostics)

    def test_usage_error(self):
        with redirect_stderr(io.StringIO()),self.assertRaises(SystemExit) as exc:
            editor.main([])
        self.assertEqual(exc.exception.code,2)

if __name__=="__main__":
    unittest.main(verbosity=2)
