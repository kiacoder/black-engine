"""Independent, sampled local-light receiver/caster geometry oracle.

Replays existing local shadow PCF, raster-derived slope and metric bias
hypotheses; uses opaque triangle intersections for classified tap truth.
A candidate is not a confirmed defect unless a classified tap disagrees.
Unresolved receiver edges, close distinct casters and atlas mismatches are
reported separately. No alpha-cutout or full area-emitter integration proof.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_shadow_geometry import Scene,taps,texel_ray,BASIS,triangle_hit,NEAR,GUARD
from bvg_sun_tap_oracle import connected_patch
from bvg_raster_plane_audit import reconstruct_normal
from bvg_xray import pick
from bvg_native_oracle import brdf
from bvg_oracle import unit
from visual_guardian_report import digest

VARIANTS=("existing","raster_slope","raster_metric","mesh_metric","guarded_metric_cap")


def tap_replay(q,n,radius,face,xy,stored,metric=False,tile=130):
    z=abs(q[face//2]);A=radius/(radius-NEAR)
    center=(.5+(BASIS[face]@q)*[1,-1]/(2*z*GUARD))*tile-.5
    pd=float(n@q);threshold=.001*max(np.linalg.norm(q),.0001)
    t=np.clip(abs(pd)/threshold,0,1);fade=t*t*(3-2*t)
    grad=np.zeros(2) if pd==0 else -A*NEAR*2*GUARD*(BASIS[face]@n)*[1,-1]/(np.sign(pd)*max(abs(pd),threshold)*tile)
    corrected=A*(1-NEAR/z)+np.clip(grad@(np.array(xy)-center),-.002,.002)*fade
    bias=.00035
    if metric is True or (metric=='cap' and n@n>.5 and abs(pd)>=threshold and abs(grad@(np.array(xy)-center))<=.002):
        tapz=A*NEAR/max(A-corrected,1e-6)
        candidate=max(0,A*NEAR*(1/max(NEAR,tapz-.005)-1/tapz))
        bias=min(bias,candidate) if metric=='cap' else candidate
    return bool(corrected-bias<=stored)


def local_class(receiver,nearest,caster,instance,triangle,atlas_z,tolerance=.02):
    if receiver is None or caster is None:return "unresolved"
    if caster["barycentric_margin"]<1e-4:return "unresolved"
    if abs(atlas_z-nearest)>max(.02,.002*nearest):return "atlas_mismatch"
    gap=receiver-nearest
    if gap>tolerance:return "blocked"
    if abs(gap)<=tolerance and caster["instance"]==instance and caster["triangle"]==triangle:return "clear"
    return "unresolved"


def select_pairs(report,count):
    bins={}
    for r in report["rows"]:
        if r["class"]!="direct_dominated":continue
        x,y=r["pixel"];bins.setdefault((x//160,y//90),[]).append(r)
    ranked=sorted(bins.items(),key=lambda kv:(-len(kv[1]),kv[0]))
    return [max(rows,key=lambda x:x["delta_proxy"]) for _,rows in ranked[:count]]


def evaluate(capture,attribution,root,manifest,resolution,pairs=8,replay=None):
    if not 1<=pairs<=16:raise ValueError("pair count 1..16")
    cap=Path(capture);r=json.loads(Path(attribution).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["target_hdr_sha256"]!=digest(cap/"plane3.raw"):raise ValueError("attribution target mismatch")
    for f,h in r["source_sha256"].items():
        if f not in ("plane3.raw","visibility.raw") and digest(cap/f)!=h:raise ValueError("source mismatch "+f)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    if c[47,0]!=4:raise ValueError("expected area policy 4")
    u=np.fromfile(cap/"shadow_uniform.raw","<f4")
    if len(u)!=64 or u[58] not in (4,5):raise ValueError("expected raster plane capture")
    d=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w).astype("f8")
    n=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4).astype("f8")
    base=np.fromfile(cap/"plane0.raw","u1").reshape(h,w,4).astype("f8")/255
    slopes=np.fromfile(cap/"raster_plane.raw","<f2" if u[58]==5 else "<f4").reshape(h,w,4).astype("f8")
    if u[58]==5:slopes[...,:2]/=1024
    atlas=np.fromfile(cap/"point_depth.raw","<f4").reshape(2080,3120).astype("f8")
    records=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    if not 1<=len(records)<=16 or any(not np.isfinite(x).all() for x in (c,d,n,slopes,atlas,records)):raise ValueError("invalid input")
    if np.any((atlas<0)|(atlas>1)):raise ValueError("invalid atlas")
    scene=Scene(root,manifest);cache={};rays={}
    items={i:(name,path,off,scale) for i,name,path,off,scale,_,_ in scene.items}
    def reconstruct(y,x):
        z=c[4,1]/(min(d[y,x],.999999)-c[4,0])
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        return c[0,:3]+ray*z,z,ray
    def old_normal(y,x,pos,z):
        p0,z0,_=reconstruct(y,x&~1);p1,z1,_=reconstruct(y,min((x&~1)+1,w-1))
        p2,z2,_=reconstruct(y&~1,x);p3,z3,_=reconstruct(min((y&~1)+1,h-1),x)
        dx=p1-p0;dy=p3-p2;ddx=z1-z0;ddy=z3-z2
        if max(abs(ddx),abs(ddy))>max(.04,z*.025):
            sx=1-2*(x&1);sy=1-2*(y&1)
            px=x-sx;py=y-sy
            if 0<=px<w and d[y,px]<1:
                p,t,_=reconstruct(y,px);alt=(z-t)*sx
                if abs(alt)<abs(ddx):ddx=alt;dx=(pos-p)*sx
            if 0<=py<h and d[py,x]<1:
                p,t,_=reconstruct(py,x);alt=(z-t)*sy
                if abs(alt)<abs(ddy):ddy=alt;dy=(pos-p)*sy
        g=np.cross(dx,dy);l=np.linalg.norm(g)
        return g/l if l>=1e-7 and max(abs(ddx),abs(ddy))<=max(.04,z*.025) else np.zeros(3)
    def light_samples(pos,ray,normal,material,rough):
        result=[]
        for i,(pr,ci) in enumerate(records):
            ds=np.sum((pr[:3]-pos)**2)
            if not 1e-8<=ds<pr[3]**2 or ci[3]<=0:continue
            fall=max(0,1-(ds/pr[3]**2)**2)
            ss=[]
            for k in range(4):
                light=pr[:3]+np.array([(1 if k&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if k&2 else -1)*c[47,2]/np.sqrt(3)])
                delta=light-pos;ds2=delta@delta
                if ds2<1e-8 or delta[1]<=0 or normal@delta<=0:continue
                l=delta/np.sqrt(ds2);inc=ci[:3]*(.25*ci[3]*fall**2*l[1]/max(ds2,.01))
                energy=brdf(material[None,:3],material[None,3],normal[None],np.array([rough]),unit(-ray[None]),l[None],inc[None])[0]
                value=float(energy@np.array([.2126,.7152,.0722]))
                if value>0:ss.append((k,light,value))
            if ss:result.append((sum(x[2] for x in ss),i,float(pr[3]+.65),ss))
        return sorted(result,key=lambda x:(-x[0],x[1]))
    rows=[];skipped=[];selected=select_pairs(r,pairs)
    if replay:
        rr=json.loads(Path(replay).read_text(encoding="utf-8-sig"))
        if rr["attribution_sha256"]!=digest(attribution) or rr["target_hdr_sha256"]!=digest(cap/"plane3.raw") or rr["resolution"]!=resolution:
            raise ValueError("unmatched replay selection")
        known={tuple(x["pixel"]):x for x in r["rows"] if x["class"]=="direct_dominated"}
        selected=[]
        for row in sorted(rr["rows"],key=lambda q:-max((t["change"] for t in q["targets"]),default=0)):
            if not row["targets"]:continue
            k=tuple(row["pixel"])
            if k not in known or known[k]["outward_pixel"]!=row["outward_pixel"]:raise ValueError("replay pair mismatch")
            selected.append(row)
            if len(selected)>=pairs:break
        if not selected:raise ValueError("no changed replay targets")

    for pair in selected:
        targets=[(t["role"],int(t["light"])) for t in pair["targets"]] if replay else [(k,None) for k in ("pixel","outward_pixel")]
        for role,light_id in targets:
            if role not in ("pixel","outward_pixel"):raise ValueError("invalid role")
            x,y=map(int,pair[role])
            if not 0<=x<w or not 0<=y<h or d[y,x]>=1:raise ValueError("invalid sample")
            pos,z,ray=reconstruct(y,x);norm=unit(n[y,x,:3][None])[0]
            ls=light_samples(pos,ray,norm,base[y,x],n[y,x,3])
            if light_id is not None:ls=[item for item in ls if item[1]==light_id]
            if not ls:skipped.append({"pixel":[x,y],"reason":"no supported area light"});continue
            hits=pick(root,manifest,c[0,:3],ray,z,cache)
            hit=next((v for v in hits if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002),None)
            if hit is None:skipped.append({"pixel":[x,y],"reason":"no opaque mesh match"});continue
            _,path,off,scale=items[hit["instance_id"]];vertices,idx,_,_,_=scene.cache[path]
            truth=np.array(hit["geometric_normal"]);old=old_normal(y,x,pos,z)
            raster=reconstruct_normal(c[:5],x,y,d[y,x],slopes[y,x,:2])
            if raster is None or slopes[y,x,3]!=1:skipped.append({"pixel":[x,y],"reason":"invalid raster normal"});continue
            # Find a small connected planar receiver patch, using a local AABB.
            local=(pos-off)/scale;t=vertices[idx];pad=.35/scale
            ids=np.flatnonzero((t.min(1)<=local+pad).all(1)&(t.max(1)>=local-pad).all(1))
            ids=connected_patch(vertices,idx,hit["triangle"],ids,scale,max_hops=4) if len(ids)<=4096 else [hit["triangle"]]
            patch=vertices[idx[ids]]*scale+off
            total,i,radius,ss=ls[0];trows=[]
            for k,light,value in ss:
                q=pos-light;face,coords=taps(q,130);slot=i*6+face
                A=radius/(radius-NEAR)
                for xy,weight in coords:
                    if weight<=1e-10:continue
                    raytap=texel_ray(face,xy,130)
                    # Reject any overlapping receiver interiors.
                    candidates=[]
                    for j,tri in enumerate(patch):
                        v=triangle_hit(tri[None],light,raytap,NEAR,radius)
                        if v is not None and v[2]>=1e-4:candidates.append((v[0],ids[j]))
                    rec,recid=candidates[0] if len(candidates)==1 else (None,None)
                    key=(i,k,face,*map(int,xy))
                    if key not in rays:rays[key]=scene.nearest(light,raytap,radius)
                    nearest,caster=rays[key]
                    stored=float(atlas[slot//12*260+(k>>1)*130+xy[1],slot%12*260+(k&1)*130+xy[0]])
                    az=A*NEAR/(A-stored)
                    cls=local_class(rec,nearest,caster,hit["instance_id"],recid,az)
                    decisions=[tap_replay(q,g,radius,face,xy,stored,metric) for g,metric in ((old,False),(raster,False),(raster,True),(truth,True),(old,'cap'))]
                    trows.append({"light_sample":k,"face":face,"texel":list(map(int,xy)),"weight":weight,
                                  "radiance_weight":value*weight,"receiver_z":rec,"receiver_triangle":recid,"mesh_z":nearest,
                                  "atlas_z":az,"caster":caster,"class":cls,"lit":dict(zip(VARIANTS,decisions))})
            rows.append({"pixel":[x,y],"role":role,"pair":pair["pixel"],"asset":hit["asset"],"receiver":hit,
                         "patch_triangles":ids,"light":i,"light_unshadowed_luma":total,"all_light_unshadowed_luma":sum(x[0] for x in ls),
                         "old_normal_dot":float(abs(old@truth)),"raster_normal_dot":float(abs(raster@truth)),"taps":trows})
    if not rows:raise ValueError("no qualified receivers")
    all_taps=[t for row in rows for t in row["taps"]]
    classes={k:sum(t["class"]==k for t in all_taps) for k in ("clear","blocked","unresolved","atlas_mismatch")}
    weights={k:sum(t["radiance_weight"] for t in all_taps if t["class"]==k) for k in classes}
    metrics={}
    for variant in VARIANTS:
        fl=[t for t in all_taps if t["class"]=="blocked" and t["lit"][variant]]
        fs=[t for t in all_taps if t["class"]=="clear" and not t["lit"][variant]]
        metrics[variant]={"false_lit_taps":len(fl),"false_shadow_taps":len(fs),
                          "false_lit_radiance_weight":sum(t["radiance_weight"] for t in fl),
                          "false_shadow_radiance_weight":sum(t["radiance_weight"] for t in fs)}
    return {"scope":__doc__.strip(),"resolution":resolution,"selected_pairs":len(selected),"replay_sha256":digest(replay) if replay else None,"matched_receivers":len(rows),
            "skipped":skipped,"unique_rays":len(rays),"tap_counts":classes,"tap_radiance_weights":weights,"variants":metrics,
            "manifest_sha256":digest(manifest),"attribution_sha256":digest(attribution),"asset_sha256":scene.assets,
            "input_sha256":{f:digest(cap/f) for f in ("camera.raw","plane0.raw","plane1.raw","plane2.raw","raster_plane.raw","point_depth.raw","light_records.raw")},
            "rows":rows}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture");p.add_argument("attribution");p.add_argument("--root",required=True);p.add_argument("--manifest",required=True)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--pairs",type=int,default=8);p.add_argument("--replay");p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.capture,a.attribution,Path(a.root),Path(a.manifest),a.resolution,a.pairs,a.replay)
    payload=json.dumps(r,indent=2,allow_nan=False)
    with Path(a.output).open("x",encoding="utf-8") as f:f.write(payload)
    print(json.dumps({k:v for k,v in r.items() if k not in ("rows","asset_sha256","input_sha256")},indent=2),flush=True)
