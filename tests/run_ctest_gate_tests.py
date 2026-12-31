#!/usr/bin/env python3
"""Regression tests for the CI gate's discovery and completion receipts."""
import sys
import re
from pathlib import Path
import unittest
import tempfile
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
        for suite, count in (("windows-cpu", 94), ("portable-core", 32),
                             ("sanitizer-cpu", 24)):
            self.assertEqual(len(gate.names_of(gate.SUITES[suite])), count)
        for name in ("windows-cpu", "portable-core", "sanitizer-cpu"):
            suite = gate.SUITES[name]
            self.assertTrue({"black_echo_wav", "black_mesh_hzb", "frame_arena", "camera", "scene",
                             "material_asset", "black_horizon_rgbe", "black_mesh_simplification",
                             "black_mesh_page_residency", "black_mesh_page_reader", "black_mesh_cooperative_reader",
                             "black_mesh_transform", "black_horizon_lighting_cloud_optimization"}.issubset(suite))
        self.assertTrue({"renderer_runtime_capability_cpu", "rhi_capabilities",
                         "material_asset", "black_mesh_page_reader", "scene",
                         "black_horizon_rgbe"}.issubset(gate.SUITES["windows-cpu"]))

    def test_exact_bvg_cpu_scope(self):
        names = gate.names_of(gate.SUITES["bvg-cpu"])
        self.assertEqual(len(names), 28)
        self.assertIn("black_bvg_frustum", names)
        self.assertIn("black_bvg_surface_transport", names)
        self.assertIn("black_visual_guardian_cpu", names)
        self.assertTrue(all(name.endswith("_cpu") or name in {
            "black_bvg_frustum", "black_bvg_surface_transport",
            "black_visual_guardian_standalone"} for name in names))

    def test_shared_bvg_registrations(self):
        root = Path(__file__).resolve().parents[1]
        module = (root / "cmake" / "BlackBvgCpuTests.cmake").read_text(encoding="utf-8")
        names = {name for name, script in re.findall(
            r"(?m)^    black_bvg_cpu_python_test\((\w+) (\w+\.py)\)$", module)}
        names.update(re.findall(r"(?m)^add_test\(NAME (black_bvg_\w+) COMMAND", module))
        self.assertEqual(names, set(gate.SUITES["bvg-cpu"]))
        for file in ("CMakeLists.txt", "cmake/PortableResearch.cmake"):
            self.assertIn("include(cmake/BlackBvgCpuTests.cmake)",
                          (root / file).read_text(encoding="utf-8"))
        self.assertIn("find_package(Python3 REQUIRED COMPONENTS Interpreter)", module)

    def test_software_qualification_wiring(self):
        root = Path(__file__).resolve().parents[1]
        workflow = (root / ".github" / "workflows" / "software-graphics.yml").read_text(encoding="utf-8")
        self.assertIn("VK_DRIVER_FILES=$icd", workflow)
        self.assertIn("driver: [lavapipe, swiftshader]", workflow)
        self.assertIn("vk_swiftshader_icd.json", workflow)
        self.assertIn("dpkg-query -L google-chrome-stable", workflow)
        self.assertIn("VK_PHYSICAL_DEVICE_TYPE_CPU", workflow)
        self.assertIn("110592 exact offsets", workflow)
        self.assertIn("Required software adapter identity not proven", workflow)
        for name in ("black_bvg_software_vulkan_prefix", "black_bvg_software_vulkan_scatter",
                     "black_bvg_software_vulkan_compact_scatter"):
            self.assertIn(name, workflow)
            self.assertIn("add_test(NAME " + name,
                          (root / "cmake" / "PortableResearch.cmake").read_text(encoding="utf-8"))
        self.assertIn("16416 pixel slots, 73728 histogram cursors", workflow)
        self.assertIn("Required software BVG receipt test set mismatch", workflow)
        self.assertIn('rhi_d3d12_warp_placed_buffers|rhi_d3d12_warp_ordered_teardown', workflow)
        self.assertIn("rhi_d3d12_cache_lifetime_tests --warp-ordered-teardown-only",
                      (root / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("renderer_h36b_cloud_edit_warp", workflow)
        self.assertIn("black_mesh_hzb_query_warp", workflow)
        self.assertIn("PASS: HZB query parity 7 exact visibility/mip results", workflow)
        self.assertIn("Page skin batch submission: 5 pages, 2 fences", workflow)
        self.assertIn("add_test(NAME black_mesh_hzb_query_warp COMMAND black_mesh_hzb_gpu_tests d3d12)",
                      (root / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("renderer_h36b_weather_live_tests d3d12 cloudedit warp",
                      (root / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("rhi_d3d12_tests --warp-placed-buffers-only",
                      (root / "CMakeLists.txt").read_text(encoding="utf-8"))

    def test_workflow_wiring(self):
        root = Path(__file__).resolve().parents[1]
        for workflow, command in (
            ("windows-build.yml", "python tools/run_ctest_gate.py --build-dir build --suite windows-cpu"),
            ("linux-research.yml", "run: python3 tools/run_ctest_gate.py --build-dir build-cpu --suite portable-core"),
            ("cpu-sanitizers.yml", "python3 tools/run_ctest_gate.py --build-dir build-cpu-sanitize --suite sanitizer-cpu"),
            ("bvg-cpu.yml", "run: python tools/run_ctest_gate.py --build-dir build-bvg --config Release --suite bvg-cpu"),
        ):
            lines = (root / ".github" / "workflows" / workflow).read_text(encoding="utf-8").splitlines()
            self.assertTrue(any(line.strip().startswith(command + " --receipt ")
                                for line in lines), workflow)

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
        # Keep the production CPU graph unique; the cooperative test deliberately
        # recompiles the reader and streaming consumer with an alternative ABI.
        production, marker, simulation = module.partition(
            "add_executable(black_mesh_cooperative_reader_tests")
        self.assertTrue(marker)
        paths = re.findall(r"engine/black_mesh_[a-z_]+\.cpp", production)
        self.assertEqual(len(paths), 18)
        self.assertEqual(len(set(paths)), 18)
        self.assertEqual(re.findall(r"engine/black_mesh_[a-z_]+\.cpp", simulation),
                         ["engine/black_mesh_page_reader.cpp",
                          "engine/black_mesh_streaming_runtime.cpp"])
        self.assertIn("BLACK_PLATFORM_WASM BLACK_PAGE_READER_COOPERATIVE_SIMULATION", simulation)
        self.assertIn("add_test(NAME black_mesh_cooperative_reader COMMAND black_mesh_cooperative_reader_tests)",
                      simulation)
        self.assertNotIn("black_mesh_gpu_page_cache.cpp", module)
        self.assertNotIn("black_mesh_hzb_gpu.cpp", module)
        for path in paths:
            self.assertTrue((root / path).is_file(), path)

    def test_fresh_receipt_preserved_without_overwrite(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, destination = root / "junit.xml", root / "evidence" / "receipt.xml"
            source.write_bytes(b"<testsuite failures='1'/>")
            gate.preserve_receipt(source, destination)
            self.assertEqual(source.read_bytes(), destination.read_bytes())
            source.write_bytes(b"<testsuite failures='0'/>")
            with self.assertRaises(FileExistsError):
                gate.preserve_receipt(source, destination)
            self.assertEqual(destination.read_bytes(), b"<testsuite failures='1'/>")

    def test_bvg_inner_unittest_receipt(self):
        names = set(gate.SUITES["bvg-cpu"]) - {"black_bvg_frustum", "black_bvg_surface_transport"}
        self.assertEqual(set(gate.BVG_PYTHON_METHOD_COUNTS), names)
        self.assertEqual(sum(gate.BVG_PYTHON_METHOD_COUNTS.values()), 140)
        name = "black_bvg_far_receiver_cpu"
        root = receipt([(name, "run")])
        ET.SubElement(root[0], "system-out").text = "Ran 3 tests in 0.123s\n\nOK\n"
        gate.check_junit([name], root)
        for report in ("Ran 2 tests in 0.1s\nOK", "Ran 3 tests in 0.1s\nOK (skipped=1)", "OK", ""):
            with self.subTest(report=report), self.assertRaises(ValueError):
                root[0].find("system-out").text = report
                gate.check_junit([name], root)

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
