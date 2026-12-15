"""V53: decode exact per-fragment GI workload from the reflected-camera pass."""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest

def decode(raw):
    a=np.asarray(raw)
    if a.ndim!=3 or a.shape[-1]!=4 or not np.isfinite(a).all() or np.any(a<0):
        raise ValueError("workload RGBA must contain finite nonnegative float32 values")
    # The reflected sky pass writes RGB only and leaves alpha zero. Mesh fragments
    # carry an exact bit-15 marker in R; this also preserves covered pixels whose
    # GI work is genuinely zero. Never count the atmospheric sky as a receiver.
    if np.any(a>2**24-1):raise ValueError("float32 exact-integer range")
    marker_word=np.floor(a[:,:,0]).astype("u4")
    fragment=(marker_word&(1<<15))!=0
    if np.any(a[:,:,3][~fragment]!=0):raise ValueError("non-fragment alpha is not clear")
    if np.any(a[fragment]!=np.floor(a[fragment])) or np.any(a[fragment]>2**24-1):
        raise ValueError("fragment counters must be exact float32 integers")
    u=np.zeros(a.shape,dtype="u4")
    u[fragment]=a[fragment].astype("u4")
    packed_r,cache_nodes,triangles,flags=np.moveaxis(u,-1,0)
    if np.any((packed_r>>16)!=0) or np.any(((packed_r>>15)&1)[~fragment]) or np.any(cache_nodes>8192) or np.any(flags>>24):
        raise ValueError("reserved bits or counter range")
    chart=(packed_r>>14)&1
    marker=(packed_r>>15)&1
    full_nodes=packed_r&0x3fff
    empty=flags&15
    bounded=(flags>>4)&15
    full=(flags>>8)&15
    narrow=(flags>>12)&15
    exhausted=(flags>>16)&15
    blocked=(flags>>20)&15
    calls=empty+bounded+full
    if np.any(marker!=fragment.astype("u4")) or np.any(full_nodes>8192) or np.any(full_nodes+cache_nodes>8192) or np.any(calls>8):
        raise ValueError("GI node/call budget or fragment marker")
    if np.any(narrow>empty+bounded) or np.any(exhausted+blocked>bounded+full):
        raise ValueError("GI dispatch accounting")
    if np.any((full_nodes>0)&(full==0)) or np.any((cache_nodes>0)&(bounded==0)):
        raise ValueError("node work without matching dispatch")
    if np.any((triangles>0)&(bounded+full==0)) or np.any((exhausted+blocked>0)&(calls==0)):
        raise ValueError("work without a GI query")
    return {"full_nodes":full_nodes,"cached_nodes":cache_nodes,"triangle_tests":triangles,
            "empty_hits":empty,"bounded_queries":bounded,"full_fallbacks":full,
            "narrow_overrides":narrow,"budget_exhaustions":exhausted,"blocked_queries":blocked,
            "chart_pixels":chart,"calls":calls,"fragment_pixels":fragment}

def stats(v):
    x=np.asarray(v,dtype="u8")
    return {"total":int(x.sum(dtype="u8")),"active_pixels":int(np.count_nonzero(x)),
            "p50":float(np.percentile(x,50)),"p95":float(np.percentile(x,95)),
            "p99":float(np.percentile(x,99)),"max":int(x.max(initial=0))}

def summarize(t):
    calls=t["calls"]
    return {"reflection_fragments":int(t["fragment_pixels"].sum(dtype="u8")),
            "reflection_pixels_with_gi_queries":int(np.count_nonzero(calls)),
            "surface_chart_pixels":int(t["chart_pixels"].sum(dtype="u8")),
            "query_calls":stats(calls),
            "empty_list_hits":stats(t["empty_hits"]),
            "bounded_list_traversals":stats(t["bounded_queries"]),
            "full_bvh_fallbacks":stats(t["full_fallbacks"]),
            "narrow_list_overrides":stats(t["narrow_overrides"]),
            "budget_exhaustions":stats(t["budget_exhaustions"]),
            "blocked_queries":stats(t["blocked_queries"]),
            "full_bvh_node_visits":stats(t["full_nodes"]),
            "cached_node_visits":stats(t["cached_nodes"]),
            "triangle_tests":stats(t["triangle_tests"]),
            "chart_path_pixels":int(np.count_nonzero(t["chart_pixels"]))}

def timing(path):
    import csv
    with (Path(path)/"glass.csv").open(newline="") as f:rows=list(csv.DictReader(f))
    if len(rows)!=80 or [int(r["frame"]) for r in rows]!=list(range(80)):raise ValueError("planar timing coverage")
    x=np.array([int(r["planar_ns"])/1e6 for r in rows[8:64]],dtype="f8")
    if np.any(x<=0):raise ValueError("planar timing")
    return {"median_ms":float(np.median(x)),"p99_ms":float(np.percentile(x,99)),"frames":len(x)}
