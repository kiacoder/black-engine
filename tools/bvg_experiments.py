"""Native controlled comparisons, analytic camera reprojection and report analysis."""
import json
from pathlib import Path
import numpy as np
from bvg_oracle import camera,unit,render,scene
from black_visual_guardian import Guardian,PROFILE

def native_pair(on,off,resolution,control):
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    p=json.loads(PROFILE.read_text());a=Guardian(on,p,w,h);b=Guardian(off,p,w,h)
    ca,cb=a.camera(),b.camera()
    if control=="gi-zero":
        if ca[46,0]!=1 or cb[46,0]!=0:raise ValueError("expected GI-on / GI-zero controls")
        ca=ca.copy();cb=cb.copy();ca[46,0]=cb[46,0]=0
    if not np.array_equal(ca,cb):raise ValueError("unmatched camera/lighting policy")
    shared=["plane0.raw","plane1.raw","plane2.raw","shadow_depth.raw","point_depth.raw","visibility.raw","light_records.raw"]
    from visual_guardian_report import digest
    for f in shared:
        if digest(a.root/f)!=digest(b.root/f):raise ValueError("unmatched "+f)
    x=a.array("plane3.raw","<f4",4).astype("f8");y=b.array("plane3.raw","<f4",4).astype("f8")
    if not np.array_equal(x[:,:,3],y[:,:,3]) or not np.isfinite(x).all() or not np.isfinite(y).all():raise ValueError("invalid or unmatched HDR")
    e=a.array("emission.raw","<f2",4).astype("f8");z=b.array("emission.raw","<f2",4).astype("f8")
    delta=x[:,:,:3]-y[:,:,:3];scale=np.maximum(.1,np.maximum(x[:,:,:3],y[:,:,:3]))
    if control=="gi-zero":
        if not np.array_equal(e,z):raise ValueError("unmatched emission/leaf metadata")
        # GI-off also disables the leaf BSDF; those pixels cannot isolate GI.
        valid=(x[:,:,3]>0)&(e[:,:,3]<=1)
        if not valid.any():raise ValueError("no non-leaf geometry")
        bad=np.any(delta < -1e-5*scale,axis=2)&valid
        changed=np.any(delta>1e-5,axis=2)&valid
        checks=[{"id":"META-GI-NONNEGATIVE","pass":not bad.any(),"bad_pixels":int(bad.sum())},
                {"id":"META-GI-CONTRIBUTION","pass":bool(changed.sum()>.01*valid.sum()),"changed_pixels":int(changed.sum())}]
    elif control=="emissive-zero":
        if not np.array_equal(e[:,:,3],z[:,:,3]) or np.any(z[:,:,:3]!=0):raise ValueError("invalid emission control")
        valid=x[:,:,3]>0
        err=np.max(abs(delta-e[:,:,:3])/scale,axis=2)
        bad=(err>1e-5)&valid
        checks=[{"id":"META-EMISSION-ADDITIVE","pass":not bad.any(),"bad_pixels":int(bad.sum()),"max_scaled_error":float(err.max())},
                {"id":"META-EMISSION-PRESENT","pass":bool(np.any(e[:,:,:3]>0))}]
    else:raise ValueError("unknown control")
    return {"scope":"native matched opaque HDR control; not proof of correct GI transport","control":control,"samples":int(valid.sum()),"checks":checks,"passed":all(c["pass"] for c in checks)}

def reproject(source,source_scene,target,target_scene):
    """Analytic oracle camera sweep. Depth is ray distance, not view-z."""
    h,w=target["depth"].shape
    o,d=camera(target_scene,w,h)
    points=(o+d*target["depth"].reshape(-1,1))
    eye=np.array(source_scene["eye"]);f=unit(np.array(source_scene["target"])-eye)
    helper=np.array([0,1.,0]) if abs(f[1])<.999 else np.array([0,0,1.])
    right=unit(np.cross(helper,f));up=np.cross(f,right)
    delta=points-eye;z=delta@f;scale=np.tan(np.deg2rad(source_scene["fov"])*.5)
    safe=np.where(z>1e-9,z,1)
    x=np.floor(((delta@right)/(safe*scale*w/h)*.5+.5)*w).astype(int)
    y=np.floor((.5-(delta@up)/(safe*scale)*.5)*h).astype(int)
    inside=(z>0)&(x>=0)&(x<w)&(y>=0)&(y<h)&(target["depth"].ravel()>0)
    x=np.clip(x,0,w-1);y=np.clip(y,0,h-1)
    source_ids=source["object_id"][y,x];target_ids=target["object_id"].ravel()
    dist=np.linalg.norm(delta,axis=1)
    depth_ok=abs(source["depth"][y,x]-dist)<np.maximum(.06,dist*.025)
    normal_ok=np.sum(source["normal"][y,x]*target["normal"].reshape(-1,3),axis=1)>.98
    matched=inside&(source_ids==target_ids)&(source_ids!=0)&depth_ok&normal_ok
    if not matched.any():raise ValueError("no reprojection matches")
    old=source["direct_emission_sky"][y,x];new=target["direct_emission_sky"].reshape(-1,3)
    err=np.max(abs(old-new)/np.maximum(.1,np.maximum(old,new)),axis=1)
    return {"matched_fraction":float(matched.mean()),"excluded_fraction":float(1-matched.mean()),
            "p95_scaled_direct_error":float(np.percentile(err[matched],95)),
            "bad_fraction":float(np.mean(err[matched]>.20))},(matched&(err>.20)).reshape(h,w)

