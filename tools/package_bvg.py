"""Create a portable BVG source distribution. No external downloads."""
import argparse,hashlib,json,zipfile
from cli_diagnostics import parse_cli, report_error
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
MODULES=["cli_diagnostics.py","bvg.py","black_visual_guardian.py","run_visual_guardian.py","visual_guardian_station04.json","visual_guardian_advanced.py","visual_guardian_report.py","test_visual_guardian.py","test_bvg_standalone.py","bvg_oracle.py","bvg_lab.py","bvg_xray.py","bvg_experiments.py","bvg_asset_audit.py","bvg_diagnose.py","bvg_native_motion.py","bvg_bisect.py","bvg_native_oracle.py","bvg_native_lab.py","bvg_lighting.py","test_bvg_lighting.py","bvg_shadow_geometry.py","verify_bvg_readback_pair.py","verify_bvg_sun_atlas.py","bvg_shadow_bias_audit.py","verify_bvg_mesh_chart.py","bvg_far_receiver_audit.py","test_bvg_far_receiver_audit.py","bvg_sun_tap_oracle.py","test_bvg_sun_tap_oracle.py","bvg_raster_plane_audit.py","test_bvg_raster_plane_audit.py","bvg_contact_attribution.py","test_bvg_contact_attribution.py","bvg_local_tap_oracle.py","test_bvg_local_tap_oracle.py","bvg_local_contact_replay.py","bvg_gi_contact_chart_audit.py","bvg_refine_surface_charts.py","test_bvg_chart_refinement.py","bvg_bake_filtered_probes.py","bvg_bake_surface_transport.py","bvg_chart_delta_audit.py","test_bvg_chart_delta_audit.py","bvg_oriented_gi.py","bvg_gi_transition_audit.py","test_bvg_oriented_gi.py","bvg_pack_oriented_charts.py","bvg_oriented_chart_audit.py","test_bvg_oriented_charts.py","bvg_expand_oriented_charts.py","bvg_expanded_oriented_audit.py","test_bvg_expanded_oriented.py","bvg_oriented_grid_audit.py","bvg_dark_ridge_witness.py","test_bvg_oriented_grid.py","bvg_pack_triangle_gi.py","bvg_triangle_gi_audit.py","test_bvg_triangle_gi.py","bvg_adaptive_triangle_gi.py","bvg_triangle_warp_experiment.py","bvg_pack_warped_triangle_gi.py","bvg_sharp_boundary_witness.py","bvg_sharp_boundary_reference.py","test_bvg_triangle_warp.py","bvg_holdout_view.py","bvg_holdout_surface_rank.py","test_bvg_holdout_view.py","pack_gi_world_candidates.py","bvg_pack_fallback_refinement.py","bvg_fallback_refinement_oracle.py","bvg_fallback_shell_audit.py","test_bvg_fallback_refinement.py","bvg_traversal_telemetry.py","test_bvg_traversal_telemetry.py","bvg_pack_sentinel_cache.py","bvg_sentinel_cache_oracle.py","bvg_select_sentinel_cache.py"]
def package(out, json_output=False):
    out=Path(out);out.parent.mkdir(parents=True,exist_ok=True)
    files={f"tools/{n}":(ROOT/"tools"/n).read_bytes() for n in MODULES}
    files["bvg.cmd"]=(ROOT/"bvg.cmd").read_bytes()
    for name in ("requirements.txt","requirements-gi.txt"):
        files[name]=(ROOT/"tools"/name).read_bytes()
    files["README.md"]=(ROOT/"docs/BLACK_VISUAL_GUARDIAN_STANDALONE.md").read_bytes()
    for name in ("LICENSE","LICENSE.md","LICENSE.txt"):
        if (ROOT/name).is_file():files[name]=(ROOT/name).read_bytes();break
    files["SHA256.json"]=json.dumps({k:hashlib.sha256(v).hexdigest() for k,v in files.items()},indent=2).encode()
    with zipfile.ZipFile(out,"x",compression=zipfile.ZIP_DEFLATED) as z:
        for name,data in sorted(files.items()):z.writestr(name,data)
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None
    result={"path":str(out),"files":len(files),"bytes":out.stat().st_size}
    if json_output:
        print(json.dumps(result))
    else:
        print(out,len(files),"files",out.stat().st_size,"bytes")
    return result
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--output",required=True)
    p.add_argument("--json",action="store_true",help="emit one JSON result")
    a=parse_cli(p,"BVG-package")
    try:
        package(a.output,a.json)
    except (OSError,ValueError,RuntimeError,zipfile.BadZipFile) as exc:
        report_error("BVG-package","package failed",exc)
        raise SystemExit(1)
