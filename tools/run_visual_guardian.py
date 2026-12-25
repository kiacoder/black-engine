"""Render a new deterministic Station 04 capture, then gate it with BVG.

Exit 0 = all checks pass; 1 = graphics failure; 2 = invalid/incomplete run.
No automatic reference updates, no GPU work after a thermal stop.
"""
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import json
import subprocess
import sys
import time
from pathlib import Path
from visual_guardian_report import digest

ROOT=Path(__file__).resolve().parents[1]
def gpu_temperature():
    q=subprocess.run(["nvidia-smi","--query-gpu=temperature.gpu","--format=csv,noheader,nounits"],
                     capture_output=True,text=True,check=True,timeout=5)
    values=[float(v.strip()) for v in q.stdout.splitlines() if v.strip()]
    if not values or any(not 0<=v<=120 for v in values):
        raise ValueError("invalid GPU temperature")
    return max(values)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--view",choices=["main","side","close"],default="main",help="camera-only held-out view; use separate holdout audit")
    p.add_argument("--sentinel-cache",choices=["on","reference"],help="experimental budget-bounded full BVH replacement")
    p.add_argument("--live-queue",action="store_true",help="experimental GPU-generated regional GI queue; capture-only")
    p.add_argument("--local-bias-cap",action="store_true",help="experimental receiver-plane guarded 5mm bias cap, fine-on only")
    p.add_argument("--live-queue-vector",action="store_true",help="experimental vector-alias BVH loads")
    p.add_argument("--live-queue-weighted",action="store_true",help="experimental weighted traversal cost buckets")
    p.add_argument("--live-queue-compact",action="store_true",help="experimental parallel prefix and map reuse")
    p.add_argument("--live-queue-compact-overflow",action="store_true",help="forced capacity overflow for compact queue")
    p.add_argument("--queue-profile",action="store_true",help="opt-in nested timestamps for fused queue stages")
    p.add_argument("--live-queue-fused",action="store_true",help="experimental G-buffer compute receiver reconstruction")
    p.add_argument("--live-queue-direct",action="store_true",help="direct sampled receiver textures; Vulkan capture-only")
    p.add_argument("--live-queue-overflow-test",action="store_true",help="force 1%% queue capacity; verify inline fallback")
    p.add_argument("--live-queue-inline",action="store_true",help="same live resolve shader with traversal results disabled; capture-only")
    p.add_argument("--traversal-telemetry",action="store_true",help="diagnostic traversal.raw instead of HDR; never a quality/timing candidate")
    p.add_argument("--reflection-telemetry",action="store_true",help="capture actual reflected-camera GI workload into reflection_workload.raw; diagnostic only")
    p.add_argument("--fallback-fine",choices=["on","reference"],help="experimental refined GI candidate lists / same shader reference")
    p.add_argument("--fallback-shell",choices=["on","reference"],help="experimental conservative fallback shell / same shader reference")
    p.add_argument("--profile-toggle",choices=["on","off"],help="diagnostic same-shader GI fallback toggle")
    p.add_argument("--profile-no-fallback",action="store_true",help="diagnostic ONLY: omit uncached regional GI; never a quality candidate")
    p.add_argument("--capture-only",action="store_true",help="capture without authored-camera quality gate")
    p.add_argument("--resolution",choices=["720p","1080p"],default="720p")
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--engine-root",type=Path,default=ROOT)
    p.add_argument("--exe",type=Path)
    p.add_argument("--reference",type=Path)
    p.add_argument("--temporal",action="store_true")
    p.add_argument("--motion",action="store_true")
    p.add_argument("--repair",action="store_true",help="explicitly select the default repaired capture")
    p.add_argument("--legacy",action="store_true",help="replay the historical visual policy")
    p.add_argument("--fast-planar",action="store_true",help="explicitly select the default optimized reflection")
    p.add_argument("--stage-host",action="store_true",help="preallocate diagnostic host buffers and defer intermediate file writes")
    p.add_argument("--clock-telemetry",action="store_true",help="capture read-only nvidia-smi clock samples during native fixture")
    p.add_argument("--planar-empty",action="store_true",help="experimental empty cached GI list fast path in reflection")
    p.add_argument("--planar-zero",action="store_true",help="experimental skip exact zero direct reflection lighting")
    p.add_argument("--planar-vector",action="store_true",help="experimental aligned vector geometry loads in planar reflection")
    p.add_argument("--diagnostic-forward-final",action="store_true",help="capture-only: run diagnostic forward raster only on final full readback; not a renderer optimization")
    p.add_argument("--lean-readback",action="store_true",help="copy only required intermediate diagnostic buffers")
    p.add_argument("--fused-mrt",action="store_true",help="fuse opaque emission with three-target geometry raster")
    p.add_argument("--frustum",action="store_true",help="conservative object frustum culling")
    p.add_argument("--clear-cert",action="store_true",help="precompute empty narrow-shell visibility certificates")
    p.add_argument("--wide-sun",action="store_true",help="experimental coarse scene-wide secondary sun page")
    p.add_argument("--local-metric",action="store_true",help="experimental primitive-plane local shadow with metric bias")
    p.add_argument("--compact-plane",action="store_true",help="experimental scaled FP16 primitive depth slopes")
    p.add_argument("--raster-plane",action="store_true",help="experimental fourth MRT primitive depth slopes")
    p.add_argument("--far-plane-normal-fallback",action="store_true",help="experimental shaded-normal fallback for missing coherent far-plane slopes")
    p.add_argument("--far-plane-coherent",action="store_true",help="experimental coherent far-page depth-quad slope selection")
    p.add_argument("--far-plane",action="store_true",help="experimental bounded far-page receiver-plane correction")
    p.add_argument("--far-sun",action="store_true",help="128m secondary directional shadow page")
    p.add_argument("--receiver-repair",action="store_true",help="recover one-sided receiver normals at depth discontinuities")
    p.add_argument("--metric-bias",action="store_true",help="experimental 5mm face-depth point shadow bias")
    p.add_argument("--area-lights",action="store_true",help="four rectangular lens quadrature shadow samples")
    p.add_argument("--warped-triangle",action="store_true",help="experimental edge-concentrated triangle GI")
    p.add_argument("--triangle-gi",action="store_true",help="experimental source triangle GI lattice")
    p.add_argument("--oriented-grid-early",action="store_true",help="skip primitive reconstruction when oriented candidate mask is empty")
    p.add_argument("--oriented-grid",action="store_true",help="experimental conservative quarter-meter oriented patch mask")
    p.add_argument("--expanded-oriented",action="store_true",help="experimental expanded multi-asset oriented chart field")
    p.add_argument("--oriented-charts",action="store_true",help="experimental source-derived oriented bevel patches")
    p.add_argument("--refined-charts",action="store_true",help="experimental higher density and sample count for four world-space mesh charts")
    p.add_argument("--chart50-refined",action="store_true",help="opt-in 2x chart-50 surface transport refinement candidate")
    p.add_argument("--lfx-refined-charts",action="store_true",help="opt-in 8x chart-47 and 2x chart-50 transport refinement")
    p.add_argument("--mesh-charts",action="store_true",help="additional automatically derived planar mesh charts")
    p.add_argument("--filtered-probes",action="store_true",help="offline finite-support probe integration on verified room planes")
    p.add_argument("--surface-gi",action="store_true",help="experimental static ray-integrated room surface transport")
    p.add_argument("--soft-gi",action="store_true",help="experimental finite-support GI visibility quadrature")
    p.add_argument("--boundary-gi",action="store_true",help="experimental conservative narrow-shell GI cache")
    p.add_argument("--full-planar",action="store_true",help="retain the full shaded reflection reference")
    p.add_argument("--control",choices=["gi-zero","emissive-zero"])
    p.add_argument("--lighting-control",type=Path,help="matched GI-zero capture for lighting attribution")
    p.add_argument("--cross-resolution",type=Path)
    p.add_argument("--previous-report",type=Path)
    args=parse_cli(p,"BVG-capture")
    if args.sentinel_cache and (not args.warped_triangle or args.control or args.fallback_fine or args.fallback_shell or args.traversal_telemetry or args.profile_toggle or args.profile_no_fallback or (args.sentinel_cache=="reference" and not args.capture_only)):p.error("sentinel cache requires warped GI-on; reference requires capture-only")
    if sum((args.live_queue,args.live_queue_inline,args.live_queue_overflow_test,args.live_queue_direct,args.live_queue_fused,args.live_queue_compact,args.live_queue_compact_overflow,args.live_queue_weighted,args.live_queue_vector,args.local_bias_cap))>1:p.error("choose one queue/bias experiment")
    if args.reflection_telemetry and (not args.capture_only or args.fallback_fine!="on" or args.full_planar or args.legacy or args.planar_empty or args.planar_zero or args.planar_vector or args.traversal_telemetry or args.control):p.error("reflection telemetry requires capture-only fine-on fast-planar baseline, without other reflection or traversal telemetry variants")
    if args.planar_empty and (args.planar_zero or args.planar_vector or not args.diagnostic_forward_final or args.full_planar or args.legacy):p.error("planar empty requires final-only diagnostic and fast planar without alternate reflection shaders")
    if args.planar_zero and (args.planar_vector or not args.diagnostic_forward_final or args.full_planar or args.legacy):p.error("planar zero requires final-only diagnostic and fast planar without vector reflection")
    if args.planar_vector and (not args.diagnostic_forward_final or args.full_planar or args.legacy):p.error("planar vector requires final-only diagnostic and fast planar")
    if args.diagnostic_forward_final and not (args.capture_only and args.lean_readback and args.live_queue_vector and args.temporal and args.motion):p.error("diagnostic forward final requires capture-only, lean readback, vector queue, temporal and motion")
    if args.queue_profile and not (args.live_queue_fused or args.live_queue_compact or args.live_queue_weighted or args.live_queue_vector):p.error("queue profile requires fused queue")
    if args.local_bias_cap and (args.fallback_fine!="on" or not args.capture_only or args.traversal_telemetry):p.error("local bias cap requires capture-only fine on")
    if (args.live_queue or args.live_queue_inline or args.live_queue_overflow_test or args.live_queue_direct or args.live_queue_fused or args.live_queue_compact or args.live_queue_compact_overflow or args.live_queue_weighted or args.live_queue_vector) and (args.fallback_fine!="on" or not args.capture_only or args.traversal_telemetry):p.error("live queue requires capture-only fine on without traversal telemetry")
    if args.traversal_telemetry and (not args.fallback_fine or not args.capture_only):p.error("traversal telemetry requires capture-only fine on/reference")
    if args.fallback_fine and (not args.warped_triangle or args.control or args.fallback_shell or args.profile_toggle or args.profile_no_fallback or (args.fallback_fine=="reference" and not args.capture_only)):p.error("fallback fine requires warped GI-on; reference requires capture-only")
    if args.fallback_shell and (not args.warped_triangle or args.control or args.profile_toggle or args.profile_no_fallback or (args.fallback_shell=="reference" and not args.capture_only)):p.error("fallback shell requires warped GI-on; reference requires capture-only")
    if args.profile_toggle and (not args.capture_only or not args.warped_triangle or args.control or args.profile_no_fallback):p.error("profile toggle requires capture-only warped GI-on without compile-out mode")
    if args.profile_no_fallback and (not args.capture_only or not args.warped_triangle or args.control):p.error("fallback ablation requires capture-only warped triangle GI-on")
    if args.view!="main" and not args.capture_only:p.error("alternate camera requires --capture-only and separate holdout audit")
    engine=args.engine_root.resolve()
    exe=args.exe.resolve() if args.exe else engine/"build/Release/black_scene_pbr_capture.exe"
    out=args.output.resolve()
    out.mkdir(parents=True,exist_ok=False)
    state={"status":"INCOMPLETE","resolution":args.resolution,"temperatures_c":[]}
    def finish(code,reason):
        state["reason"]=reason
        (out/"run.json").write_text(json.dumps(state,indent=2),encoding="utf-8")
        if code:
            get_logger("BVG-capture").error("%s",reason)
        print(reason,flush=True)
        return code
    try:
        root=engine/"artifacts/project-horizon"
        manifest=root/"scenes/v63_operations_repaired/scene.txt"
        if not exe.is_file() or not manifest.is_file():
            raise ValueError("native executable or Station fixture missing")
        temp=gpu_temperature();state["temperatures_c"].append(temp)
        if temp>70: return finish(2,"GPU preflight exceeds 70 C")
        cmd=[str(exe),str(root),str(manifest),str(out/"capture"),args.resolution,
             "--mips","--gpu-axis","--repair-winding","--sun-pcf","--receiver-bias",
             "--local-shadows","--emissive","--glass-planar","--gi","--filmic"]
        if args.view!="main":cmd.append("--bvg-view-"+args.view)
        if args.sentinel_cache:cmd.append("--bvg-sentinel-cache-"+args.sentinel_cache)
        if args.live_queue:cmd.append("--bvg-live-queue")
        if args.live_queue_inline:cmd.append("--bvg-live-queue-inline")
        if args.live_queue_overflow_test:cmd.append("--bvg-live-queue-overflow-test")
        if args.live_queue_direct:cmd.append("--bvg-live-queue-direct")
        if args.live_queue_fused:cmd.append("--bvg-live-queue-fused")
        if args.live_queue_compact:cmd.append("--bvg-live-queue-compact")
        if args.live_queue_weighted:cmd.append("--bvg-live-queue-weighted")
        if args.live_queue_vector:cmd.append("--bvg-live-queue-vector")
        if args.live_queue_compact_overflow:cmd.append("--bvg-live-queue-compact-overflow")
        if args.queue_profile:cmd.append("--bvg-queue-profile")
        if args.diagnostic_forward_final:cmd.append("--bvg-diagnostic-forward-final")
        if args.planar_vector:cmd.append("--bvg-planar-vector")
        if args.planar_zero:cmd.append("--bvg-planar-zero")
        if args.planar_empty:cmd.append("--bvg-planar-empty")
        if args.reflection_telemetry:cmd.append("--bvg-reflection-telemetry")
        if args.local_bias_cap:cmd.append("--bvg-local-bias-cap")
        if args.traversal_telemetry:cmd.append("--bvg-traversal-telemetry")
        if args.fallback_fine:cmd.append("--bvg-fallback-fine-"+args.fallback_fine)
        if args.fallback_shell:cmd.append("--bvg-fallback-shell-"+args.fallback_shell)
        if args.profile_toggle:cmd.append("--bvg-profile-toggle-"+args.profile_toggle)
        if args.profile_no_fallback:cmd.append("--bvg-profile-no-fallback")
        if args.control=="gi-zero": cmd[cmd.index("--gi")]="--gi-zero"
        if args.control=="emissive-zero": cmd[cmd.index("--emissive")]="--emissive-zero"
        if args.temporal: cmd.append("--bvg-temporal")
        if args.motion: cmd.append("--bvg-motion")
        if args.legacy and (args.repair or args.fast_planar):raise ValueError("conflicting legacy and repair flags")
        if args.fast_planar and args.full_planar:raise ValueError("conflicting planar flags")
        if not args.legacy:
            cmd.append("--bvg-repair")
            if not args.full_planar:cmd.append("--bvg-fast-planar")
        if args.wide_sun:
            if not args.far_sun:raise ValueError("wide sun requires far sun")
            cmd.append("--bvg-wide-sun")
        if args.local_metric:
            if not args.compact_plane or not args.receiver_repair or args.metric_bias:raise ValueError("local metric requires compact plane and receiver repair, without legacy metric flag")
            cmd.append("--bvg-local-metric")
        if args.compact_plane:
            if not args.raster_plane:raise ValueError("compact plane requires raster plane")
            cmd.append("--bvg-compact-plane")
        if args.raster_plane:
            if not args.far_plane or not args.fused_mrt or args.far_plane_coherent or args.far_plane_normal_fallback:raise ValueError("raster plane requires fused MRT and far plane only")
            cmd.append("--bvg-raster-plane")
        if args.far_plane_normal_fallback:
            if not args.far_plane_coherent:raise ValueError("normal fallback requires coherent far plane")
            cmd.append("--bvg-far-plane-normal-fallback")
        if args.far_plane_coherent:
            if not args.far_plane:raise ValueError("coherent far plane requires far plane")
            cmd.append("--bvg-far-plane-coherent")
        if args.far_plane:
            if not args.far_sun or args.wide_sun:raise ValueError("far plane requires the intermediate far sun page")
            cmd.append("--bvg-far-plane")
        if args.far_sun:
            if args.legacy:raise ValueError("far sun requires repaired capture")
            cmd.append("--bvg-far-sun")
        if args.receiver_repair:
            if not args.area_lights:raise ValueError("receiver repair requires area lights")
            cmd.append("--bvg-receiver-repair")
        if args.metric_bias:
            if not args.area_lights:raise ValueError("metric bias requires area lights")
            cmd.append("--bvg-metric-bias")
        if args.area_lights:
            if args.legacy:raise ValueError("area lights require repaired capture")
            cmd.append("--bvg-area-lights")
        if args.warped_triangle:
            if not args.triangle_gi:raise ValueError("warped triangle requires triangle GI")
            cmd.append("--bvg-warped-triangle")
        if args.triangle_gi:
            if not args.oriented_grid_early:raise ValueError("triangle GI requires early grid")
            cmd.append("--bvg-triangle-gi")
        if args.oriented_grid_early:
            if not args.oriented_grid:raise ValueError("early grid requires oriented grid")
            cmd.append("--bvg-oriented-grid-early")
        if args.oriented_grid:
            if not args.expanded_oriented:raise ValueError("oriented grid requires expanded oriented")
            cmd.append("--bvg-oriented-grid")
        if args.expanded_oriented:
            if not args.oriented_charts:raise ValueError("expanded oriented requires oriented charts")
            cmd.append("--bvg-expanded-oriented")
        if args.oriented_charts:
            if not args.refined_charts or not args.compact_plane or args.local_metric:raise ValueError("oriented charts require refined charts and compact plane without local metric")
            cmd.append("--bvg-oriented-charts")
        if args.refined_charts:
            if not args.mesh_charts:raise ValueError("refined charts require mesh charts")
            cmd.append("--bvg-refined-charts")
        if args.chart50_refined:
            if not args.refined_charts or not args.capture_only or args.legacy:raise ValueError("chart-50 refinement requires capture-only refined surface GI")
            cmd.append("--bvg-chart50-refined")
        if args.lfx_refined_charts:
            if not args.refined_charts or not args.capture_only or args.legacy or args.chart50_refined:raise ValueError("LFX chart refinement requires capture-only refined surface GI")
            cmd.append("--bvg-lfx-refined-charts")
        if args.mesh_charts and not args.filtered_probes:raise ValueError("mesh charts require filtered probes")
        if args.mesh_charts:cmd.append("--bvg-mesh-charts")
        if args.filtered_probes and not args.surface_gi:raise ValueError("filtered probes require surface GI")
        if args.filtered_probes:cmd.append("--bvg-filtered-probes")
        if args.surface_gi:
            if args.legacy or args.boundary_gi or args.soft_gi or (args.area_lights and not args.filtered_probes):raise ValueError("surface GI requires its own field, without alternate GI caches")
            cmd.append("--bvg-surface-gi")
        if args.soft_gi:
            if args.legacy or args.boundary_gi:raise ValueError("soft GI requires its own conservative field, without narrow shell cache")
            cmd.append("--bvg-soft-gi")
        if args.boundary_gi:
            if args.legacy:raise ValueError("boundary GI requires repaired capture")
            cmd.append("--bvg-boundary-gi")
        if args.clear_cert:
            if not args.boundary_gi:raise ValueError("clear certificates require boundary GI")
            cmd.append("--bvg-clear-cert")
        if args.frustum:cmd.append("--bvg-frustum")
        if args.fused_mrt:cmd.append("--bvg-fused")
        if args.lean_readback:cmd.append("--bvg-lean-readback")
        if args.stage_host:
            if not (args.temporal or args.motion):raise ValueError("host staging requires intermediate capture")
            cmd.append("--bvg-stage-host")
        state["command"]=cmd
        state["input_sha256"]={"executable":digest(exe),"manifest":digest(manifest)}
        with (out/"capture.log").open("w",encoding="utf-8") as log:
            monitor=None
            if args.clock_telemetry:
                state["clock_telemetry"]={"requested_interval_ms":20,"file":"gpu_clock.csv","fields":["timestamp","pstate","graphics_mhz","sm_mhz","memory_mhz","power_w","temp_c","util_pct","clock_reasons"]}
                monitor=subprocess.Popen(["nvidia-smi","--query-gpu=timestamp,pstate,clocks.gr,clocks.sm,clocks.mem,power.draw,temperature.gpu,utilization.gpu,clocks_event_reasons.active","--format=csv,noheader,nounits","-lms","20","-f",str(out/"gpu_clock.csv")],stdout=log,stderr=subprocess.STDOUT)
            try:
                proc=subprocess.Popen(cmd,cwd=engine,stdout=log,stderr=subprocess.STDOUT)
            except BaseException:
                if monitor is not None:monitor.terminate();monitor.wait(timeout=5)
                raise
            start=time.monotonic()
            try:
                while proc.poll() is None:
                    temp=gpu_temperature();state["temperatures_c"].append(temp)
                    if temp>=83: raise RuntimeError("GPU thermal cutoff at 83 C")
                    if time.monotonic()-start>180: raise RuntimeError("native capture timeout")
                    time.sleep(.75)
            finally:
                if proc.poll() is None: proc.kill();proc.wait()
                if monitor is not None:
                    if monitor.poll() is None:monitor.terminate()
                    monitor.wait(timeout=5)
        if proc.returncode or "PASS scene material GBuffer" not in (out/"capture.log").read_text(encoding="utf-8",errors="replace"):
            return finish(2,"native capture incomplete; see capture.log")
        if args.capture_only and not args.control:
            state["status"]="REFLECTION_TELEMETRY" if args.reflection_telemetry else "TRAVERSAL_TELEMETRY" if args.traversal_telemetry else "PROFILE_CAPTURED" if args.profile_no_fallback or args.profile_toggle else "CAPTURED_UNGATED"
            return finish(0,"native capture complete; authored-camera quality gate not run")
        if args.control:
            state["status"]="CONTROL_CAPTURED"
            return finish(0,"control captured; use BVG metamorphic comparison, not the normal quality gate")
        check=[sys.executable,str(ROOT/"tools/black_visual_guardian.py"),str(out/"capture"),
               "--resolution",args.resolution,"--output",str(out/"diagnostics")]
        if args.previous_report: check.extend(["--previous-report",str(args.previous_report.resolve())])
        if args.temporal: check.append("--temporal")
        if args.motion: check.append("--motion")
        if args.cross_resolution: check.extend(["--cross-resolution",str(args.cross_resolution.resolve())])
        if args.lighting_control:check.extend(["--lighting-control",str(args.lighting_control.resolve())])
        if args.reference: check.extend(["--reference",str(args.reference.resolve())])
        rc=subprocess.run(check,cwd=ROOT,timeout=120).returncode
        if not (out/"diagnostics/report.json").is_file() or rc not in (0,1):
            return finish(2,"checker did not produce a valid report")
        state["status"]="PASS" if rc==0 else "FAIL"
        return finish(rc,"BVG "+state["status"])
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as e:
        return finish(2,str(e))

if __name__=="__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError) as exc:
        report_error("BVG-capture","incomplete",exc)
        sys.exit(2)
