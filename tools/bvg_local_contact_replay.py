"""FP64 contact-pair decomposition and local-shadow counterfactual replay.

Requires matched attribution and GI-zero direct reference. Classifies contrast
into sun BRDF, local unoccluded BRDF and local visibility; replay hypotheses
are not ground truth and must be checked against source geometry.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_native_oracle import brdf,point_visibility
from bvg_oracle import unit
from visual_guardian_report import digest
from bvg_lighting import LUMA


def evaluate(capture,control,attribution,resolution):
    cap,control=Path(capture),Path(control)
    r=json.loads(Path(attribution).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["target_hdr_sha256"]!=digest(cap/"plane3.raw") or r["control_hdr_sha256"]!=digest(control/"plane3.raw"):
        raise ValueError("unmatched control or target")
    for f,h in r["source_sha256"].items():
        if f not in ("plane3.raw","visibility.raw") and digest(cap/f)!=h:raise ValueError("source mismatch "+f)
    for f in ("plane0.raw","plane1.raw","plane2.raw","point_depth.raw","light_records.raw","emission.raw"):
        if digest(cap/f)!=digest(control/f):raise ValueError("control mismatch "+f)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4)
    c0=c.copy();c0[46,0]=0
    if not np.array_equal(c0,cc) or c[47,0]!=4:raise ValueError("expected matched GI-zero area policy 4")
    u=np.fromfile(cap/"shadow_uniform.raw","<f4")
    if len(u)!=64 or u[58] not in (4,5):raise ValueError("expected raster plane capture")
    d=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w).astype("f8")
    n0=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4).astype("f8")
    a=np.fromfile(cap/"plane0.raw","u1").reshape(h,w,4).astype("f8")/255
    slopes=np.fromfile(cap/"raster_plane.raw","<f2" if u[58]==5 else "<f4").reshape(h,w,4).astype("f8")
    if u[58]==5:slopes[...,:2]/=1024
    atlas=np.fromfile(cap/"point_depth.raw","<f4").reshape(2080,3120)
    records=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    if not 1<=len(records)<=16 or any(not np.isfinite(x).all() for x in (d,n0,slopes,atlas,records)):raise ValueError("invalid input")
    if np.any((atlas<0)|(atlas>1)):raise ValueError("invalid atlas")
    pairs=[p for p in r["rows"] if p["class"]=="direct_dominated"]
    if not pairs:raise ValueError("no direct-dominated pairs")
    xy=np.unique(np.array([p[k] for p in pairs for k in ("pixel","outward_pixel")],dtype=int),axis=0)
    x,y=xy.T
    if np.any(x<0) or np.any(x>=w) or np.any(y<0) or np.any(y>=h) or np.any(d[y,x]>=1):raise ValueError("invalid pixel")
    def reconstruct(yy,xx):
        z=c[4,1]/(np.where(d[yy,xx]<1,d[yy,xx],.999999)-c[4,0])
        ray=c[3,:3]+((xx+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((yy+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
        return c[0,:3]+ray*z[:,None],z,ray
    pos,z,ray=reconstruct(y,x)
    p0,z0,_=reconstruct(y,x&~1);p1,z1,_=reconstruct(y,(x&~1)+1)
    p2,z2,_=reconstruct(y&~1,x);p3,z3,_=reconstruct((y&~1)+1,x)
    dx=p1-p0;dy=p3-p2;ddx=z1-z0;ddy=z3-z2
    limit=np.maximum(.04,z*.025);bad=np.maximum(abs(ddx),abs(ddy))>limit
    for ax,coord,derivative,gradient,bound in ((0,x,ddx,dx,w),(1,y,ddy,dy,h)):
        sign=1-2*(coord&1);other=coord-sign
        ids=np.flatnonzero(bad&(other>=0)&(other<bound))
        if not len(ids):continue
        yy=y[ids] if ax==0 else other[ids];xx=other[ids] if ax==0 else x[ids]
        pp,zz,_=reconstruct(yy,xx);alt=(z[ids]-zz)*sign[ids]
        keep=(d[yy,xx]<1)&(abs(alt)<abs(derivative[ids]));ix=ids[keep]
        derivative[ix]=alt[keep];gradient[ix]=(pos[ix]-pp[keep])*sign[ix,None]
    g=np.cross(dx,dy);length=np.sum(g*g,axis=1);dz=np.maximum(abs(ddx),abs(ddy))
    ambiguous=(abs(dz-limit)<1e-5)|(abs(length-1e-14)<1e-15)
    g=unit(g);g[(dz>limit)|(length<1e-14)]=0
    dd=-z[:,None]*slopes[y,x,:2]/(d[y,x]-c[4,0])[:,None]
    rx=ray*dd[:,0,None]+2*c[4,2]*c[1,:3]*z[:,None]
    ry=ray*dd[:,1,None]+2*c[4,3]*c[2,:3]*z[:,None]
    rg=unit(np.cross(rx,ry))
    if np.any(slopes[y,x,3]!=1) or np.any(np.linalg.norm(rg,axis=1)<.5):raise ValueError("invalid raster plane")
    base,metal,rough=a[y,x,:3],a[y,x,3],n0[y,x,3]
    normal=unit(n0[y,x,:3]);view=unit(-ray)
    sun=np.fromfile(cap/"visibility.raw","u1").reshape(h,w,4)[y,x,0].astype("f8")/255
    control_sun=np.fromfile(control/"visibility.raw","u1").reshape(h,w,4)[y,x,0].astype("f8")/255
    if not np.array_equal(sun,control_sun):raise ValueError("sampled sun mismatch")
    sunlight=brdf(base,metal,normal,rough,view,np.broadcast_to(c[5,:3],normal.shape),c[6,:3]*c[6,3])*sun[:,None]
    em=np.fromfile(cap/"emission.raw","<f2").reshape(h,w,4)[y,x].astype("f8")
    if np.any(em[:,3]>1):raise ValueError("leaf sample unsupported")
    unshadowed=np.zeros_like(sunlight);local=[np.zeros_like(sunlight) for _ in range(3)]
    light_delta=np.zeros((len(x),len(records),2))
    denom=np.maximum(base@LUMA,.035)
    for i,(pr,ci) in enumerate(records):
        delta=pr[:3]-pos;d2=np.sum(delta*delta,axis=1)
        active=(d2<pr[3]**2)&(d2>=1e-8)&(ci[3]>0)
        for k in range(4):
            offset=np.array([(1 if k&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if k&2 else -1)*c[47,2]/np.sqrt(3)])
            sd=pr[:3]+offset-pos;ds=np.sum(sd*sd,axis=1)
            ids=np.flatnonzero(active&(ds>=1e-8)&(sd[:,1]>0)&(np.sum(normal*sd,axis=1)>0))
            if not len(ids):continue
            fall=np.maximum(1-(d2[ids]/pr[3]**2)**2,0)
            incoming=ci[:3]*(.25*ci[3]*fall**2*(sd[ids,1]/np.sqrt(ds[ids]))/np.maximum(ds[ids],.01))[:,None]
            energy=brdf(base[ids],metal[ids],normal[ids],rough[ids],view[ids],unit(sd[ids]),incoming)
            unshadowed[ids]+=energy
            vv=[]
            for j,(gn,metric) in enumerate(((g,False),(rg,False),(rg,True))):
                vis,amb=point_visibility(-sd[ids],pr[3]+.65,gn[ids],atlas,i,k,metric_bias=metric)
                local[j][ids]+=energy*vis[:,None];vv.append(vis)
                if j==0:ambiguous[ids]|=amb
            lum=energy@LUMA/denom[ids]
            for j in range(2):light_delta[ids,i,j]+=lum*(vv[j+1]-vv[0])
    actual=np.fromfile(control/"plane3.raw","<f4").reshape(h,w,4)[y,x,:3].astype("f8")
    expected=sunlight+em[:,:3]+local[0]
    error=np.max(abs(actual-expected)/np.maximum(.1,np.maximum(actual,expected)),axis=1)
    good=(~ambiguous)&(error<=.003)
    def proxy(a):return a@LUMA/denom
    s,e,un,loc=proxy(sunlight),proxy(em[:,:3]),proxy(unshadowed),[proxy(v) for v in local]
    index={tuple(v):i for i,v in enumerate(xy)}
    rows=[];counts={k:0 for k in ("sun_dominated","local_visibility_dominated","local_unshadowed_dominated","mixed","unqualified")}
    for p in pairs:
        i,j=(index[tuple(p[k])] for k in ("pixel","outward_pixel"))
        delta=float(proxy(actual)[i]-proxy(actual)[j])
        if not good[i] or not good[j] or delta<=0:
            counts["unqualified"]+=1;continue
        parts={"sun":float(s[i]-s[j]),"local_unshadowed":float(un[i]-un[j]),
               "local_visibility":float((loc[0][i]-un[i])-(loc[0][j]-un[j])),"emission":float(e[i]-e[j])}
        kind="mixed"
        for k in ("sun","local_visibility","local_unshadowed"):
            if parts[k]>=.8*delta:kind=k+"_dominated";break
        counts[kind]+=1
        change=[float((loc[k][i]-loc[k][j])-(loc[0][i]-loc[0][j])) for k in (1,2)]
        # Target ray audit at receiver/light with largest absolute local hypothesis change.
        targets=[]
        for role,ix in (("pixel",i),("outward_pixel",j)):
            for lid in range(len(records)):
                magnitude=float(np.max(abs(light_delta[ix,lid])))
                if magnitude>1e-6:targets.append({"role":role,"pixel":p[role],"light":lid,"change":magnitude})
        rows.append({"pixel":p["pixel"],"outward_pixel":p["outward_pixel"],"class":"direct_dominated",
                     "direct_class":kind,"delta_proxy":delta,"parts":parts,
                     "slope_delta":change[0],"metric_delta":change[1],
                     "targets":sorted(targets,key=lambda t:(-t["change"],t["light"]))})
    return {"scope":__doc__.strip(),"resolution":resolution,"pair_count":len(pairs),"unique_pixels":len(x),
            "unambiguous_pixels":int((~ambiguous).sum()),"direct_oracle_mismatches":int(((~ambiguous)&(error>.003)).sum()),
            "max_unambiguous_error":float(error[~ambiguous].max()) if (~ambiguous).any() else None,
            "counts":counts,"changed_slope_pairs":sum(abs(q["slope_delta"])>1e-5 for q in rows),
            "changed_metric_pairs":sum(abs(q["metric_delta"])>1e-5 for q in rows),
            "max_slope_pair_delta":max((abs(q["slope_delta"]) for q in rows),default=0),
            "max_metric_pair_delta":max((abs(q["metric_delta"]) for q in rows),default=0),
            "attribution_sha256":digest(attribution),"target_hdr_sha256":digest(cap/"plane3.raw"),"control_hdr_sha256":digest(control/"plane3.raw"),"rows":rows}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture");p.add_argument("control");p.add_argument("attribution");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True)
    a=p.parse_args();r=evaluate(a.capture,a.control,a.attribution,a.resolution)
    payload=json.dumps(r,indent=2,allow_nan=False)
    with Path(a.output).open("x",encoding="utf-8") as f:f.write(payload)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2),flush=True)
