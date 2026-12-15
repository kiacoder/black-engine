"""Measure chart-to-fallback transitions with source normals and regional GI integration."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_gi_contact_chart_audit import field_inputs,fnv
from verify_bvg_mesh_chart import chart_lookup
from bvg_lighting import LUMA
from visual_guardian_report import digest
from bvg_xray import pick

def evaluate(capture,control,audit,field,charts,root,manifest,resolution,samples=256,delta_audit=None):
    if samples not in (64,128,256):raise ValueError("invalid samples")
    cap,control=Path(capture),Path(control)
    r=json.loads(Path(audit).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["field_sha256"]!=digest(field) or r["manifest_sha256"]!=digest(manifest):
        raise ValueError("audit provenance mismatch")
    if r["chart_sha256"]!=digest(charts):
        if not delta_audit:raise ValueError("changed chart field requires native chart delta evidence")
        delta=json.loads(Path(delta_audit).read_text(encoding="utf-8-sig"))
        if not delta["passed"] or delta["resolution"]!=resolution or delta["old_field_sha256"]!=r["chart_sha256"] or delta["new_field_sha256"]!=digest(charts) or delta["candidate_hdr_sha256"]!=digest(cap/"plane3.raw"):
            raise ValueError("chart delta provenance mismatch")
        for f,v in delta["matched_sha256"].items():
            if digest(cap/f)!=v:raise ValueError("chart delta input mismatch "+f)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    for f in ("plane0.raw","plane1.raw","plane2.raw","visibility.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw"):
        if digest(cap/f)!=digest(control/f):raise ValueError("unmatched control "+f)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4)
    c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("camera policy mismatch")
    f,params=field_inputs(field);chart=np.fromfile(charts,"<u4")
    cam=np.fromfile(cap/"camera.raw","<u4").reshape(48,4)
    meta=np.concatenate((np.array(fnv(f)+fnv(Path(manifest).read_bytes()),"<u4"),cam[5:7].ravel(),cam[46,2:3],np.fromfile(cap/"light_records.raw","<u4")))
    if not np.array_equal(chart[-141:],meta):raise ValueError("chart provenance mismatch")
    pairs=[p for p in r["rows"] if p["chart_relation"]=="chart_boundary"]
    if not pairs:raise ValueError("no boundary pairs")
    xy=np.unique(np.array([p[k] for p in pairs for k in ("pixel","outward_pixel")],dtype=int),axis=0);x,y=xy.T
    if np.any(x<0) or np.any(x>=w) or np.any(y<0) or np.any(y>=h):raise ValueError("invalid pixels")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)[y,x].astype("f8")
    a=read(cap,"plane3.raw","<f4",4);b=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(a[:,3],b[:,3]) or np.any(read(cap,"plane2.raw","<f4",1)>=1) or np.any(read(cap,"emission.raw","<f2",4)[:,3]>1):raise ValueError("unsupported receiver")
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
    pos=c[0,:3]+ray*a[:,3,None];shading=read(cap,"plane1.raw","<f2",4)[:,:3]
    shading/=np.maximum(np.linalg.norm(shading,axis=1,keepdims=True),1e-30)
    idx,energy=chart_lookup(charts,pos,shading)
    # Verify lookup at the charted half against captured GI before replay.
    material=read(cap,"plane0.raw","u1",4)/255;factor=material[:,:3]*(1-material[:,3,None])/np.pi
    actual=a[:,:3]-b[:,:3];predicted=energy*factor
    if np.any(pos[:,0]>c[46,1]) or np.any(np.max(abs(actual-predicted)/np.maximum(.1,np.maximum(actual,predicted)),axis=1)[idx>=0]>.003):
        raise ValueError("unexpected chart radiance")
    source=[];gn=[];cache={}
    for i in range(len(x)):
        hits=pick(root,manifest,c[0,:3],ray[i],float(a[i,3]),cache)
        hit=next((v for v in hits if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<=.002),None)
        if hit is None:raise ValueError("source geometry unresolved")
        g=np.array(hit["geometric_normal"]);g/=np.linalg.norm(g)
        if g@shading[i]<0:g=-g
        source.append(hit);gn.append(g)
    gn=np.array(gn)
    from bvg_oriented_gi import integrate_oriented
    e=integrate_oriented(pos,gn,shading,samples,.35,*params)
    if not np.isfinite(e).all() or np.any(e<0):raise ValueError("invalid integration")
    den=np.maximum(material[:,:3]@LUMA,.035)
    measured=actual@LUMA/den;reference=(e*factor)@LUMA/den
    lookup={tuple(v):i for i,v in enumerate(xy)};rows=[]
    for q in pairs:
        i,j=(lookup[tuple(q[k])] for k in ("pixel","outward_pixel"))
        if min(idx[i],idx[j])>=0 or max(idx[i],idx[j])<0:raise ValueError("boundary membership changed")
        rows.append({"pixel":q["pixel"],"outward_pixel":q["outward_pixel"],"charts":[int(idx[i]),int(idx[j])],
                     "same_source_instance":source[i]["instance_id"]==source[j]["instance_id"],
                     "geometric_angle_deg":float(np.degrees(np.arccos(np.clip(gn[i]@gn[j],-1,1)))),
                     "measured_gi_contrast":float(measured[i]-measured[j]),"oriented_gi_contrast":float(reference[i]-reference[j]),
                     "measured":[float(measured[i]),float(measured[j])],"oriented":[float(reference[i]),float(reference[j])]})
    contrast=np.array([[q["measured_gi_contrast"],q["oriented_gi_contrast"]] for q in rows])
    return {"scope":__doc__.strip()+" Same regional visibility and probe model; not physical ground truth.",
            "resolution":resolution,"pairs":len(rows),"unique_pixels":len(x),"samples":samples,
            "mean_abs_measured_contrast":float(abs(contrast[:,0]).mean()),"mean_abs_oriented_contrast":float(abs(contrast[:,1]).mean()),
            "contrast_sign_reversals":int((contrast[:,0]*contrast[:,1]<0).sum()),"mean_abs_model_delta":float(abs(contrast[:,0]-contrast[:,1]).mean()),"same_instance_pairs":sum(q["same_source_instance"] for q in rows),
            "delta_audit_sha256":digest(delta_audit) if delta_audit else None,"field_sha256":digest(field),"chart_sha256":digest(charts),"audit_sha256":digest(audit),"capture_hdr_sha256":digest(cap/"plane3.raw"),
            "control_hdr_sha256":digest(control/"plane3.raw"),"manifest_sha256":digest(manifest),"rows":rows}

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("capture","control","audit","field","charts","root","manifest"):p.add_argument(k,type=Path)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--samples",type=int,default=256);p.add_argument("--delta-audit",type=Path);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();r=evaluate(a.capture,a.control,a.audit,a.field,a.charts,a.root,a.manifest,a.resolution,a.samples,a.delta_audit)
    with a.output.open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2),flush=True)
