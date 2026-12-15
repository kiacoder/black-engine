"""Sampled far-sun receiver-plane audit, independent of GPU derivatives.
Uses opaque source-triangle normals and the captured atlas. An infinite
receiver-plane extrapolation is a hypothesis, not a visibility ground truth.
"""
import argparse
import json
from pathlib import Path
import numpy as np
from bvg_xray import pick
from verify_bvg_sun_atlas import inside
from visual_guardian_report import digest


def plane_gradient(matrix, normal, size):
    normal = np.asarray(normal, dtype=np.float64)
    plane = np.linalg.inv(matrix)[:3, :3] @ normal
    if not np.isfinite(plane).all() or abs(plane[2]) < 1e-10:
        return None
    return -plane[:2] / plane[2] * np.array([2., -2.]) / size


def tent_replay(atlas, q, gradient, bias, cap=None):
    size = atlas.shape[0]
    texel = (np.asarray(q[:2]) * [1., -1.] * .5 + .5) * size
    t = texel - .5
    lo = np.floor(t).astype(int)
    f = t - lo
    wx = np.array([1-f[0], 2-f[0], 1+f[0], f[0]])
    wy = np.array([1-f[1], 2-f[1], 1+f[1], f[1]])
    result = 0.
    for j in range(4):
        for i in range(4):
            xy = lo + [i-1, j-1]
            stored = atlas[xy[1], xy[0]] if np.all((xy >= 0) & (xy < size)) else 1.
            correction = float(gradient @ (xy + .5 - texel))
            if cap is not None:
                correction = np.clip(correction, -cap, cap)
            result += wx[i]*wy[j]/16 * (q[2] + correction - bias <= stored)
    return float(np.clip(result, 0, 1))


def evaluate(capture, prior, root, manifest, resolution):
    p = Path(capture)
    source = json.loads(Path(prior).read_text(encoding="utf-8"))
    if source["resolution"] != resolution or source["source_manifest_sha256"] != digest(manifest):
        raise ValueError("unmatched prior manifest or resolution")
    if source["capture_shadow_sha256"] != digest(p/"shadow_depth.raw"):
        raise ValueError("unmatched atlas")
    w,h = (1280,720) if resolution == "720p" else (1920,1080)
    u = np.fromfile(p/"shadow_uniform.raw", "<f4").astype("f8")
    if len(u) != 64 or not np.isfinite(u).all() or u[57] != 1:
        raise ValueError("expected finite two-page shadow uniform")
    c = u[:20].reshape(5,4)
    near, far = u[20:36].reshape(4,4), u[40:56].reshape(4,4)
    d = np.fromfile(p/"plane2.raw","<f4").reshape(h,w).astype("f8")
    atlas = np.fromfile(p/"shadow_depth.raw","<f4").reshape(2048,4096)[:,2048:]
    if not np.isfinite(atlas).all() or np.any((atlas < 0)|(atlas > 1)):
        raise ValueError("invalid atlas")
    visibility = np.fromfile(p/"visibility.raw","u1").reshape(h,w,4)[...,0]
    rows = []
    cache = {}
    seen = set()
    if not 1 <= len(source["rows"]) <= 64:
        raise ValueError("sample bounds")
    for row in source["rows"]:
        x,y = row["pixel"]
        if not (0 <= x < w and 0 <= y < h) or (x,y) in seen:
            raise ValueError("bad sample coordinate")
        seen.add((x,y))
        if not 0 < d[y,x] < 1 or visibility[y,x] != row["visibility_code"]:
            raise ValueError("unmatched sample")
        z = c[4,1]/(d[y,x]-c[4,0])
        ray = c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        pos = np.r_[c[0,:3]+ray*z,1.]
        q = pos @ far
        if bool(inside(pos @ near)) or not bool(inside(q)):
            raise ValueError("not a far-only receiver")
        hits = pick(root,manifest,c[0,:3],ray,z,cache)
        # Keep geometric matching uncertainty explicit; distant FP32 depth
        # quantization can exceed the near-camera millimetre tolerance.
        matching = [a for a in hits if a["alpha_mode"]=="OPAQUE" and a["depth_error"]<=.01]
        out = {"pixel":[x,y],"center_ray_clear":row["center_ray_hit"] is None,
               "gpu_visibility":float(visibility[y,x]/255),"matched":False}
        if matching:
            hit = matching[0]
            grad = plane_gradient(far,hit["geometric_normal"],2048)
            if grad is not None:
                out.update(matched=True,asset=hit["asset"],triangle=hit["triangle"],
                           depth_error_m=hit["depth_error"],gradient=grad.tolist(),
                           exceeds_gradient_limit=bool(np.any(abs(grad)>u[59])),
                           no_correction=tent_replay(atlas,q,np.zeros(2),u[56]),
                           capped_plane=tent_replay(atlas,q,grad,u[56],u[59]),
                           exact_plane=tent_replay(atlas,q,grad,u[56]))
        rows.append(out)
    matched = [r for r in rows if r["matched"]]
    groups = {}
    for key,clear in (("clear",True),("blocked",False)):
        subset = [r for r in matched if r["center_ray_clear"]==clear]
        groups[key] = {"count":len(subset)}
        if subset:
            groups[key].update({k:float(np.mean([r[k] for r in subset])) for k in
                ("gpu_visibility","no_correction","capped_plane","exact_plane")})
    return {"scope":__doc__.strip(),"resolution":resolution,"matched":len(matched),
            "samples":len(rows),"match_tolerance_m":.01,
            "gradient_limit":float(u[59]),"bias":float(u[56]),
            "exceeds_limit":sum(r["exceeds_gradient_limit"] for r in matched),
            "max_uncorrected_gpu_error_codes":max((abs(r["no_correction"]-r["gpu_visibility"])*255 for r in matched),default=None),
            "groups":groups,"rows":rows,
            "input_sha256":{f:digest(p/f) for f in ("shadow_depth.raw","shadow_uniform.raw","plane2.raw","visibility.raw")},
            "manifest_sha256":digest(manifest),"prior_sha256":digest(prior)}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("capture","prior","root","manifest","output"):
        p.add_argument(name)
    p.add_argument("--resolution",choices=("720p","1080p"),default="720p")
    a=p.parse_args()
    report=evaluate(a.capture,a.prior,a.root,a.manifest,a.resolution)
    with Path(a.output).open("x",encoding="utf-8") as f:
        json.dump(report,f,indent=2)
    print(json.dumps({k:v for k,v in report.items() if k!="rows"},indent=2))
    raise SystemExit(0 if report["matched"]==report["samples"] else 1)
