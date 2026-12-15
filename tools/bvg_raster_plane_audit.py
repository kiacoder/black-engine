"""Audit per-primitive raster depth slopes against independent mesh normals.

Only samples with source-triangle matches in a sun-tap oracle report are
geometry-certified. Full-frame checks cover attachment validity, not normals.
"""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest


def reconstruct_normal(c,x,y,depth,slopes):
    z=c[4,1]/(depth-c[4,0])
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
    dz=-z*np.asarray(slopes,dtype="f8")/(depth-c[4,0])
    dx=ray*dz[0]+2*c[4,2]*c[1,:3]*z
    dy=ray*dz[1]+2*c[4,3]*c[2,:3]*z
    n=np.cross(dx,dy);length=np.linalg.norm(n)
    if not np.isfinite(length) or length<=1e-14:return None
    return n/length


def evaluate(capture,oracle,resolution):
    p=Path(capture);r=json.loads(Path(oracle).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["visibility_sha256"][-1]!=digest(p/"visibility.raw"):
        raise ValueError("unmatched final candidate")
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    u=np.fromfile(p/"shadow_uniform.raw","<f4").astype("f8")
    if len(u)!=64 or not np.isfinite(u).all() or u[57]!=1 or u[58] not in (4,5):
        raise ValueError("expected native raster-plane policy")
    c=u[:20].reshape(5,4)
    if c[4,1]==0 or c[4,2]<=0 or c[4,3]<=0:raise ValueError("invalid projection")
    depth=np.fromfile(p/"plane2.raw","<f4").reshape(h,w)
    compact=u[58]==5
    a=np.fromfile(p/"raster_plane.raw","<f2" if compact else "<f4").reshape(h,w,4).astype("f4")
    if compact:a[...,:2]/=1024
    if not np.isfinite(depth).all() or not np.isfinite(a).all() or np.any((depth<0)|(depth>1)):
        raise ValueError("nonfinite or invalid depth attachment")
    valid=depth<1
    bad=(valid&(a[...,3]!=1))|((~valid)&(a[...,3]!=0))|(a[...,2]!=0)
    rows=[];seen=set()
    if not 1<=len(r["rows"])<=64:raise ValueError("sample bounds")
    for row in r["rows"]:
        x,y=row["pixel"]
        if not (0<=x<w and 0<=y<h and valid[y,x]) or (x,y) in seen:raise ValueError("bad pixel")
        seen.add((x,y))
        gn=reconstruct_normal(c,x,y,float(depth[y,x]),a[y,x,:2])
        true=np.asarray(row["receiver"]["geometric_normal"],dtype="f8")
        length=np.linalg.norm(true)
        if not np.isfinite(length) or length<1e-10:raise ValueError("invalid source normal")
        dot=None if gn is None else float(np.clip(abs(gn@(true/length)),0,1))
        rows.append({"pixel":[x,y],"source":row["receiver"],"raster_normal":None if gn is None else gn.tolist(),
                     "abs_normal_dot":dot,"angular_error_deg":None if dot is None else float(np.degrees(np.arccos(dot)))})
    angles=[x["angular_error_deg"] for x in rows if x["angular_error_deg"] is not None]
    # One-degree tolerance is diagnostic only; not a shading-normal test.
    failures=sum(x["angular_error_deg"] is None or x["angular_error_deg"]>1 for x in rows)
    return {"scope":__doc__.strip(),"resolution":resolution,"compact":bool(compact),"sampled_pixels":len(rows),
            "valid_depth_pixels":int(valid.sum()),"bad_attachment_pixels":int(bad.sum()),
            "sampled_normal_failures":int(failures),"max_angular_error_deg":max(angles,default=None),
            "mean_angular_error_deg":float(np.mean(angles)) if angles else None,
            "passed":bool(not bad.any() and failures==0),
            "input_sha256":{f:digest(p/f) for f in ("shadow_uniform.raw","plane2.raw","raster_plane.raw","visibility.raw")},
            "oracle_sha256":digest(oracle),"rows":rows}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture");p.add_argument("oracle");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.capture,a.oracle,a.resolution)
    payload=json.dumps(r,indent=2,allow_nan=False)
    with Path(a.output).open("x",encoding="utf-8") as f:f.write(payload)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2))
    raise SystemExit(0 if r["passed"] else 1)
