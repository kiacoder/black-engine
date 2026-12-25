"""Offline shader lock regression: drift, receipts and reviewed coverage."""
import copy
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"/"shaders"))
import check_shader_sync as sync

class ShaderSyncInventoryTests(unittest.TestCase):
    def test_exact_fingerprint_gate_detects_source_binary_and_inventory_changes(self):
        old={"shader.frag":"source-hash","shader.spv":"binary-hash"}
        sync.compare_fingerprints(old,dict(old))
        for name in old:
            changed=dict(old)
            changed[name]="different"
            with self.assertRaisesRegex(ValueError,"changed: "+name):
                sync.compare_fingerprints(old,changed)
        with self.assertRaisesRegex(ValueError,"missing: shader.spv"):
            sync.compare_fingerprints(old,{"shader.frag":"source-hash"})
        with self.assertRaisesRegex(ValueError,"new: extra.frag"):
            sync.compare_fingerprints(old,{**old,"extra.frag":"new"})

    def test_receipt_only_changes_are_not_automatically_requalified(self):
        generators={"tools/compile_example.py":{"scope":"compiler","result":"pass",
                    "reads":["sample.frag","legacy.hlsl"],"checked":["sample.spv"]},
                    "tools/compile_dxbc.py":{"scope":"archive_integrity_only","result":"pass",
                    "reads":["archive.zip"],"checked":[]}}
        direct={"verified.h":{"source":"verified.frag","result":"compiler_exact"},
                "legacy.h":{"source":"legacy.hlsl","result":"source_receipt_only_no_dxc_compilation"}}
        covered=sync.reviewed_coverage(generators,direct)
        self.assertIn("sample.frag",covered)
        self.assertIn("sample.spv",covered)
        self.assertIn("verified.frag",covered)
        self.assertNotIn("legacy.hlsl",covered)
        self.assertNotIn("legacy.h",covered)
        self.assertNotIn("archive.zip",covered)
        self.assertEqual(sync.source_fnv64("sample\r\ntext\r\n"),sync.source_fnv64("sample\ntext"))

    def test_refresh_rejects_new_fallback_source_and_lost_compiler_coverage(self):
        record={"d3d12Archive":{"fallbackSourceSha256":{"known":"old"}},
                "generators":{"compile.py":{"scope":"compiler","checked":["shader.spv"],"reads":["shader.frag"]}},
                "directChecks":{"legacy.spv":{"result":"compiler_exact"}}}
        results=copy.deepcopy(record["generators"])
        direct=copy.deepcopy(record["directChecks"])
        old=copy.deepcopy(record["d3d12Archive"])
        sync.validate_refresh_scope(record,results,direct,old)
        with self.assertRaisesRegex(ValueError,"changed D3D12"):
            sync.validate_refresh_scope(record,results,direct,{"fallbackSourceSha256":{"known":"changed"}})
        results["compile.py"]["checked"]=[]
        with self.assertRaisesRegex(ValueError,"coverage was lost"):
            sync.validate_refresh_scope(record,results,direct,old)

    def test_trace_runner_rejects_non_check_arguments(self):
        spec={"tools/compile_example.py":{"args":["--check"],"scope":"compiler"}}
        with patch.object(sync,"compiler_tools",return_value=("glslc","spirv-val")),patch.object(sync,"generator_specs",return_value=spec):
            with self.assertRaisesRegex(ValueError,"non-read-only"):
                sync.trace_one("tools/compile_example.py",["--write"])

    def test_real_inventory_and_missing_coverage(self):
        record=json.loads(sync.MANIFEST.read_text(encoding="utf-8"))
        files,modules,qualified=sync.compare_record(record)
        self.assertGreater(files,600)
        self.assertEqual(modules,qualified)
        changed=copy.deepcopy(record)
        key=next(iter(changed["modules"]))
        changed["modules"][key]["binarySha256"]="0"*64
        with self.assertRaisesRegex(ValueError,"mapping/identity"):
            sync.compare_record(changed)

if __name__=="__main__":
    unittest.main()
