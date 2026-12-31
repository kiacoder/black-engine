#!/usr/bin/env python3
"""Run a named CPU CTest gate and require evidence of every requested pass."""
from __future__ import annotations

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


# Reviewed required CPU coverage; additions/removals are deliberate review changes.
SUITES = {
    "windows-cpu": (
        "black_echo", "black_echo_wav", "black_echo_wasapi_contract", "black_math", "black_math_bounds", "geometry_cache", "character_cook",
        "character_editor_session", "frame_graph", "black_mesh_lod_selection", "black_horizon_shadow_pages",
        "black_horizon_weather_foundation", "rhi_d3d12_shard_invalid", "rhi_vulkan_shard_invalid", "crash_diagnostics",
        "black_horizon_gi_reference", "asset_parser_negative", "gltf_import", "gltf_motion_import",
        "gltf_skin_import", "gltf_skin8_import", "gltf_morph_import", "animation_runtime",
        "skin_scale_benchmark_smoke", "asset_inspect_locomotion", "skin_playback", "jpeg_image",
        "mesh_obj_import", "obj_mtl_import", "fbx_import", "fbx_motion_import",
        "fbx_skin_import", "fbx_skin_fidelity", "interchange_corpus", "asset_inspect_skin8",
        "asset_inspect_fbx_fidelity", "black_mesh_clusters", "black_mesh_simplification", "bsx_asset",
        "asset_import_interchange", "asset_scene_acceptance", "asset_inspect_obj", "asset_inspect_parts",
        "asset_inspect_materials", "asset_inspect_motion", "asset_inspect_gltf_motion", "asset_inspect_gltf_skin",
        "asset_inspect_fbx_skin", "asset_inspect_gltf_skin_frame", "asset_inspect_unsupported", "png_image",
        "geometry_validation", "horizon_baked_sky_contract", "baked_sky_editor", "camera",
        "mesh_ownership", "black_horizon_atmosphere", "black_horizon_weather_composition", "black_horizon_weather_graph",
        "black_horizon_environment_asset", "material_asset", "black_horizon_rgbe", "black_horizon_normal",
        "scene", "black_mesh_page_reader", "black_mesh_cooperative_reader", "black_mesh_hzb", "frame_arena",
        "black_mesh_culling", "black_mesh_shader_parity", "black_mesh_lod_runtime", "rhi_capabilities", "renderer_runtime_capability_cpu",
        "black_horizon_clustered_lighting", "black_horizon_textured_pbr", "black_horizon_gi_scene",
        "black_mesh_geometric_error", "black_mesh_parent_representation", "black_mesh_lod_hierarchy",
        "black_mesh_lod_transition", "black_mesh_recursive_spatial_lod", "black_mesh_spatial_lod",
        "black_mesh_gpu_lod", "black_mesh_hierarchy", "black_mesh_page_residency",
        "black_horizon_lighting_cloud_optimization", "black_mesh_transform",
        "scene_editor_viewport_math", "scene_editor_gizmo", "scene_editor_object_tags",
        "scene_editor_object_tags_integration", "renderer_shadow_caster_identity",
        "process_diagnostics", "project_horizon_grounding",
    ),
    "portable-core": (
        "black_echo", "black_echo_wav", "black_mesh_hzb", "frame_arena", "frame_graph", "rhi_selection",
        "surface_selection", "camera", "mesh_ownership", "scene",
        "material_asset", "black_horizon_rgbe", "black_horizon_normal", "black_horizon_clustered_lighting",
        "black_horizon_textured_pbr", "black_horizon_gi_scene",
        "black_mesh_simplification", "black_mesh_geometric_error", "black_mesh_parent_representation",
        "black_mesh_lod_hierarchy", "black_mesh_lod_transition", "black_mesh_recursive_spatial_lod",
        "black_mesh_spatial_lod", "black_mesh_lod_runtime", "black_mesh_gpu_lod",
        "black_mesh_hierarchy", "black_mesh_culling", "black_mesh_page_residency", "black_mesh_page_reader", "black_mesh_cooperative_reader",
        "black_horizon_lighting_cloud_optimization", "black_mesh_transform",
    ),
    "bvg-cpu": (
        "black_bvg_frustum", "black_bvg_surface_transport",
        "black_bvg_far_receiver_cpu", "black_bvg_traversal_telemetry_cpu",
        "black_bvg_reflection_workload_cpu", "black_bvg_queue_workload_cpu",
        "black_bvg_queue_classify_cpu", "black_bvg_fallback_refinement_cpu",
        "black_bvg_holdout_view_cpu", "black_bvg_triangle_warp_cpu", "black_bvg_triangle_gi_cpu",
        "black_bvg_oriented_grid_cpu", "black_bvg_expanded_oriented_cpu", "black_bvg_oriented_charts_cpu",
        "black_bvg_chart_delta_cpu", "black_bvg_chart_refinement_cpu", "black_bvg_local_tap_cpu",
        "black_bvg_contact_attribution_cpu", "black_bvg_raster_plane_cpu", "black_bvg_sun_tap_cpu",
        "black_visual_guardian_standalone", "black_bvg_lighting_cpu", "black_bvg_lfx_attribution_cpu",
        "black_bvg_shadow_subpixel_cpu", "black_bvg_geometry_vector_cpu", "black_bvg_frame_budget_cpu",
        "black_bvg_planar_empty_cpu", "black_visual_guardian_cpu",
    ),
    "sanitizer-cpu": (
        "black_echo", "black_echo_wav", "asset_parser_negative", "png_image", "jpeg_image", "gltf_import",
        "fbx_import", "obj_mtl_import", "black_math", "geometry_validation",
        "bsx_asset", "black_mesh_hzb", "frame_arena", "camera",
        "scene", "material_asset", "black_horizon_rgbe",
        "black_mesh_lod_selection", "black_mesh_simplification", "black_mesh_page_residency", "black_mesh_page_reader", "black_mesh_cooperative_reader",
        "black_horizon_lighting_cloud_optimization", "black_mesh_transform",
    ),
}

