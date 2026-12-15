"""Independent orthographic source-mesh tap oracle for far sun shadow filtering.

Only taps inside the actual receiver triangle or a bounded, shared-edge,
near-coplanar receiver patch are classified. Other weight remains unresolved.
Opaque meshes only; no alpha-cutout, raster-edge or full solar disk oracle.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_shadow_geometry import Scene
from verify_bvg_sun_atlas import inside
from visual_guardian_report import digest


def barycentric_depth(tri, xy):
    """FP64 orthographic triangle intersection; returns depth and margin."""
    a,b,c=np.asarray(tri,dtype="f8")
    e,f=b-a,c-a
    det=e[0]*f[1]-e[1]*f[0]
    if abs(det)<1e-14:return None
    v=np.asarray(xy)-a[:2]
    u=(v[0]*f[1]-v[1]*f[0])/det
    w=(e[0]*v[1]-e[1]*v[0])/det
    return float(a[2]+u*e[2]+w*f[2]),float(min(u,w,1-u-w))


def connected_patch(pos,idx,seed,candidate_ids,scale=1.,max_hops=3,plane_tol_m=.001):
    """Only indexed shared edges and near-coplanarity with the seed.
    Never connect a disconnected overlapping surface or a sharp crease.
    """
    seed=int(seed)
    ids=np.unique(np.r_[candidate_ids,seed]).astype(int)
    tri=pos[idx[seed]]
    n=np.cross(tri[1]-tri[0],tri[2]-tri[0])
    length=np.linalg.norm(n)
    if length<1e-14:return [seed]
    n/=length
    t=pos[idx[ids]]
    normals=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
    lengths=np.linalg.norm(normals,axis=1)
    align=np.divide(normals@n,lengths,out=np.zeros_like(lengths),where=lengths>1e-14)
    planar=(np.max(abs((t-tri[0])@n),axis=1)*scale<=plane_tol_m)&(align>=.9999)
    edges={}
    def keys(k):
        a,b,c=map(int,idx[k])
        return ((min(a,b),max(a,b)),(min(b,c),max(b,c)),(min(c,a),max(c,a)))
    for k in ids[planar]:
        for edge in keys(k):edges.setdefault(edge,[]).append(int(k))
    seen={seed};front={seed}
    for _ in range(max_hops):
        new={k for j in front for edge in keys(j) for k in edges.get(edge,[]) if k not in seen}
        seen.update(new);front=new
        if not new:break
    return sorted(seen)


def patch_depth(projected,xy):
    hits=[]
    for k,t in projected.items():
        rec=barycentric_depth(t,xy)
        if rec is not None and rec[1]>=1e-4 and 0<=rec[0]<=1:
            hits.append((k,rec))
    # Multiple projected interiors are ambiguous; never select a convenient hit.
    if len(hits)!=1:return None,None
    k,rec=hits[0]
    return list(rec),int(k)


def projected_nearest(scene,matrix,xy):
    """Independent projected-triangle raster oracle at arbitrary texel centers.
    Group rays spatially to bound the number of per-ray triangle tests.
    """
    xy=np.asarray(xy,dtype="f8")
    n=len(xy);best=np.ones(n);hits=[None]*n
    bins=np.floor((xy+1)*32).astype(int)
    groups={}
    for i,k in enumerate(bins):groups.setdefault(tuple(k),[]).append(i)
    for inst,name,path,offset,scale,_,_ in scene.items:
        pos,idx,_,_,_=scene.cache[path]
        world=pos*scale+offset
        p=world@matrix[:3,:3]+matrix[3,:3]
        pmin,pmax=p.min(0),p.max(0)
        valid=(xy>=pmin[:2]-1e-10).all(1)&(xy<=pmax[:2]+1e-10).all(1)
        if not valid.any() or pmin[2]>1 or pmax[2]<0:continue
        tri=p[idx];lo=tri.min(1);hi=tri.max(1)
        for group in groups.values():
            ids=np.array([i for i in group if valid[i]],dtype=int)
            if not len(ids):continue
            q=xy[ids]
            keep=(lo[:,:2]<=q.max(0)+1e-10).all(1)&(hi[:,:2]>=q.min(0)-1e-10).all(1)&(lo[:,2]<=1)&(hi[:,2]>=0)
            ks=np.flatnonzero(keep)
            if not len(ks):continue
            t=tri[ks];a=t[:,0];e=t[:,1]-a;f=t[:,2]-a
            det=e[:,0]*f[:,1]-e[:,1]*f[:,0]
            nz=abs(det)>1e-14
            inv=np.divide(1.,det,out=np.zeros_like(det),where=nz)
            for i in ids:
                v=xy[i]-a[:,:2]
                u=(v[:,0]*f[:,1]-v[:,1]*f[:,0])*inv
                w=(e[:,0]*v[:,1]-e[:,1]*v[:,0])*inv
                z=a[:,2]+u*e[:,2]+w*f[:,2]
                margin=np.minimum(np.minimum(u,w),1-u-w)
                valid_hit=nz&(margin>=-1e-9)&(z>=0)&(z<best[i])
                candidates=np.flatnonzero(valid_hit)
                if len(candidates):
                    j=candidates[np.argmin(z[candidates])]
                    best[i]=z[j];hits[i]={"instance":inst,"asset":name,"triangle":int(ks[j]),"margin":float(margin[j])}
    return best,hits


def tent_taps(q,size=2048):
    tex=(np.asarray(q[:2])*[1,-1]*.5+.5)*size
    t=tex-.5;lo=np.floor(t).astype(int);f=t-lo
    wx=[1-f[0],2-f[0],1+f[0],f[0]]
    wy=[1-f[1],2-f[1],1+f[1],f[1]]
    for j in range(4):
        for i in range(4):
            xy=lo+[i-1,j-1];weight=float(wx[i]*wy[j]/16)
            if weight>0:yield tuple(map(int,xy)),weight


def classify(receiver,nearest,span,tolerance=.02):
    if receiver is None or receiver[1]<1e-4 or not 0<=receiver[0]<=1:
        return "outside_or_edge"
    gap=(receiver[0]-nearest)*span
    if gap>tolerance:return "blocked"
    if abs(gap)<=tolerance:return "clear"
    return "inconsistent"


def evaluate(base,candidates,audit,root,manifest,resolution,connected=False):
    base=Path(base);candidates=[Path(p) for p in candidates]
    if len(candidates)>8:raise ValueError("candidate limit")
    r=json.loads(Path(audit).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["manifest_sha256"]!=digest(manifest):
        raise ValueError("unmatched manifest/resolution")
    for f,h in r["input_sha256"].items():
        if digest(base/f)!=h:raise ValueError("unmatched audit: "+f)
    for p in candidates:
        for f in ("camera.raw","plane0.raw","plane1.raw","plane2.raw","shadow_depth.raw","point_depth.raw","emission.raw","light_records.raw"):
            if digest(base/f)!=digest(p/f):raise ValueError("unmatched candidate: "+f)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    u=np.fromfile(base/"shadow_uniform.raw","<f4").astype("f8")
    if len(u)!=64 or not np.isfinite(u).all() or u[57]!=1:raise ValueError("invalid uniform")
    m=u[40:56].reshape(4,4);c=u[:20].reshape(5,4);span=1/np.linalg.norm(m[:3,2])
    for p in candidates:
        v=np.fromfile(p/"shadow_uniform.raw","<f4").astype("f8")
        if len(v)!=64 or not np.array_equal(u[:58],v[:58]):raise ValueError("unmatched shadow projection or bias")
    atlas=np.fromfile(base/"shadow_depth.raw","<f4").reshape(2048,4096)[:,2048:]
    if not np.isfinite(atlas).all() or np.any((atlas<0)|(atlas>1)):raise ValueError("invalid atlas")
    depth=np.fromfile(base/"plane2.raw","<f4").reshape(h,w).astype("f8")
    vis=[np.fromfile(p/"visibility.raw","u1").reshape(h,w,4)[...,0] for p in [base]+candidates]
    scene=Scene(Path(root),Path(manifest));items={i:(name,path,off,scale) for i,name,path,off,scale,_,_ in scene.items}
    rows=[];unique={}
    if not 1<=len(r["rows"])<=64:raise ValueError("sample bounds")
    # Resolve exact source triangle by stored instance and triangle; previous
    # audit identifies the asset but not instance, so re-pick camera geometry.
    from bvg_xray import pick
    cache={};projection_cache={};seen=set()
    for row in r["rows"]:
        if not row["matched"]:continue
        x,y=row["pixel"]
        if not (0<=x<w and 0<=y<h and 0<depth[y,x]<1) or (x,y) in seen:raise ValueError("bad pixel")
        seen.add((x,y))
        z=c[4,1]/(depth[y,x]-c[4,0])
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        world=np.r_[c[0,:3]+ray*z,1.]
        q=world@m
        if bool(inside(world@u[20:36].reshape(4,4))) or not bool(inside(q)):raise ValueError("not far-only")
        picks=pick(root,manifest,c[0,:3],ray,z,cache)
        hit=next((x for x in picks if x["alpha_mode"]=="OPAQUE" and x["depth_error"]<=.01 and x["asset"]==row["asset"] and x["triangle"]==row["triangle"]),None)
        if hit is None:raise ValueError("receiver identity changed")
        _,path,off,scale=items[hit["instance_id"]]
        pos,idx,_,_,_=scene.cache[path]
        tri=(pos[idx[hit["triangle"]]]*scale+off)@m[:3,:3]+m[3,:3]
        patch={hit["triangle"]:tri}
        if connected:
            key=hit["instance_id"]
            if key not in projection_cache:
                pp=(pos*scale+off)@m[:3,:3]+m[3,:3]
                tt=pp[idx]
                projection_cache[key]=(pp,tt.min(1),tt.max(1))
            pp,lo,hi=projection_cache[key]
            # Limit candidate triangles to a local footprint (4 texels plus
            # conservative padding to retain short connecting edge paths).
            pad=8./2048
            ids=np.flatnonzero((lo[:,:2]<=q[:2]+pad).all(1)&(hi[:,:2]>=q[:2]-pad).all(1))
            if len(ids)<=4096:
                patch={k:pp[idx[k]] for k in connected_patch(pos,idx,hit["triangle"],ids,scale)}
        taps=[]
        for (tx,ty),weight in tent_taps(q):
            t={"texel":[tx,ty],"weight":weight}
            if 0<=tx<2048 and 0<=ty<2048:
                xy=np.array([2*(tx+.5)/2048-1,1-2*(ty+.5)/2048])
                unique.setdefault((tx,ty),xy)
                if connected:
                    rec,k=patch_depth(patch,xy)
                    t["receiver"]=rec;t["receiver_triangle"]=k
                else:
                    rec=barycentric_depth(tri,xy)
                    t["receiver"]=list(rec) if rec else None
                    t["receiver_triangle"]=hit["triangle"]
                t["atlas_depth"]=float(atlas[ty,tx])
            taps.append(t)
        rows.append({"pixel":[x,y],"receiver":hit,"patch_triangles":list(patch),"visibility":[int(v[y,x]) for v in vis],"taps":taps})
    if not rows or not unique:raise ValueError("no eligible tap evidence")
    keys=list(unique);nearest,hits=projected_nearest(scene,m,np.array([unique[k] for k in keys]))
    exact={k:(float(v),hit) for k,v,hit in zip(keys,nearest,hits)}
    totals={k:0. for k in ("clear","blocked","outside_or_edge","inconsistent")}
    errs=[];outside_interval=[0]*len(vis);interval_errors=[0.]*len(vis);unclassified_pixels=0
    for row in rows:
        counts=dict.fromkeys(totals,0.)
        for t in row["taps"]:
            k=tuple(t["texel"])
            if k not in exact:kind="outside_or_edge"
            else:
                z,hit=exact[k];t["mesh_depth"]=z;t["caster"]=hit
                err=abs(t["atlas_depth"]-z)*span;t["atlas_error_m"]=err
                if hit is None or hit["margin"]>=1e-4:errs.append(err)
                kind=classify(t["receiver"],z,span)
                if hit and hit["margin"]<1e-4:kind="outside_or_edge"
                if connected and kind=="clear":
                    # A different close caster is ambiguous, not evidence of
                    # clearance, even when it falls within depth tolerance.
                    same=hit and hit["instance"]==row["receiver"]["instance_id"] and hit["triangle"]==t["receiver_triangle"]
                    if not same:kind="outside_or_edge"
            t["class"]=kind;counts[kind]+=t["weight"];totals[kind]+=t["weight"]
        lo=counts["clear"];hi=1-counts["blocked"]
        unclassified_pixels+=int(lo+counts["blocked"]<=1e-12)
        row["weight_by_class"]=counts;row["visibility_interval"]=[lo,hi]
        for j,v in enumerate(row["visibility"]):
            e=max(lo-v/255,v/255-hi,0)
            outside_interval[j]+=e>1/255;interval_errors[j]+=e
    return {"scope":__doc__.strip(),"resolution":resolution,"connected_patch":connected,"sampled_pixels":len(rows),"unique_taps":len(keys),"unclassified_pixels":unclassified_pixels,
            "weight_by_class":{k:v/len(rows) for k,v in totals.items()},
            "atlas_comparisons":len(errs),"atlas_errors_over_2cm":int(sum(e>.02 for e in errs)),"atlas_max_error_m":max(errs,default=None),
            "captures":[str(base)]+[str(p) for p in candidates],"outside_interval_pixels":outside_interval,
            "mean_interval_error": [x/len(rows) for x in interval_errors],
            "asset_sha256":scene.assets,"manifest_sha256":digest(manifest),"audit_sha256":digest(audit),
            "visibility_sha256":[digest(p/"visibility.raw") for p in [base]+candidates],"rows":rows}


def report_passed(report):
    """Sampled consistency gate, never a full shadow-quality certificate."""
    return bool(report["atlas_comparisons"]>0
                and report["atlas_errors_over_2cm"]==0
                and report["sampled_pixels"]>0
                and report["unclassified_pixels"]==0
                and report["weight_by_class"]["inconsistent"]<=1e-12
                and report["outside_interval_pixels"][-1]==0)


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("base");p.add_argument("audit");p.add_argument("--candidate",action="append",default=[])
    p.add_argument("--root",required=True);p.add_argument("--manifest",required=True)
    p.add_argument("--resolution",choices=("720p","1080p"),default="720p");p.add_argument("--output",required=True)
    p.add_argument("--connected-patch",action="store_true")
    a=p.parse_args();r=evaluate(a.base,a.candidate,a.audit,a.root,a.manifest,a.resolution,a.connected_patch)
    r["passed"]=report_passed(r)
    payload=json.dumps(r,indent=2,allow_nan=False)
    with Path(a.output).open("x",encoding="utf-8") as f:f.write(payload)
    print(json.dumps({k:v for k,v in r.items() if k not in ("rows","asset_sha256")},indent=2),flush=True)
    raise SystemExit(0 if r["passed"] else 1)