def compare_inputs(capture,reference):
    a,b=Path(capture),Path(reference)
    ra=json.loads((a.parent/"run.json").read_text());rb=json.loads((b.parent/"run.json").read_text())
    if ra.get("input_sha256")!=rb.get("input_sha256"):raise ValueError("A/B executable or fixture differs")
    files=("camera.raw","plane0.raw","plane1.raw","plane2.raw","plane3.raw","plane4.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","visibility.raw","shadow_uniform.raw","raster_plane.raw","cluster_words.raw","queue_result.raw","queue_vector_geometry.txt","glass_tint.raw","glass_normal.raw","glass_depth.raw")
    missing=[f for f in (*files,"queue_ids.raw") if not (a/f).is_file() or not (b/f).is_file()]
    if missing:raise ValueError("A/B missing buffers "+str(missing))
    changed=[f for f in files if digest(a/f)!=digest(b/f)]
    if changed:raise ValueError("instrumentation changed non-reflection buffers "+str(changed))
    qa=np.fromfile(a/"queue_ids.raw","<u4");qb=np.fromfile(b/"queue_ids.raw","<u4")
    if len(qa)<1 or len(qb)<1 or int(qa[0])!=len(qa)-1 or int(qb[0])!=len(qb)-1:
        raise ValueError("queue membership format")
    membership=np.array_equal(np.sort(qa[1:]),np.sort(qb[1:]))
    if not membership or len(np.unique(qa[1:]))!=len(qa)-1 or len(np.unique(qb[1:]))!=len(qb)-1:
        raise ValueError("instrumentation changed queue membership")
    return {"exact":True,"files":len(files),"sha256":{f:digest(a/f) for f in files},
            "queue_ids_membership_exact":True,"queue_ids_order_exact":bool(np.array_equal(qa,qb)),
            "queue_ids_count":int(qa[0]),
            "expected_differences":["reflection_workload.raw replaces planar.raw","glass_hdr.raw and display.raw consume the diagnostic reflection output","GPU atomic queue publication order may differ; sorted receiver membership and indexed queue_result are exact"]}
def evaluate(capture,resolution,output,reference=None):
    capture=Path(capture);run=json.loads((capture.parent/"run.json").read_text(encoding="utf-8"))
    command=run.get("command",[])
    required=("--bvg-reflection-telemetry","--bvg-fast-planar","--bvg-fallback-fine-on")
    if run.get("status")!="REFLECTION_TELEMETRY" or any(x not in command for x in required):
        raise ValueError("not a fine-on reflected-camera workload capture")
    if any(x in command for x in ("--bvg-planar-empty","--bvg-planar-zero","--bvg-planar-vector","--bvg-traversal-telemetry")):
        raise ValueError("non-baseline reflection shader variant")
    w,h=(1920,1080) if resolution=="1080p" else (1280,720)
    mw,mh=w//2,h//2;pitch=(mw*16+255)&~255
    raw_path=capture/"reflection_workload.raw"
    if raw_path.stat().st_size!=pitch*mh:raise ValueError("reflection readback dimensions/row pitch")
    rows=np.fromfile(raw_path,"<f4").reshape(mh,pitch//4)
    raw=rows[:,:mw*4].reshape(mh,mw,4)
    t=decode(raw);summary=summarize(t)
    timing_report={"instrumented":timing(capture)}
    comparison=None
    if reference is not None:
        comparison=compare_inputs(capture,reference)
        timing_report["unmodified_reference"]=timing(reference)
        timing_report["instrumented_to_reference_median_ratio"]=timing_report["instrumented"]["median_ms"]/timing_report["unmodified_reference"]["median_ms"]
    output=Path(output);output.mkdir(parents=True,exist_ok=False)
    report={"schema":1,"scope":"actual per-fragment reflected-camera GI workload; not the main-camera GI pass or offline cache-table counts",
            "resolution":resolution,"reflection_resolution":[mw,mh],"row_pitch_bytes":pitch,
            "capture_command":command,"input_sha256":run.get("input_sha256"),
            "raw_sha256":digest(raw_path),"summary":summary,"timing_diagnostic_only":timing_report,
            "same_build_nonreflection_comparison":comparison,
            "limitations":"Counters are diagnostic shader instrumentation and can alter scheduling/timing. Counts cover visible fragments in the reflected camera and the fine-on fallback policy. No hardware warp occupancy or production timing claim."}
    with (output/"report.json").open("x",encoding="utf-8") as f:json.dump(report,f,indent=2,allow_nan=False)
    print(json.dumps({"summary":summary,"timing_diagnostic_only":timing_report,"same_build_nonreflection_comparison":comparison},indent=2))
    return report

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture",type=Path);p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",type=Path,required=True);p.add_argument("--reference",type=Path);a=p.parse_args()
    evaluate(a.capture,a.resolution,a.output,a.reference)
