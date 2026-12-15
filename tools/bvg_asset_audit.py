"""Mesh-space geometry and UV diagnostics. Stretch is reported, not automatically
declared a bug: atlases, tiling and intentionally anisotropic UVs are valid.
"""
import numpy as np
from bvg_xray import mesh,instances
from pathlib import Path
import json

def triangle_metrics(pos,idx,uv,texture_size=None):
    v=pos[idx];e=v[:,1]-v[:,0];f=v[:,2]-v[:,0]
    length=np.linalg.norm(e,axis=1);area2=np.linalg.norm(np.cross(e,f),axis=1)
    scale=np.maximum(length,np.linalg.norm(f,axis=1))
    degenerate=area2<=np.maximum(1e-24,scale**2*1e-10)
    r={"triangles":len(idx),"degenerate":int(degenerate.sum()),"surface_area":float(area2.sum()*.5),"zero_uv_area":None,"constant_uv_triangles":None,"collinear_nonconstant_uv_triangles":None,"zero_uv_surface_fraction":None,"uv_anisotropy_p95":None,"uv_anisotropy_max":None,"uv_metric_space":"texels" if texture_size else "normalized UV"}
    if uv is not None:
        t=uv[idx]*(np.array(texture_size) if texture_size else 1);a=t[:,1]-t[:,0];b=t[:,2]-t[:,0]
        det=a[:,0]*b[:,1]-a[:,1]*b[:,0]
        valid=~degenerate
        uvzero=valid&(abs(det)<1e-14)
        r["zero_uv_area"]=int(uvzero.sum())
        constant=uvzero&(np.max(abs(t-t[:,:1]),axis=(1,2))<1e-8)
        r["constant_uv_triangles"]=int(constant.sum())
        r["collinear_nonconstant_uv_triangles"]=int((uvzero&~constant).sum())
        r["uv_interpretation"]="constant per-triangle sample; inspect material intent" if constant.any() else "no constant UV triangles"
        r["zero_uv_surface_fraction"]=float(area2[uvzero].sum()/max(area2.sum(),1e-30))
        valid&=~uvzero
        if valid.any():
            # Map an orthonormal triangle-plane basis to the UV plane.
            x=length[valid];y=np.sum(e[valid]*f[valid],axis=1)/x;z=area2[valid]/x
            j=np.stack((a[valid]/x[:,None],(b[valid]-a[valid]*(y/x)[:,None])/z[:,None]),axis=2)
            sv=np.linalg.svd(j,compute_uv=False)
            ratio=sv[:,0]/np.maximum(sv[:,1],1e-30)
            r["uv_anisotropy_p95"]=float(np.percentile(ratio,95))
            r["uv_anisotropy_max"]=float(ratio.max())
    return r

def audit(root,manifest,out):
    assets={};boxes=[]
    for i,name,path,offset,scale in instances(root,manifest):
        if name not in assets:
            p,idx,uv,mat=mesh(path)
            a=triangle_metrics(p,idx,uv,mat.get("bvg_base_texture_size"))
            assets[name]={"metrics":a,"bounds":[p.min(0).tolist(),p.max(0).tolist()],"alpha_mode":mat.get("alphaMode","OPAQUE"),"base_texture_size":mat.get("bvg_base_texture_size")}
        b=assets[name]["bounds"];lo=np.array(b[0])*scale+offset;hi=np.array(b[1])*scale+offset
        boxes.append((i,name,lo,hi))
    overlaps=[]
    for j,(i,name,lo,hi) in enumerate(boxes):
        for k,other,low,high in boxes[:j]:
            extent=np.minimum(hi,high)-np.maximum(lo,low)
            if np.all(extent>1e-4):
                overlaps.append({"instances":[k,i],"assets":[other,name],"aabb_overlap_volume":float(np.prod(extent))})
    report={"scope":"unique GLB asset metrics, AABB broadphase candidates only","assets":assets,"instance_count":len(boxes),
            "potential_overlaps":overlaps,"degenerate_triangles":sum(a["metrics"]["degenerate"] for a in assets.values()),
            "zero_uv_area":sum(a["metrics"]["zero_uv_area"] or 0 for a in assets.values()),
            "constant_uv_triangles":sum(a["metrics"]["constant_uv_triangles"] or 0 for a in assets.values()),
            "collinear_nonconstant_uv_triangles":sum(a["metrics"]["collinear_nonconstant_uv_triangles"] or 0 for a in assets.values()),
            "overlap_policy":"broadphase candidates; not validated mesh intersections"}
    Path(out).write_text(json.dumps(report,indent=2,allow_nan=False),encoding="utf-8")
    return report
