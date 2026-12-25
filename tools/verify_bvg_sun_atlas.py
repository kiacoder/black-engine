"""Verify optional second sun page, unchanged near path, and sampled mesh depths.

A sampled static scene audit, not a proof of alpha-cutout, LOD, filter,
or dynamic cascade correctness. Raw center-ray visibility is compared as
diagnostic context, not equated to filtered coverage.
"""
import argparse,json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_shadow_geometry import Scene
from visual_guardian_report import digest

def receiver_positions(c,d):
    y,x=np.mgrid[:d.shape[0],:d.shape[1]]
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    z=c[4,1]/(np.where(d<1,d,.999999)-c[4,0])
    pos=c[0,:3]+ray*z[...,None]
    return np.concatenate((pos,np.ones((*d.shape,1))),2)

def inside(q):
    return (q[...,0]>=-1)&(q[...,0]<1)&(q[...,1]>-1)&(q[...,1]<=1)&(q[...,2]>=0)&(q[...,2]<=1)

def run(reference,capture,root,manifest,resolution,output,samples=32):
    if not 1<=samples<=64:raise ValueError("sample bounds")
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    a,b=Path(reference),Path(capture);output=Path(output)
    for f in ("camera.raw","plane0.raw","plane1.raw","plane2.raw","point_depth.raw","emission.raw","light_records.raw"):
        if digest(a/f)!=digest(b/f):raise ValueError("unmatched input "+f)
    u=np.fromfile(b/"shadow_uniform.raw","<f4").astype("f8")
    old=np.fromfile(a/"shadow_uniform.raw","<f4").astype("f8")
    if len(u)!=64 or len(old)!=64 or u[57]!=1 or old[57]!=0 or not np.array_equal(old[:40],u[:40]):
        raise ValueError("unmatched near projection")
    near,far=u[20:36].reshape(4,4),u[40:56].reshape(4,4)
    if not np.isfinite(u).all():raise ValueError("nonfinite metadata")
    atlas=np.fromfile(b/"shadow_depth.raw","<f4").reshape(2048,4096)
    if not np.isfinite(atlas).all() or np.any((atlas<0)|(atlas>1)):raise ValueError("invalid atlas")
    if not np.array_equal(atlas[:,:2048],np.fromfile(a/"shadow_depth.raw","<f4").reshape(2048,2048)):raise ValueError("near atlas differs")
    d=np.fromfile(b/"plane2.raw","<f4").reshape(h,w)
    pos=receiver_positions(u[:20].reshape(5,4),d)
    qn=pos@near;qf=pos@far;valid=d<1
    n=valid&inside(qn);f=valid&~n&inside(qf);outside=valid&~n&~f
    av=np.fromfile(a/"visibility.raw","u1").reshape(h,w,4)[...,0]
    bv=np.fromfile(b/"visibility.raw","u1").reshape(h,w,4)[...,0]
    # FP32 reconstruction may differ at exact page boundaries.
    # Keep boundary ambiguity separate, don't silently ignore interior changes.
    margin=np.minimum(np.min(abs(abs(qn[...,:2])-1),axis=2),np.minimum(abs(qn[...,2]),abs(qn[...,2]-1)))
    near_change=n&(av!=bv);unambiguous=near_change&(margin>1e-4)
    yy,xx=np.nonzero(f)
    if not len(xx):raise ValueError("no second-page receivers")
    scene=Scene(Path(root),Path(manifest));inverse=np.linalg.inv(far)
    sun=np.fromfile(b/"camera.raw","<f4").reshape(48,4)[5,:3].astype("f8")
    sun/=np.linalg.norm(sun)
    rows=[];texels={};span=float(np.linalg.norm((np.array([0,0,1,1])@inverse-np.array([0,0,0,1])@inverse)[:3]))
    for k in np.linspace(0,len(xx)-1,min(samples,len(xx)),dtype=int):
        x,y=int(xx[k]),int(yy[k]);p=pos[y,x,:3]
        z,hit=scene.nearest(p+sun*.15,sun,span+100)
        t=(qf[y,x,:2]*[1,-1]*.5+.5)*2048-.5;origin=np.floor(t).astype(int)-1
        rows.append({"pixel":[x,y],"visibility_code":int(bv[y,x]),"center_ray_hit":hit,"center_ray_distance":z if hit else None})
        # Test all distinct in-page tap centers used by the tent filter.
        for dy in range(4):
            for dx in range(4):
                tx,ty=map(int,origin+[dx,dy])
                if not 0<=tx<2048 or not 0<=ty<2048 or (tx,ty) in texels:continue
                qx=2*(tx+.5)/2048-1;qy=1-2*(ty+.5)/2048
                o=(np.array([qx,qy,0,1])@inverse)[:3]
                end=(np.array([qx,qy,1,1])@inverse)[:3]
                direction=(end-o)/span
                exact,source=scene.nearest(o,direction,span)
                stored=float(atlas[ty,tx+2048])*span
                error=abs(exact-stored)
                ambiguous=bool(source and source["barycentric_margin"]<1e-4)
                texels[(tx,ty)]={"xy":[tx,ty],"source":source,"atlas_depth_m":stored,"mesh_depth_m":exact,"error_m":error,"edge_ambiguous":ambiguous}
    tx=list(texels.values());good=[v for v in tx if not v["edge_ambiguous"]]
    clear=[v["visibility_code"] for v in rows if v["center_ray_hit"] is None]
    blocked=[v["visibility_code"] for v in rows if v["center_ray_hit"] is not None]
    report={"scope":__doc__,"resolution":resolution,"near_pixels":int(n.sum()),"secondary_pixels":int(f.sum()),
            "outside_both":int(outside.sum()),"near_changed":int(near_change.sum()),"near_changed_unambiguous":int(unambiguous.sum()),
            "secondary_changed":int((f&(av!=bv)).sum()),"secondary_visibility_mean":float(bv[f].mean()/255),
            "secondary_footprint_m":[float(2/np.linalg.norm(far[:3,k])) for k in range(2)],
            "sampled_clear_center_rays":len(clear),"sampled_blocked_center_rays":len(blocked),
            "clear_mean_visibility":float(np.mean(clear)/255) if clear else None,"blocked_mean_visibility":float(np.mean(blocked)/255) if blocked else None,
            "unique_tap_centers":len(tx),"unambiguous_taps":len(good),"tap_errors_over_2cm":sum(v["error_m"]>.02 for v in good),
            "max_tap_error_m":max((v["error_m"] for v in good),default=None),"rows":rows,"texels":tx,
            "source_manifest_sha256":digest(manifest),"capture_shadow_sha256":digest(b/"shadow_depth.raw")}
    output.mkdir(exist_ok=False,parents=True)
    (output/"report.json").write_text(json.dumps(report,indent=2))
    Image.fromarray(np.uint8(f)*255).save(output/"secondary_coverage.png")
    print(json.dumps({k:v for k,v in report.items() if k not in ("rows","texels")},indent=2),flush=True)
    return 0 if not outside.any() and not unambiguous.any() and good and report["tap_errors_over_2cm"]==0 else 1
if __name__=="__main__":
    with cli_failures("verify_bvg_sun_atlas"):
        p=argparse.ArgumentParser(description=__doc__);p.add_argument("reference");p.add_argument("capture");p.add_argument("root");p.add_argument("manifest");p.add_argument("output")
        p.add_argument("--resolution",choices=("720p","1080p"),default="720p");p.add_argument("--samples",type=int,default=32)
        a=parse_cli(p,"verify_bvg_sun_atlas");raise SystemExit(run(a.reference,a.capture,a.root,a.manifest,a.resolution,a.output,a.samples))
