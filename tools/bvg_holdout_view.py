"""View-independent native transport diagnostics, with fixed held-out pose checks.

No authored-camera ROI thresholds are reused. Numerical lookup, geometry and
GI subtraction controls are checked independently; image masks remain review
candidates. Timing deltas compare GI-enabled and disabled workloads, not
instrumented per-function durations.
"""
import argparse,csv,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_chart_delta_audit import FILES
from bvg_oriented_chart_audit import lookup as rect_lookup
from bvg_triangle_gi_audit import lookup as triangle_lookup
from verify_bvg_mesh_chart import chart_lookup
from bvg_lighting import analyze,components,POLICY,LUMA
from visual_guardian_report import digest
VIEWS={"side":([3.2,34.45,-2.],[7.,33.9,.8]),"close":([3.8,34.15,1.8],[7.2,33.65,.2])}

def check_pose(c,view):
    eye,target=map(lambda a:np.array(a,"f8"),VIEWS[view])
    eye+=np.array([.10*np.sin(79*.35),0,.08*np.sin(79*.25)])
    forward=target-eye;forward/=np.linalg.norm(forward)
    if c.shape!=(48,4) or not np.isfinite(c).all() or not np.allclose(c[0,:3],eye,atol=.001,rtol=0) or not np.allclose(c[3,:3],forward,atol=.001,rtol=0):raise ValueError("unexpected held-out camera")

def timing(p):
    rows=list(csv.DictReader((p/"timing.csv").open()))
    if len(rows)!=80 or [int(r["frame"]) for r in rows]!=list(range(80)):raise ValueError("timing coverage")
    a=np.array([[float(r[k]) for k in ("geometry_ns","resolve_ns","forward_ns")] for r in rows[24:-8]])/1e6
    if not np.isfinite(a).all() or np.any(a<0):raise ValueError("timing values")
    return {"geometry_ms":float(np.median(a[:,0])),"resolve_ms":float(np.median(a[:,1])),"forward_ms":float(np.median(a[:,2])),"geometry_resolve_forward_sum_ms":float(np.median(a,axis=0).sum()),"geometry_resolve_forward_p99_ms":float(np.percentile(a.sum(1),99))}