def sweep(out,steps=9):
    from PIL import Image
    if not 3<=steps<=33:raise ValueError("steps must be 3..33")
    import copy
    out=Path(out);out.mkdir(parents=True,exist_ok=False);s=scene()
    prev=None;first=None;rows=[]
    for i,offset in enumerate(np.sin(np.linspace(0,2*np.pi,steps))*.25):
        q=copy.deepcopy(s);q["eye"][0]+=float(offset);r=render(q,96,64,8,1,7)
        if first is None:first=r
        if prev is not None:
            m,mask=reproject(prev[0],prev[1],r,q);m["frame"]=i;rows.append(m)
            Image.fromarray(mask.astype("u1")*255).save(out/f"motion_{i}.png")
        prev=r,q
    loop=float(np.max(abs(first["hdr"]-r["hdr"])))
    report={"scope":"analytic diffuse camera sweep, direct component; not native TAA","pairs":rows,"loop_max_error":loop,
            "passed":loop<1e-8 and all(x["matched_fraction"]>.2 and x["bad_fraction"]<.1 for x in rows)}
    (out/"motion.json").write_text(json.dumps(report,indent=2))
    return report

def compare_reference(expected,candidate):
    """Reference arrays with optional Monte Carlo standard errors; same pixel grid."""
    with np.load(expected,allow_pickle=False) as a,np.load(candidate,allow_pickle=False) as b:
        x=a["hdr"];y=b["hdr"]
        if x.shape!=y.shape or x.ndim!=3 or x.shape[-1]!=3 or not np.isfinite(x).all() or not np.isfinite(y).all():raise ValueError("incompatible reference")
        sigma=a["stderr"] if "stderr" in a else np.zeros_like(x)
        if sigma.shape!=x.shape or not np.isfinite(sigma).all() or (sigma<0).any():raise ValueError("invalid uncertainty")
        tol=.005+.02*abs(x)+4*sigma
        bad=np.any(abs(x-y)>tol,axis=2)
        return {"bad_fraction":float(bad.mean()),"mae":float(abs(x-y).mean()),"passed":bool(bad.mean()<=.01),
                "scope":"matched analytic HDR; per-pixel uncertainty is not a simultaneous confidence bound"}

def locate(reports,check):
    """Ordered recorded reports, not a git checkout/build bisect."""
    result=[];profile=None;requirement=None
    for path in reports:
        r=json.loads(Path(path).read_text());key=(r["profile"],r["resolution"])
        if profile is not None and key!=profile:raise ValueError("mixed report profiles")
        profile=key;c=next((x for x in r["checks"] if x["id"]==check),None)
        if c:
            if requirement is not None and c["requirement"]!=requirement:raise ValueError("changed requirement")
            requirement=c["requirement"]
        result.append({"report":str(path),"status":c["status"] if c else "UNKNOWN"})
    transitions=[{"before":a["report"],"after":b["report"],"kind":a["status"]+"->"+b["status"]} for a,b in zip(result,result[1:]) if a["status"]!=b["status"]]
    return {"check":check,"timeline":result,"transitions":transitions,"first_observed_failure":next((x["report"] for x in result if x["status"]=="FAIL"),None)}

def frontier(candidates):
    """Pareto minimization. Candidates must share explicitly named objectives.
    Protected failures are ineligible regardless of speed.
    """
    if not candidates:raise ValueError("no candidates")
    names=set(candidates[0]["costs"]);ids=set()
    if not names:raise ValueError("no objectives")
    for x in candidates:
        if x["id"] in ids or set(x["costs"])!=names or any(not np.isfinite(v) or v<0 for v in x["costs"].values()):raise ValueError("invalid objectives or duplicate id")
        ids.add(x["id"])
    eligible=[x for x in candidates if not x["protected_failures"]]
    out=[];dominated={}
    for x in eligible:
        ds=[y["id"] for y in eligible if y is not x and all(y["costs"][k]<=x["costs"][k] for k in names) and any(y["costs"][k]<x["costs"][k] for k in names)]
        if ds:dominated[x["id"]]=ds
        else:out.append(x["id"])
    return {"pareto":out,"dominated":dominated,"rejected":[x["id"] for x in candidates if x["protected_failures"]],"objectives":sorted(names)}
