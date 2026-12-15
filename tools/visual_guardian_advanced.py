"""BVG V2: temporal, scale-consistency, and frame-pacing detectors.
These are deterministic tests, not perceptual AI. All thresholds are explicit.
"""
import numpy as np
from pathlib import Path
import csv
import hashlib
import json
from PIL import Image


def temporal_metrics(frames, tolerance):
    """Fixed-pose repeatability. Stream frames: memory is O(one frame)."""
    it=iter(frames)
    first=np.asarray(next(it),dtype=np.float64)
    if first.ndim!=3 or not np.isfinite(first).all():
        raise ValueError("invalid first temporal frame")
    maximum=np.zeros(first.shape[:2],dtype=np.float64)
    steps=[]
    count=1
    for frame in it:
        f=np.asarray(frame,dtype=np.float64)
        if f.shape!=first.shape or not np.isfinite(f).all():
            raise ValueError("invalid temporal frame")
        delta=np.max(np.abs(f-first),axis=2)
        maximum=np.maximum(maximum,delta)
        steps.append(float(np.mean(delta>tolerance)))
        count+=1
    if count<2: raise ValueError("need repeated frames")
    return {"frames":count,"changed_fraction":float(np.mean(maximum>tolerance)),
            "peak_delta":float(maximum.max()),"per_frame_fraction":steps},maximum>tolerance