def evaluate(capture,control,field,charts,rect,tri,view,resolution,output,profile=None):
    cap,control=map(Path,(capture,control));out=Path(output)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    hashes={f:digest(cap/f) for f in FILES}
    for f,v in hashes.items():
        if f!="camera.raw" and digest(control/f)!=v:raise ValueError("control mismatch "+f)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    check_pose(c,view);cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4)
    c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("camera policy")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    a=read(cap,"plane3.raw","<f4",4);z=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[...,3],z[...,3]):raise ValueError("depth mismatch")
    d=read(cap,"plane2.raw","<f4",1)[...,0]
    n0=read(cap,"plane1.raw","<f2",4).astype("f4")
    sn=n0[...,:3].astype("f8");sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
    sl=read(cap,"raster_plane.raw","<f2",4).astype("f8")
    y,x=np.mgrid[:h,:w];ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
    pos=c[0,:3]+a[...,3,None]*ray
    dd=-a[...,3,None]*sl[...,:2]/1024/(d-c[4,0])[...,None]
    dx=ray*dd[...,0,None]+2*c[4,2]*c[1,:3]*a[...,3,None];dy=ray*dd[...,1,None]+2*c[4,3]*c[2,:3]*a[...,3,None]
    gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=-1,keepdims=True),1e-30);gn[(gn*sn).sum(-1)<0]*=-1;gn[(sl[...,3]<.5)|(d>=1)]=0
    rm,re=rect_lookup(np.fromfile(rect,"<u4"),pos,gn,sn)
    tm,te=triangle_lookup(np.fromfile(tri,"<u4"),pos,gn,sn,(rm>=0)|(d>=1))
    am,ae=chart_lookup(charts,pos,sn)
    mat=read(cap,"plane0.raw","u1",4).astype("f4")/255;em=read(cap,"emission.raw","<f2",4).astype("f4")
    valid=(d<1)&(em[...,3]<=1)&(pos[...,0]<=c[46,1])&(mat[...,3]<.999)&((mat[...,:3]**2).sum(-1)>3e-12)
    factor=mat[...,:3]*(1-mat[...,3,None])/np.pi;actual=a[...,:3].astype("f8")-z[...,:3]
    masks={"rectangle":valid&(rm>=0),"triangle":valid&(rm<0)&(tm>=0),"axis":valid&(rm<0)&(tm<0)&(am>=0)}
    paths={}
    for name,e in (("rectangle",re),("triangle",te),("axis",ae)):
        sel=masks[name];expected=e[sel]*factor[sel];err=np.max(abs(actual[sel]-expected)/np.maximum(.1,np.maximum(actual[sel],expected)),axis=1)
        paths[name]={"receivers":int(sel.sum()),"max_scaled_error":float(err.max()) if len(err) else None,"over_003":int((err>.003).sum())}
        if len(err):
            ids=np.flatnonzero(sel);i=int(ids[err.argmax()]);paths[name]["worst_pixel"]=[i%w,i//w]
    field_data=np.fromfile(field,"<u4")
    origin=field_data[8:11].view("<f4");spacing=field_data[12:15].view("<f4");packed=int(field_data[15])
    dims=np.array([packed&255,(packed>>8)&255,(packed>>16)&255])
    inside=((pos>=origin-.03)&(pos<=origin+spacing*(dims-1)+.03)).all(-1)
    fallback=valid&~(masks["rectangle"]|masks["triangle"]|masks["axis"])&inside
    # CPU upper bound of local area-light samples before angular/visibility filters.
    records=np.fromfile(cap/"light_records.raw","<f4").reshape(-1,2,4)
    light_count=np.zeros((h,w),"u2")
    for pr,ci in records:
        delta=pr[:3]-pos;d2=(delta*delta).sum(-1)
        light_count+=(d<1)&(d2<pr[3]**2)&(d2>=1e-8)&(ci[3]>0)
    workload={"opaque_receivers":int((d<1).sum()),"indoor_nonleaf_diffuse_receivers":int(valid.sum()),"regional_fallback_receivers":int(fallback.sum()),"regional_fallback_corner_upper_bound":8*int(fallback.sum()),"area_light_center_candidates":int(light_count.sum()),"area_light_sample_upper_bound":4*int(light_count.sum()),"peak_light_centers_per_pixel":int(light_count.max())}
    ablation=None
    if profile:
        profile=Path(profile)
        pc=np.fromfile(profile/"camera.raw","<f4").astype("f8").reshape(48,4)
        same_shader=pc[46,0]==2
        if same_shader:
            pc[46,0]=1
            base_run=json.loads((cap.parent/"run.json").read_text())
            profile_run=json.loads((profile.parent/"run.json").read_text())
            if "--bvg-profile-toggle-on" not in base_run["command"] or "--bvg-profile-toggle-off" not in profile_run["command"] or base_run["input_sha256"]!=profile_run["input_sha256"]:
                raise ValueError("same-binary ablation provenance")
        if not np.array_equal(pc,c):raise ValueError("ablation camera mismatch")
        for f,v in hashes.items():
            if f!="camera.raw" and digest(profile/f)!=v:raise ValueError("ablation input mismatch "+f)
        pr=read(profile,"plane3.raw","<f4",4)
        if not np.array_equal(pr[...,3],a[...,3]):raise ValueError("ablation depth")
        if not np.isfinite(pr).all():raise ValueError("nonfinite ablation")
        delta=a[...,:3].astype("f8")-pr[...,:3]
        maxabs=np.max(abs(delta),axis=-1)
        may_change=(d<1)&(rm<0)&(tm<0)&(am<0)&inside&(mat[...,3]<.999)&((mat[...,:3]**2).sum(-1)>3e-12)
        # Compare actual removed GI against charted/nonregional regions.
        # Full exact differences retained; numerical tolerance only for isolation.
        outside=(~may_change)&(maxabs>1e-4)
        ablation={"scope":"Diagnostic shader ablation; not a production quality candidate. Compiler and clock effects may influence timings.",
                  "same_shader_binary":bool(same_shader),"possible_fallback_receivers":int(may_change.sum()),
                  "changed_hdr_pixels":int((maxabs>0).sum()),
                  "changed_over_1e_4":int((maxabs>1e-4).sum()),
                  "outside_exact_changes":int(((~may_change)&(maxabs>0)).sum()),
                  "outside_over_1e_4":int(outside.sum()),
                  "max_outside_abs_error":float(maxabs[~may_change].max()),
                  "unexpected_brightening_over_1e_4":int((np.min(delta,axis=-1)<-1e-4).sum()),
                  "timing":timing(profile),"passed":bool(not outside.any() and not (np.min(delta,axis=-1)<-1e-4).any()),
                  "hdr_sha256":digest(profile/"plane3.raw")}
        ablation["resolve_delta_ms"]=timing(cap)["resolve_ms"]-ablation["timing"]["resolve_ms"]
    sun=read(cap,"visibility.raw","u1",4)[...,0].astype("f4")/255
    scores,coverage=analyze(a[...,:3],mat,n0,d,sun,em[...,:3],direct=z[...,:3],leaf=em[...,3]>1)
    out.mkdir(parents=True,exist_ok=False)
    reviews={};combined=np.zeros((h,w),bool)
    for k,score in scores.items():
        threshold=1 if k in ("BVG-LFX-007","BVG-LFX-009") else max(3,round(POLICY["min_component_pixels_720p"]*(h/720)**2))
        mask,regions,total=components(score,threshold);reviews[k]={"pixels":int(mask.sum()),"regions":regions,"component_count":total};combined|=mask
        Image.fromarray(mask.astype("u1")*255).save(out/(k+".png"))
    rgb=read(cap,"display.raw","u1",4)[...,:3].copy();Image.fromarray(rgb).save(out/"display.png")
    rgb[combined]=(.45*rgb[combined]+.55*np.array([255,32,32])).astype("u1");Image.fromarray(rgb).save(out/"lighting-overlay.png")
    on,off=timing(cap),timing(control)
    result={"scope":__doc__.strip(),"view":view,"resolution":resolution,"matched_inputs":hashes,"paths":paths,"workload":workload,"coverage":coverage,"review":reviews,"timing_on":on,"timing_zero":off,"resolve_delta_ms":on["resolve_ms"]-off["resolve_ms"],"lookup_passed":all(v["over_003"]==0 for v in paths.values()),"fallback_ablation":ablation,"negative_gi_pixels":reviews["BVG-LFX-009"]["pixels"],"field_sha256":{str(Path(f).name):digest(f) for f in (field,charts,rect,tri)}}
    result["passed"]=bool(result["lookup_passed"] and not result["negative_gi_pixels"] and (ablation is None or ablation["passed"]))
    with (out/"report.json").open("x",encoding="utf-8") as file:json.dump(result,file,indent=2,allow_nan=False)
    return result
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("capture","control","field","charts","rect","tri"):p.add_argument(k,type=Path)
    p.add_argument("--view",choices=tuple(VIEWS),required=True);p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",type=Path,required=True)
    p.add_argument("--profile",type=Path);a=p.parse_args();r=evaluate(a.capture,a.control,a.field,a.charts,a.rect,a.tri,a.view,a.resolution,a.output,a.profile)
    print(json.dumps({k:v if k!="review" else {j:z["pixels"] for j,z in v.items()} for k,v in r.items() if k!="matched_inputs"},indent=2))
    raise SystemExit(0 if r["lookup_passed"] and not r["negative_gi_pixels"] and (r["fallback_ablation"] is None or r["fallback_ablation"]["passed"]) else 1)