# Recorded direct-script unittest counts for the synthetic BVG CPU suite.
# CTest can report success when an inner unittest script skipped cases; this
# independently rejects missing or silently skipped Python methods.
BVG_PYTHON_METHOD_COUNTS = {
    "black_bvg_far_receiver_cpu": 3, "black_bvg_traversal_telemetry_cpu": 4,
    "black_bvg_reflection_workload_cpu": 6, "black_bvg_queue_workload_cpu": 4,
    "black_bvg_queue_classify_cpu": 4, "black_bvg_fallback_refinement_cpu": 2,
    "black_bvg_holdout_view_cpu": 3, "black_bvg_triangle_warp_cpu": 3,
    "black_bvg_triangle_gi_cpu": 3, "black_bvg_oriented_grid_cpu": 3,
    "black_bvg_expanded_oriented_cpu": 2, "black_bvg_oriented_charts_cpu": 2,
    "black_bvg_chart_delta_cpu": 2, "black_bvg_chart_refinement_cpu": 5,
    "black_bvg_local_tap_cpu": 4, "black_bvg_contact_attribution_cpu": 2,
    "black_bvg_raster_plane_cpu": 3, "black_bvg_sun_tap_cpu": 5,
    "black_visual_guardian_standalone": 22, "black_bvg_lighting_cpu": 11,
    "black_bvg_lfx_attribution_cpu": 4, "black_bvg_shadow_subpixel_cpu": 4,
    "black_bvg_geometry_vector_cpu": 8, "black_bvg_frame_budget_cpu": 7,
    "black_bvg_planar_empty_cpu": 6, "black_visual_guardian_cpu": 18,
}


def names_of(values):
    names = list(values)
    if not names or any(not re.fullmatch(r"[A-Za-z0-9_]+", n) for n in names):
        raise ValueError("gate requires nonempty, literal CTest names")
    if len(set(names)) != len(names):
        raise ValueError("duplicate requested test name")
    return names


def require_exact(expected, actual, phase):
    wanted, found = Counter(expected), Counter(actual)
    if wanted != found:
        raise ValueError(f"{phase}: missing={list((wanted-found).elements())}, "
                         f"unexpected/duplicate={list((found-wanted).elements())}")


def check_discovery(expected, report):
    tests = report["tests"]
    require_exact(expected, [t["name"] for t in tests], "CTest discovery")
    for test in tests:
        properties = {p["name"]: p["value"] for p in test.get("properties", [])}
        if properties.get("DISABLED") or not test.get("command"):
            raise ValueError(f"disabled or missing executable: {test['name']}")


