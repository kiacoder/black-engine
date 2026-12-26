#!/usr/bin/env python3
"""Regression tests for the CI gate's discovery and completion receipts."""
import sys
import re
from pathlib import Path
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import run_ctest_gate as gate


def receipt(cases, **fields):
    attrs = dict(tests=str(len(cases)), failures="0", disabled="0", skipped="0")
    attrs.update(fields)
    root = ET.Element("testsuite", attrs)
    for name, status in cases:
        ET.SubElement(root, "testcase", name=name, status=status)
    return root


class GateTests(unittest.TestCase):
    def test_reviewed_required_coverage(self):
        for suite, count in (("windows-cpu", 80), ("portable-core", 27),
                             ("sanitizer-cpu", 19)):
            self.assertEqual(len(gate.names_of(gate.SUITES[suite])), count)
        for suite in gate.SUITES.values():
            self.assertTrue({"black_mesh_hzb", "frame_arena", "camera", "scene",
                             "material_asset", "black_horizon_rgbe", "black_mesh_simplification",
                             "black_mesh_page_residency", "black_mesh_page_reader"}.issubset(suite))
        self.assertTrue({"renderer_runtime_capability_cpu", "rhi_capabilities",
                         "material_asset", "black_mesh_page_reader", "scene",
                         "black_horizon_rgbe"}.issubset(gate.SUITES["windows-cpu"]))

    def test_workflow_wiring(self):
        root = Path(__file__).resolve().parents[1]
        for workflow, command in (
            ("windows-build.yml", "python tools/run_ctest_gate.py --build-dir build --suite windows-cpu"),
            ("linux-research.yml", "run: python3 tools/run_ctest_gate.py --build-dir build-cpu --suite portable-core"),
            ("cpu-sanitizers.yml", "python3 tools/run_ctest_gate.py --build-dir build-cpu-sanitize --suite sanitizer-cpu"),
        ):
            lines = (root / ".github" / "workflows" / workflow).read_text(encoding="utf-8").splitlines()
            self.assertIn(command, [line.strip() for line in lines])

    def test_canonical_cpu_source_wiring(self):
        root = Path(__file__).resolve().parents[1]
        native = (root / "CMakeLists.txt").read_text(encoding="utf-8")
        portable = (root / "cmake" / "PortableResearch.cmake").read_text(encoding="utf-8")
        source_list = (root / "cmake" / "BlackHorizonCpuSources.cmake").read_text(encoding="utf-8")
        self.assertIn("include(cmake/BlackHorizonCpuSources.cmake)", native)
        self.assertIn("add_library(black_horizon STATIC ${BLACK_HORIZON_CPU_SOURCES})", native)
        self.assertIn("black_cpu_library(black_horizon ${BLACK_HORIZON_CPU_SOURCES})", portable)
        paths = [line.strip() for line in source_list.splitlines()
                 if line.strip().startswith("engine/")]
        self.assertEqual(len(paths), 13)
        self.assertEqual(len(set(paths)), len(paths))
        for path in paths:
            self.assertTrue((root / path).is_file(), path)

    def test_shared_mesh_cpu_graph(self):
        root = Path(__file__).resolve().parents[1]
        native = (root / "CMakeLists.txt").read_text(encoding="utf-8")
        portable = (root / "cmake" / "PortableResearch.cmake").read_text(encoding="utf-8")
        module = (root / "cmake" / "BlackMeshCpuTargets.cmake").read_text(encoding="utf-8")
        for build in (native, portable):
            self.assertIn("include(cmake/BlackMeshCpuTargets.cmake)", build)
        paths = re.findall(r"engine/black_mesh_[a-z_]+\.cpp", module)
        self.assertEqual(len(paths), 18)
        self.assertEqual(len(set(paths)), 18)
        self.assertNotIn("black_mesh_gpu_page_cache.cpp", module)
        self.assertNotIn("black_mesh_hzb_gpu.cpp", module)
        for path in paths:
            self.assertTrue((root / path).is_file(), path)

    def test_exact_discovery(self):
        gate.check_discovery(["a", "b"], {"tests": [
            {"name": "b", "command": ["b"]}, {"name": "a", "command": ["a"]}]})

    def test_missing_duplicate_unexpected(self):
        for names in (["a"], ["a", "a"], ["a", "c"], ["a", "b", "c"]):
            with self.subTest(names=names), self.assertRaises(ValueError):
                gate.require_exact(["a", "b"], names, "fixture")

    def test_disabled_missing_command(self):
        for test in ({"name": "a", "command": ["a"],
                      "properties": [{"name": "DISABLED", "value": True}]},
                     {"name": "a"}):
            with self.assertRaises(ValueError):
                gate.check_discovery(["a"], {"tests": [test]})

    def test_exact_receipt(self):
        gate.check_junit(["a", "b"], receipt([("a", "run"), ("b", "run")]))

    def test_skipped_disabled_failed_count(self):
        for field in ("skipped", "disabled", "failures", "tests"):
            with self.subTest(field=field), self.assertRaises(ValueError):
                gate.check_junit(["a"], receipt([("a", "run")], **{field: "2"}))

    def test_notrun_and_child_markers(self):
        with self.assertRaises(ValueError):
            gate.check_junit(["a"], receipt([("a", "notrun")]))
        for marker in ("failure", "error", "skipped"):
            root = receipt([("a", "run")])
            ET.SubElement(root[0], marker)
            with self.assertRaises(ValueError):
                gate.check_junit(["a"], root)

    def test_receipt_missing_and_duplicate(self):
        for cases in ([], [("a", "run"), ("a", "run")], [("b", "run")]):
            with self.assertRaises(ValueError):
                gate.check_junit(["a"], receipt(cases))

    def test_names_are_literal_unique(self):
        for names in ([], [""], ["a.*"], ["a", "a"], ["a|b"]):
            with self.assertRaises(ValueError):
                gate.names_of(names)
        self.assertEqual(gate.names_of(["a", "b"]), ["a", "b"])


if __name__ == "__main__":
    unittest.main()