def common_grid(rgb, factor):
    """Area average to a shared 640x360 grid for 720p/1080p."""
    a=np.asarray(rgb,dtype=np.float32)
    h,w,c=a.shape
    if h%factor or w%factor: raise ValueError("noninteger common grid")
    return a.reshape(h//factor,factor,w//factor,factor,c).mean(axis=(1,3))


def scale_metrics(low, high):
    """Compare output at two sample densities in display code values.
    Separate smooth areas from high-gradient regions; do not treat genuine
    silhouettes as failed shading. This is consistency, not a quality oracle.
    """
    a,b=common_grid(low,2),common_grid(high,3)
    if a.shape!=b.shape or not np.isfinite(a).all() or not np.isfinite(b).all():
        raise ValueError("incompatible image grids")
    def gradient(x):
        g=np.zeros(x.shape[:2],dtype=np.float32)
        d=np.max(abs(x[:,1:]-x[:,:-1]),axis=2)
        g[:,1:]=np.maximum(g[:,1:],d);g[:,:-1]=np.maximum(g[:,:-1],d)
        d=np.max(abs(x[1:]-x[:-1]),axis=2)
        g[1:]=np.maximum(g[1:],d);g[:-1]=np.maximum(g[:-1],d)
        return g
    smooth=(gradient(a)<12)&(gradient(b)<12)
    error=np.max(abs(a-b),axis=2)
    if not smooth.any(): raise ValueError("no smooth samples")
    return {"smooth_fraction":float(smooth.mean()),"smooth_bad_fraction":float(np.mean(error[smooth]>8)),
            "smooth_p99":float(np.percentile(error[smooth],99)),
            "all_mae":float(np.mean(abs(a-b))),"all_p95":float(np.percentile(error,95))},smooth&(error>8)


def pacing_metrics(values):
    """Time-aligned sums of GPU pass durations, excluding diagnostic control."""
    a=np.asarray(values,dtype=np.float64)
    if a.ndim!=1 or len(a)<8 or not np.isfinite(a).all() or np.any(a<=0):
        raise ValueError("invalid GPU timing samples")
    median=float(np.median(a)); p95=float(np.percentile(a,95)); p99=float(np.percentile(a,99))
    return {"frames":len(a),"median_ms":median,"p95_ms":p95,"p99_ms":p99,
            "max_ms":float(a.max()),"p99_over_median":p99/median,
            "spikes_over_2x":int(np.sum(a>2*median))}


def pacing_forensics(series,first_frame=24):
    """Distinguish isolated pass spikes from multi-pass correlated slowdowns.
    This identifies timing patterns, never attributes them to a driver,
    clock state, or another process without separate evidence.
    """
    names=list(series)
    a=np.asarray([series[k] for k in names],dtype=np.float64)
    if a.ndim!=2 or a.shape[0]<2 or a.shape[1]<8 or not np.isfinite(a).all() or np.any(a<=0):
        raise ValueError("invalid aligned pass timing series")
    med=np.median(a,axis=1)
    ratios=a/med[:,None]
    total=a.sum(0)
    slow=np.flatnonzero(total>1.25*np.median(total))
    events=[]
    for i in slow:
        active=np.flatnonzero(ratios[:,i]>1.25)
        events.append({"frame":int(i+first_frame),"total_ms":float(total[i]),
            "classification":"correlated_multi_pass" if len(active)>=max(2,(len(names)+1)//2) else "localized_or_mixed",
            "slow_passes":[names[j] for j in active],
            "pass_ratios":{k:float(ratios[j,i]) for j,k in enumerate(names)}})
    return {"scope":"diagnostic pattern only; no timing samples removed",
            "slow_frame_count":len(events),"events":events,
            "worst_frame":int(np.argmax(total)+first_frame)}


def periodic_residual(values):
    """Alternating-pixel stripe energy after removing local linear trend.
    Useful on known uniformly lit surface ROIs; not arbitrary textured areas.
    """
    a=np.asarray(values,dtype=np.float64)
    if a.ndim!=2 or min(a.shape)<5 or not np.isfinite(a).all():
        raise ValueError("invalid stripe ROI")
    # Second difference cancels constant and linear illumination.
    dy=a[2:]-2*a[1:-1]+a[:-2]
    dx=a[:,2:]-2*a[:,1:-1]+a[:,:-2]
    # Coherent stripes have consistent phase across rows or columns.
    row=np.mean(dy,axis=1); col=np.mean(dx,axis=0)
    return max(float(np.sqrt(np.mean(row**2))),float(np.sqrt(np.mean(col**2))))


def host_capture_diagnostics(root):
    """Validate host staging against the actual intermediate raw files."""
    root=Path(root)
    with (root/"host_capture.csv").open(newline="") as f: rows=list(csv.DictReader(f))
    if [int(r["frame"]) for r in rows]!=list(range(80)):
        raise ValueError("incomplete host capture telemetry")
    sizes=[int(r["bytes"]) for r in rows]
    times=[int(r["host_read_write_ns"]) for r in rows]
    if min(sizes)<0 or min(times)<0:raise ValueError("negative host capture telemetry")
    flush=root/"host_flush.csv"
    result={"mode":"staged" if flush.is_file() else "immediate",
            "motion_host_median_ms":float(np.median(times[64:72])/1e6),
            "fixed_pose_host_median_ms":float(np.median(times[72:])/1e6),
            "scope":"CPU host read and intermediate file handling; not GPU rendering-pass time"}
    if not flush.is_file():
        if any(sizes):raise ValueError("staged bytes without flush record")
        return result
    expected=[0]*80;count=0
    for folder,ids in (("motion",range(64,72)),("temporal",range(72,80))):
        for file in (root/folder).glob("*.raw"):
            frame=int(file.name.split("_",1)[0])
            if frame not in ids:raise ValueError("unexpected staged frame")
            expected[frame]+=file.stat().st_size;count+=1
    with flush.open(newline="") as f: records=list(csv.DictReader(f))
    if len(records)!=1:raise ValueError("invalid host flush record")
    r=records[0];total=sum(sizes)
    if sizes!=expected or not total or count!=int(r["files"]) or total!=int(r["bytes"]) or int(r["cpu_ns"])<=0:
        raise ValueError("host stage size/file mismatch")
    result.update(bytes=total,files=count,flush_cpu_ms=int(r["cpu_ns"])/1e6)
    return result


def fixed_pose_hashes(root,frames=range(72,80)):
    """Strict repeatability for this static, non-stochastic fixture."""
    out={}
    for suffix in ("display","hdr","visibility"):
        hashes={}
        for i in frames:
            with (root/f"{i}_{suffix}.raw").open("rb") as f:
                h=hashlib.file_digest(f,"sha256").hexdigest()
            hashes.setdefault(h,[]).append(i)
        out[suffix]=hashes
    return out


def temporal_group(g):
    root=g.root/"temporal"
    files=list(range(72,80))
    expected={f"{i}_{suffix}.raw" for i in files for suffix in ("camera","display","hdr","visibility")}
    if not root.is_dir() or {p.name for p in root.glob("*.raw")}!=expected:
        raise ValueError("expected exact eight-frame temporal capture")
    final=(g.root/"camera.raw").read_bytes()
    if any((root/f"{i}_camera.raw").read_bytes()!=final for i in files):
        raise ValueError("temporal camera mismatch; motion cannot be scored as flicker")
    for code,suffix,dt,ch,tol,limit in [
        ("BVG-TMP-001","display","u1",4,1,.0001),
        ("BVG-TMP-002","hdr","<f4",4,.001,.0001),
        ("BVG-TMP-003","visibility","u1",4,1,.0001)]:
        def read(i):
            return g.array(f"temporal/{i}_{suffix}.raw",dt,ch)[:,:,:3]
        metrics,mask=temporal_metrics((read(i) for i in files),tol)
        g.metric(code,"fixed-pose "+suffix+" stability",metrics["changed_fraction"],high=limit,mask=mask,kind="temporal")
        g.results[-1]["detail"]=metrics
    # Ensure endpoint is really the corresponding final native capture.
    for suffix,name in [("display","display.raw"),("hdr","plane3.raw"),("visibility","visibility.raw")]:
        if (root/f"79_{suffix}.raw").read_bytes()!=(g.root/name).read_bytes():
            raise ValueError("temporal endpoint mismatch: "+suffix)
    hashes=fixed_pose_hashes(root)
    mismatches=sum(len(v)-1 for v in hashes.values())
    g.metric("BVG-TMP-004","strict fixed-pose buffer repeatability",mismatches,high=0,kind="temporal")
    g.results[-1]["detail"]={"scope":"static deterministic fixture; no stochastic temporal effects","hash_groups":hashes}



def scale_group(g,reference):
    from black_visual_guardian import Guardian
    if g.w==1280:
        low=g; high=Guardian(reference,g.p,1920,1080)
    else:
        high=g; low=Guardian(reference,g.p,1280,720)
    c,d=low.camera(),high.camera()
    if not np.allclose(c[:4],d[:4],atol=1e-5,rtol=0) or not np.allclose(c[4,:2],d[4,:2],atol=1e-6,rtol=0) or not np.array_equal(c[5:],d[5:]):
        raise ValueError("different scene camera/light policy")
    if (low.root/"light_records.raw").read_bytes()!=(high.root/"light_records.raw").read_bytes():
        raise ValueError("different light records")
    metrics,mask=scale_metrics(low.array("display.raw","u1",4)[:,:,:3],high.array("display.raw","u1",4)[:,:,:3])
    g.metric("BVG-SCL-001","resolution consistency coverage",metrics["smooth_fraction"],low=.40,kind="cross_resolution")
    g.metric("BVG-SCL-002","resolution consistency smooth shading",metrics["smooth_bad_fraction"],high=.02,mask=mask,kind="cross_resolution")
    g.metric("BVG-SCL-003","resolution consistency all-pixel error",metrics["all_mae"],high=5,kind="cross_resolution")
    g.results[-1]["detail"]=metrics
