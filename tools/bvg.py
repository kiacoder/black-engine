"""Black Visual Guardian unified standalone developer CLI.
All CPU lab commands run without a GPU, network, or AI. Native capture requires
the Black Engine executable and assets. Exit 0=pass/result, 1=failed gate,
2=invalid/incomplete command. Outputs are never silently overwritten.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import numpy as np
from bvg_oracle import scene,save
from bvg_lab import experiment,fuzz
from bvg_xray import inspect
from bvg_asset_audit import audit
from bvg_diagnose import diagnose
from bvg_bisect import bisect
from bvg_native_lab import native_lab
from bvg_native_oracle import evaluate as native_oracle
from bvg_experiments import native_pair,sweep,compare_reference,locate,frontier

TOOLS=Path(__file__).resolve().parent
ROOT=TOOLS.parent

def emit(data,output=None):
    raw=json.dumps(data,indent=2,allow_nan=False,default=lambda x:x.item() if isinstance(x,np.generic) else (_ for _ in ()).throw(TypeError(type(x))))
    if output:
        p=Path(output);p.parent.mkdir(parents=True,exist_ok=True)
        with p.open("x",encoding="utf-8") as f:f.write(raw+"\n")
    print(raw)
    return 0 if data.get("passed",True) else 1

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--version",action="version",version="Black Visual Guardian 4.0 experimental")
    sub=p.add_subparsers(dest="cmd",required=True)
    for name in ("check","capture","selftest"):
        q=sub.add_parser(name,help="delegate to "+name+" module",add_help=False)
        q.add_argument("args",nargs=argparse.REMAINDER)
    q=sub.add_parser("oracle",help="render an independent analytic reference")
    q.add_argument("--scene",type=Path);q.add_argument("--output",type=Path,required=True)
    q.add_argument("--width",type=int,default=96);q.add_argument("--height",type=int,default=64)
    q.add_argument("--spp",type=int,default=32);q.add_argument("--bounces",type=int,default=2);q.add_argument("--seed",type=int,default=1)
    q=sub.add_parser("lab",help="analytic metamorphic experiments")
    q.add_argument("--scene",type=Path);q.add_argument("--seed",type=int,default=1)
    q.add_argument("--mutation",choices=["nonlinear","translation","order"]);q.add_argument("--output",type=Path)
    q=sub.add_parser("fuzz",help="generate seeded analytic scenes and minimize failing cases")
    q.add_argument("--count",type=int,default=16);q.add_argument("--seed",type=int,default=100)
    q.add_argument("--mutation",choices=["nonlinear","translation","order"]);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("xray",help="trace a captured native pixel to buffer values and CPU geometry candidates")
    q.add_argument("capture",type=Path);q.add_argument("--resolution",choices=["720p","1080p"],required=True)
    q.add_argument("--x",type=int,required=True);q.add_argument("--y",type=int,required=True)
    q.add_argument("--root",type=Path);q.add_argument("--manifest",type=Path);q.add_argument("--output",type=Path)
    q=sub.add_parser("lighting-rays",help="independent sampled opaque mesh vs point-shadow atlas texel depth")
    q.add_argument("report",type=Path);q.add_argument("--root",type=Path,required=True);q.add_argument("--manifest",type=Path,required=True)
    q.add_argument("--samples",type=int,default=24);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("traversal-telemetry",help="validate diagnostic per-fragment GPU traversal counters")
    for key in ("reference","candidate","original"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("sentinel-cache-oracle",help="independent full BVH versus sentinel leaf cache (optional numba)")
    for key in ("source","packed"):q.add_argument(key,type=Path)
    q.add_argument("--seed",type=int,default=20261203);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("fallback-refinement-oracle",help="verify fine GI candidate lists at child corners and interior points")
    for key in ("source","packed"):q.add_argument(key,type=Path)
    q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("fallback-workload",help="reconstruct GI leaf-candidate workload")
    for key in ("capture","source","packed","charts","rect","tri"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--refinement",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("fallback-compare",help="same-binary fallback candidate identity and timing")
    for key in ("reference","candidate","original"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--mode",choices=["shell","fine","sentinel"],default="fine");q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("holdout-view",help="fixed alternate camera GI lookup and fallback ablation audit")
    for key in ("capture","control","field","charts","rect","tri"):q.add_argument(key,type=Path)
    q.add_argument("--view",choices=["side","close"],required=True);q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--profile",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("holdout-surface-rank",help="rank source-matched GI candidates (optional numba)")
    for key in ("capture","control","audit","field","root","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--limit",type=int,default=24);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("sharp-boundary-witness",help="localize introduced sharp boundaries to source geometry")
    for key in ("old","new","control","root","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("sharp-boundary-reference",help="compare source-matched sharp boundary witnesses to regional GI (optional numba)")
    for key in ("capture","witness","field"):q.add_argument(key,type=Path)
    q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("triangle-gi-audit",help="verify native triangle GI lattice interpolation and isolation")
    for key in ("base","candidate","control","oriented","charts","triangle"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--witness",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("oriented-grid-audit",help="verify spatial-mask selection and bit-identical native output")
    for key in ("base","candidate","field"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("dark-ridge-witness",help="localize new dark ridges to source geometry and GI witness triplets")
    for key in ("old","new","control","root","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("expanded-oriented-audit",help="verify expanded oriented native GI and sample receiver reference (optional numba)")
    for key in ("base","candidate","control","field","charts","old","new","root","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--samples-per-patch",type=int,default=4);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("oriented-chart-audit",help="verify native oriented GI and unchanged-region isolation")
    for key in ("base","candidate","control","field","charts","oriented"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--transition",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("chart-delta-audit",help="verify native chart-only HDR difference and isolation")
    for key in ("base","candidate","old","new"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("gi-transition-audit",help="source-oriented GI transition numerical replay (optional numba)")
    for key in ("capture","control","audit","field","charts","root","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--samples",type=int,choices=[64,128,256],default=256);q.add_argument("--delta-audit",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("gi-contact-chart-audit",help="compare baked chart interpolation with receiver-position probe integration (optional numba)")
    for key in ("capture","control","attribution","field","charts","manifest"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--samples",type=int,choices=[128,256],default=256);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("local-tap-oracle",help="sampled independent area-light shadow geometry and bias replay")
    q.add_argument("capture",type=Path);q.add_argument("attribution",type=Path)
    q.add_argument("--root",type=Path,required=True);q.add_argument("--manifest",type=Path,required=True)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--pairs",type=int,default=8);q.add_argument("--replay",type=Path);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("local-contact-replay",help="decompose direct contact contrast and target bias counterfactuals")
    q.add_argument("capture",type=Path);q.add_argument("control",type=Path);q.add_argument("attribution",type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("contact-attribution",help="matched GI-zero contact contrast attribution")
    for key in ("base","control","target","mask"):q.add_argument(key,type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("raster-plane-audit",help="verify native primitive depth gradients against source mesh normals")
    q.add_argument("capture",type=Path);q.add_argument("oracle",type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("sun-tap-oracle",help="independent opaque-mesh directional shadow tap audit")
    q.add_argument("base",type=Path);q.add_argument("audit",type=Path);q.add_argument("--candidate",type=Path,action="append",default=[])
    q.add_argument("--root",type=Path,required=True);q.add_argument("--manifest",type=Path,required=True)
    q.add_argument("--resolution",choices=["720p","1080p"],default="720p");q.add_argument("--connected-patch",action="store_true");q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("far-receiver-audit",help="sampled far-sun receiver-plane replay using mesh normals")
    q.add_argument("capture",type=Path);q.add_argument("prior",type=Path)
    q.add_argument("--root",type=Path,required=True);q.add_argument("--manifest",type=Path,required=True)
    q.add_argument("--resolution",choices=["720p","1080p"],default="720p");q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("diagnose",help="automatically locate representative failing pixels")
    q.add_argument("report",type=Path);q.add_argument("--root",type=Path);q.add_argument("--manifest",type=Path);q.add_argument("--max-checks",type=int,default=8);q.add_argument("--output",type=Path)
    q=sub.add_parser("assets",help="GLB triangle/UV metrics and AABB overlap candidates")
    q.add_argument("--root",type=Path,required=True);q.add_argument("--manifest",type=Path,required=True);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("pair",help="native GI/emission matched control test")
    q.add_argument("enabled",type=Path);q.add_argument("control_capture",type=Path)
    q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--control",choices=["gi-zero","emissive-zero"],required=True);q.add_argument("--output",type=Path)
    q=sub.add_parser("motion",help="analytic camera sweep and reprojection")
    q.add_argument("--steps",type=int,default=9);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("native-lab",help="generate and test native GLB scenes with controlled variants")
    q.add_argument("--engine-root",type=Path,default=ROOT);q.add_argument("--seed",type=int,default=1);q.add_argument("--contact",action="store_true");q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("native-oracle",help="independent FP64 direct BRDF and point atlas reference")
    q.add_argument("capture",type=Path);q.add_argument("--resolution",choices=["720p","1080p"],required=True);q.add_argument("--samples",type=int,default=150000);q.add_argument("--view",choices=["side","close"]);q.add_argument("--output",type=Path)
    q=sub.add_parser("reference",help="compare matched analytic HDR reference arrays")
    q.add_argument("expected",type=Path);q.add_argument("candidate",type=Path);q.add_argument("--output",type=Path)
    q=sub.add_parser("locate",help="locate first observed failure in an ordered report series")
    q.add_argument("--check",required=True);q.add_argument("reports",type=Path,nargs="+");q.add_argument("--output",type=Path)
    q=sub.add_parser("bisect",help="explicit trusted test command in disposable Git worktrees")
    q.add_argument("--repo",type=Path,required=True);q.add_argument("--good",required=True);q.add_argument("--bad",required=True);q.add_argument("--command-json",type=Path,required=True);q.add_argument("--timeout",type=int,default=120);q.add_argument("--output",type=Path,required=True)
    q=sub.add_parser("frontier",help="Pareto rank explicit measured candidate costs")
    q.add_argument("candidates",type=Path);q.add_argument("--output",type=Path)
    if len(sys.argv)>1 and sys.argv[1] in ("check","capture","selftest"):
        script={"check":"black_visual_guardian.py","capture":"run_visual_guardian.py","selftest":"test_visual_guardian.py"}[sys.argv[1]]
        rc=subprocess.run([sys.executable,str(TOOLS/script),*sys.argv[2:]]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_standalone.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_lighting.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_far_receiver_audit.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_sun_tap_oracle.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_raster_plane_audit.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_contact_attribution.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_local_tap_oracle.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_chart_refinement.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_chart_delta_audit.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_oriented_charts.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_expanded_oriented.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_oriented_grid.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_triangle_gi.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_triangle_warp.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_holdout_view.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_fallback_refinement.py")]).returncode
        if sys.argv[1]=="selftest" and rc==0:rc=subprocess.run([sys.executable,str(TOOLS/"test_bvg_traversal_telemetry.py")]).returncode
        return rc
    a=p.parse_args()
    try:
        if a.cmd=="oracle":
            s=json.loads(a.scene.read_text()) if a.scene else scene()
            r=save(s,a.output,a.width,a.height,a.spp,a.bounces,a.seed)
            return emit({"output":str(a.output),"pixels":a.width*a.height,"mean_stderr":float(r["stderr"].mean())})
        if a.cmd=="lab":
            s=json.loads(a.scene.read_text()) if a.scene else scene()
            r=experiment(s,a.seed,a.mutation)
            return emit({"scope":"analytic CPU model","checks":r,"passed":all(c["pass"] for c in r)},a.output)
        if a.cmd=="fuzz":
            r=fuzz(a.output,a.count,a.seed,a.mutation)
            return emit({"cases":len(r["cases"]),"checks":r["checks"],"failed_cases":r["failed_cases"],"passed":r["failed_cases"]==0,"output":str(a.output)})
        if a.cmd=="xray":
            if bool(a.root)!=bool(a.manifest):raise ValueError("root and manifest required together")
            return emit(inspect(a.capture,a.resolution,a.x,a.y,a.root,a.manifest),a.output)
        if a.cmd=="lighting-rays":
            from bvg_shadow_geometry import evaluate
            return emit(evaluate(a.report,a.root,a.manifest,a.samples),a.output)
        if a.cmd=="traversal-telemetry":
            from bvg_traversal_telemetry import evaluate
            return emit(evaluate(a.reference,a.candidate,a.original,a.resolution,a.output),None)
        if a.cmd=="sentinel-cache-oracle":
            from bvg_sentinel_cache_oracle import verify
            return emit(verify(a.source,a.packed,a.seed),a.output)
        if a.cmd=="fallback-refinement-oracle":
            from bvg_fallback_refinement_oracle import verify
            return emit(verify(a.source,a.packed),a.output)
        if a.cmd=="fallback-workload":
            from bvg_fallback_shell_audit import workload
            return emit(workload(a.capture,a.source,a.packed,a.charts,a.rect,a.tri,a.resolution,a.refinement),a.output)
        if a.cmd=="fallback-compare":
            from bvg_fallback_shell_audit import compare
            return emit(compare(a.reference,a.candidate,a.original,a.resolution,a.mode),a.output)
        if a.cmd=="holdout-view":
            from bvg_holdout_view import evaluate
            result=evaluate(a.capture,a.control,a.field,a.charts,a.rect,a.tri,a.view,a.resolution,a.output,a.profile)
            return emit(result,None)
        if a.cmd=="holdout-surface-rank":
            from bvg_holdout_surface_rank import evaluate
            return emit(evaluate(a.capture,a.control,a.audit,a.field,a.root,a.manifest,a.limit),a.output)
        if a.cmd=="sharp-boundary-witness":
            from bvg_sharp_boundary_witness import evaluate
            return emit(evaluate(a.old,a.new,a.control,a.root,a.manifest,a.resolution),a.output)
        if a.cmd=="sharp-boundary-reference":
            from bvg_sharp_boundary_reference import evaluate
            return emit(evaluate(a.capture,a.witness,a.field),a.output)
        if a.cmd=="triangle-gi-audit":
            from bvg_triangle_gi_audit import evaluate
            return emit(evaluate(a.base,a.candidate,a.control,a.oriented,a.charts,a.triangle,a.resolution,a.witness),a.output)
        if a.cmd=="oriented-grid-audit":
            from bvg_oriented_grid_audit import evaluate
            return emit(evaluate(a.base,a.candidate,a.field,a.resolution),a.output)
        if a.cmd=="dark-ridge-witness":
            from bvg_dark_ridge_witness import evaluate
            return emit(evaluate(a.old,a.new,a.control,a.root,a.manifest,a.resolution),a.output)
        if a.cmd=="expanded-oriented-audit":
            from bvg_expanded_oriented_audit import evaluate
            return emit(evaluate(a.base,a.candidate,a.control,a.field,a.charts,a.old,a.new,a.root,a.manifest,a.resolution,a.samples_per_patch),a.output)
        if a.cmd=="oriented-chart-audit":
            from bvg_oriented_chart_audit import evaluate
            return emit(evaluate(a.base,a.candidate,a.control,a.field,a.charts,a.oriented,a.resolution,a.transition),a.output)
        if a.cmd=="chart-delta-audit":
            from bvg_chart_delta_audit import evaluate
            return emit(evaluate(a.base,a.candidate,a.old,a.new,a.resolution),a.output)
        if a.cmd=="gi-transition-audit":
            from bvg_gi_transition_audit import evaluate
            return emit(evaluate(a.capture,a.control,a.audit,a.field,a.charts,a.root,a.manifest,a.resolution,a.samples,a.delta_audit),a.output)
        if a.cmd=="gi-contact-chart-audit":
            from bvg_gi_contact_chart_audit import evaluate
            return emit(evaluate(a.capture,a.control,a.attribution,a.field,a.charts,a.manifest,a.resolution,a.samples),a.output)
        if a.cmd=="local-tap-oracle":
            from bvg_local_tap_oracle import evaluate
            r=evaluate(a.capture,a.attribution,a.root,a.manifest,a.resolution,a.pairs,a.replay)
            v=r["variants"]["raster_metric"];r["passed"]=r["tap_counts"]["clear"]+r["tap_counts"]["blocked"]>0 and r["tap_counts"]["atlas_mismatch"]==0 and v["false_lit_taps"]==0 and v["false_shadow_taps"]==0
            return emit(r,a.output)
        if a.cmd=="local-contact-replay":
            from bvg_local_contact_replay import evaluate
            r=evaluate(a.capture,a.control,a.attribution,a.resolution);r["passed"]=r["unambiguous_pixels"]>0 and r["direct_oracle_mismatches"]==0
            return emit(r,a.output)
        if a.cmd=="contact-attribution":
            from bvg_contact_attribution import evaluate
            r=evaluate(a.base,a.control,a.target,a.mask,a.resolution);r["passed"]=r["matched"]>0
            return emit(r,a.output)
        if a.cmd=="raster-plane-audit":
            from bvg_raster_plane_audit import evaluate
            return emit(evaluate(a.capture,a.oracle,a.resolution),a.output)
        if a.cmd=="sun-tap-oracle":
            from bvg_sun_tap_oracle import evaluate,report_passed
            r=evaluate(a.base,a.candidate,a.audit,a.root,a.manifest,a.resolution,a.connected_patch)
            r["passed"]=report_passed(r)
            return emit(r,a.output)
        if a.cmd=="far-receiver-audit":
            from bvg_far_receiver_audit import evaluate
            r=evaluate(a.capture,a.prior,a.root,a.manifest,a.resolution)
            r["passed"]=r["matched"]==r["samples"]
            return emit(r,a.output)
        if a.cmd=="diagnose":
            if bool(a.root)!=bool(a.manifest):raise ValueError("root and manifest required together")
            return emit(diagnose(a.report,a.root,a.manifest,a.max_checks),a.output)
        if a.cmd=="assets":
            if a.output.exists():raise ValueError("output exists")
            a.output.parent.mkdir(parents=True,exist_ok=True)
            r=audit(a.root,a.manifest,a.output)
            return emit({"assets":len(r["assets"]),"instances":r["instance_count"],"degenerate_triangles":r["degenerate_triangles"],"zero_uv_area":r["zero_uv_area"],"overlap_candidates":len(r["potential_overlaps"]),"output":str(a.output)})
        if a.cmd=="pair":return emit(native_pair(a.enabled,a.control_capture,a.resolution,a.control),a.output)
        if a.cmd=="motion":return emit(sweep(a.output,a.steps))
        if a.cmd=="native-lab":
            result=native_lab(a.engine_root,a.output,a.seed,a.contact)
            rc=emit(result)
            return 2 if result["incomplete"] else rc
        if a.cmd=="native-oracle":return emit(native_oracle(a.capture,a.resolution,a.samples,a.view),a.output)
        if a.cmd=="reference":return emit(compare_reference(a.expected,a.candidate),a.output)
        if a.cmd=="locate":return emit(locate(a.reports,a.check),a.output)
        if a.cmd=="bisect":
            result=bisect(a.repo,a.good,a.bad,json.loads(a.command_json.read_text()),a.output,a.timeout)
            emit(result)
            return 0 if result["passed"] else 2
        if a.cmd=="frontier":return emit(frontier(json.loads(a.candidates.read_text())),a.output)
    except (OSError,ValueError,TypeError,KeyError,IndexError,subprocess.SubprocessError) as e:
        print("BVG incomplete:",e,file=sys.stderr);return 2
    return 2

if __name__=="__main__":sys.exit(main())