def check_junit(expected, root):
    if root.tag != "testsuite":
        raise ValueError("expected CTest testsuite receipt")
    cases = root.findall("testcase")
    require_exact(expected, [c.attrib["name"] for c in cases], "CTest receipt")
    if int(root.attrib["tests"]) != len(expected):
        raise ValueError("CTest receipt count mismatch")
    for field in ("failures", "disabled", "skipped"):
        if int(root.attrib[field]) != 0:
            raise ValueError(f"CTest receipt reports {field}={root.attrib[field]}")
    for case in cases:
        if case.get("status") != "run" or any(
            case.find(tag) is not None for tag in ("failure", "error", "skipped")
        ):
            raise ValueError(f"test did not pass: {case.attrib['name']}")
        expected_methods = BVG_PYTHON_METHOD_COUNTS.get(case.attrib["name"])
        if expected_methods is not None:
            output = (case.findtext("system-out") or "") + "\n" + (case.findtext("system-err") or "")
            methods = re.findall(r"Ran (\d+) tests? in [0-9.]+s", output)
            if (methods != [str(expected_methods)] or not re.search(r"(?m)^OK\s*$", output)
                    or re.search(r"skipped=|expected failures=|unexpected successes=", output)):
                raise ValueError(f"BVG inner unittest receipt mismatch: {case.attrib['name']} "
                                 f"required {expected_methods} Python methods, got {methods}")


def preserve_receipt(source, destination):
    """Keep only a fresh receipt, including one from a failing test run."""
    if destination is None or not source.is_file():
        return
    destination.parent.mkdir(parents=True, exist_ok=True)
    with source.open("rb") as original, destination.open("xb") as target:
        shutil.copyfileobj(original, target)


def job_summary(suite, count, passed):
    path = os.environ.get("GITHUB_STEP_SUMMARY")
    if not path:
        return
    with Path(path).open("a", encoding="utf-8") as summary:
        status = "PASS" if passed else "FAIL / NOT VERIFIED"
        summary.write(f"### CPU gate: {suite}\n\n"
                      f"Required tests: **{count}**  |  Result: **{status}**\n\n")
        if passed:
            summary.write("Exact discovery and fresh CTest receipt verified; no skips, "
                          "disabled tests or omissions. Not physical GPU qualification.\n\n")
            if suite == "bvg-cpu":
                summary.write(f"**{sum(BVG_PYTHON_METHOD_COUNTS.values())} inner BVG Python unittest methods verified.**\n\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--config")
    parser.add_argument("--ctest", default="ctest")
    parser.add_argument("--receipt", type=Path, help="Save a fresh JUnit receipt (including failures) at a new path")
    selection = parser.add_mutually_exclusive_group(required=True)
    selection.add_argument("--suite", choices=sorted(SUITES))
    selection.add_argument("--names", help="Pipe-separated literal names for local checks")
    args = parser.parse_args(argv)
    names = []
    summary_name = args.suite or "selected"
    try:
        if args.receipt is not None and args.receipt.exists():
            raise ValueError("receipt output already exists; choose a fresh path")
        names = names_of(SUITES[args.suite] if args.suite else args.names.split("|"))
        base = [args.ctest, "--test-dir", str(args.build_dir.resolve())]
        if args.config:
            base += ["-C", args.config]
        base += ["-R", "^(" + "|".join(names) + ")$"]
        discovery = subprocess.run(
            base + ["--show-only=json-v1"], check=True,
            capture_output=True, text=True, timeout=60,
        )
        check_discovery(names, json.loads(discovery.stdout))
        print(f"Discovered all {len(names)} required CPU tests.", flush=True)
        with tempfile.TemporaryDirectory(prefix="black-ctest-receipt-") as tmp:
            receipt = Path(tmp) / "results.xml"
            # unittest reports its exact count at the end of the output.
            # CTest's default passed-output limit can cut off that receipt.
            # Keep a bounded tail of BVG fixture output; never infer a pass
            # from an absent report.
            output_limit = (["--test-output-size-passed", "131072",
                             "--test-output-size-failed", "131072",
                             "--test-output-truncation", "head"]
                            if any(name in BVG_PYTHON_METHOD_COUNTS for name in names) else [])
            try:
                result = subprocess.run(
                    base + ["--output-on-failure", "--timeout", "90",
                            "--no-tests=error", "--parallel", "1",
                            "--output-junit", str(receipt)] + output_limit,
                    timeout=900,
                )
            finally:
                preserve_receipt(receipt, args.receipt)
            if result.returncode:
                raise ValueError(f"CTest exited {result.returncode}")
            check_junit(names, ET.parse(receipt).getroot())
        print(f"Verified {len(names)}/{len(names)} required tests; no skips or omissions.")
        python_methods = sum(BVG_PYTHON_METHOD_COUNTS.get(name, 0) for name in names)
        if python_methods:
            print(f"Verified {python_methods}/{python_methods} required inner BVG Python unittest methods.")
        job_summary(summary_name, len(names), True)
        return 0
    except (ValueError, KeyError, TypeError, OSError, ET.ParseError,
            subprocess.SubprocessError) as exc:
        print(f"CPU test gate failed: {exc}", file=sys.stderr)
        job_summary(summary_name, len(names), False)
        return 1


if __name__ == "__main__":
    sys.exit(main())
