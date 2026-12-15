"""Audit baked GI contact pairs at actual receiver positions.

Reproduces shader dispatch precedence (oriented surface -> triangle -> planar
chart -> volume/probe fallback) when the optional oriented/triangle fields are
supplied. Chart energy is compared with matched GI-on/off radiance only where
the native shader actually reaches the planar-chart branch. Reintegrates the
existing regional probe field at those chart receivers, at 64 and 256 samples,
to separate interpolation error from finite quadrature error. This is a
numerical replay of the baked transport model, not an independent physical GI
truth oracle; regional proxy geometry and probe energy remain inputs.
"""
import argparse,json
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from verify_bvg_mesh_chart import chart_lookup
from bvg_lighting import LUMA


def fnv(words):
    h=14695981039346656037
    for v in words:h=((h^int(v))*1099511628211)&0xffffffffffffffff
    return [h&0xffffffff,h>>32]

def field_inputs(field):
    f=np.fromfile(field,"<u4")
    if len(f)<16 or f[0]!=0x47495738 or f[1]!=len(f):raise ValueError("invalid GIW8 field")
    b=f[16:16+int(f[3])]
    packed=b[4:int(b[2])].reshape(-1,12)
    nodes=packed.astype("i8");bounds=packed.view("<f4").astype("f8")
    tri=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    origin=f[8:11].view("<f4").astype("f8")
    spacing=f[12:15].view("<f4").astype("f8")
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)],"i8")
    bias=float(f[11:12].view("<f4")[0])
    lobes=f[int(f[4]):int(f[4])+96*int(f[5])].view("<f4").reshape(-1,6,16)[:,:,:3].astype("f8")
    if np.any(dims<2) or np.any(spacing<=0) or not 0<bias<.1 or len(lobes)!=np.prod(dims):
        raise ValueError("invalid probe domain")
    if any(not np.isfinite(q).all() for q in (tri,origin,spacing,lobes,bounds[:,:3],bounds[:,4:7])) or np.any(lobes<0):
        raise ValueError("nonfinite field")
    return f,(origin,spacing,dims,bias,lobes,nodes,bounds,tri[:,0].copy(),tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])


def evaluate(capture,control,attribution,field,charts,manifest,resolution,samples=256,oriented=None,triangle=None):
    if samples not in (128,256):raise ValueError("reference samples must be 128 or 256")
    cap,control=Path(capture),Path(control)
    r=json.loads(Path(attribution).read_text(encoding="utf-8-sig"))
    if r["resolution"]!=resolution or r["target_hdr_sha256"]!=digest(cap/"plane3.raw") or r["control_hdr_sha256"]!=digest(control/"plane3.raw"):
        raise ValueError("unmatched control or target")
    for f,h in r["source_sha256"].items():
        if f not in ("plane3.raw","visibility.raw") and digest(cap/f)!=h:raise ValueError("source mismatch "+f)
    for f in ("plane0.raw","plane1.raw","plane2.raw","point_depth.raw","light_records.raw","emission.raw","shadow_depth.raw"):
        if digest(cap/f)!=digest(control/f):raise ValueError("control mismatch "+f)
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").astype("f8").reshape(48,4)
    c0=c.copy();c0[46,0]=0
    if not np.array_equal(c0,cc) or c[46,3]!=3:raise ValueError("expected matched chart GI control")
    chart=np.fromfile(charts,"<u4");f,params=field_inputs(field)
    meta=chart[-141:]
    cam=np.fromfile(cap/"camera.raw","<u4").reshape(48,4)
    expected_meta=np.concatenate((np.array(fnv(f)+fnv(Path(manifest).read_bytes()),"<u4"),cam[5:7].ravel(),cam[46,2:3],np.fromfile(cap/"light_records.raw","<u4")))
    if not np.array_equal(meta,expected_meta):raise ValueError("chart field, manifest or light fingerprint mismatch")
    pairs=[p for p in r["rows"] if p["class"] in ("gi_dominated","mixed")]
    if not pairs:raise ValueError("no GI contact pairs")
    xy=np.unique(np.array([p[k] for p in pairs for k in ("pixel","outward_pixel")],dtype=int),axis=0)
    x,y=xy.T
    if np.any(x<0) or np.any(x>=w) or np.any(y<0) or np.any(y>=h):raise ValueError("invalid pixel")
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)[y,x].astype("f8")
    hdr=read(cap,"plane3.raw","<f4",4);direct=read(control,"plane3.raw","<f4",4)
    material=read(cap,"plane0.raw","u1",4)/255
    n=read(cap,"plane1.raw","<f2",4)[:,:3];n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-30)
    depth=read(cap,"plane2.raw","<f4",1)[:,0]
    if not np.array_equal(hdr[:,3],direct[:,3]) or np.any(depth>=1) or np.any(read(cap,"emission.raw","<f2",4)[:,3]>1):raise ValueError("unmatched or unsupported receivers")
    if not np.array_equal(read(cap,"visibility.raw","u1",4),read(control,"visibility.raw","u1",4)):raise ValueError("sun mismatch")
    ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
    pos=c[0,:3]+hdr[:,3,None]*ray
    idx,energy=chart_lookup(charts,pos,n)
    path=np.where(idx>=0,"chart","volume")
    rm=np.full(len(xy),-1,dtype=np.int32);tm=np.full(len(xy),-1,dtype=np.int32)
    if (oriented is None)!=(triangle is None):raise ValueError("oriented and triangle fields must be supplied together")
    if oriented is not None:
        # Match the shader's precedence: oriented surface, then triangle,
        # then planar chart, then volume/probe fallback.
        from bvg_oriented_chart_audit import lookup as oriented_lookup
        from bvg_triangle_gi_audit import lookup as triangle_lookup
        slopes=read(cap,"raster_plane.raw","<f2",4)
        dd=-hdr[:,3,None]*slopes[:,:2]/1024/(depth[:,None]-c[4,0])
        dx=ray*dd[:,0,None]+2*c[4,2]*c[1,:3]*hdr[:,3,None]
        dy=ray*dd[:,1,None]+2*c[4,3]*c[2,:3]*hdr[:,3,None]
        gn=np.cross(dx,dy);gn/=np.maximum(np.linalg.norm(gn,axis=1,keepdims=True),1e-30)
        gn[(gn*n).sum(1)<0]*=-1;gn[(slopes[:,3]<.5)|(depth>=1)]=0
        rect=np.fromfile(oriented,"<u4");tri=np.fromfile(triangle,"<u4")
        rm,_=oriented_lookup(rect,pos,gn,n)
        tm,_=triangle_lookup(tri,pos,gn,n,(rm>=0)|(depth>=1))
        path=np.where(rm>=0,"oriented",np.where(tm>=0,"triangle",np.where(idx>=0,"chart","volume")))
    selected=np.flatnonzero((idx>=0)&(path=="chart"))
    if not len(selected) or np.any(pos[selected,0]>c[46,1]):raise ValueError("expected indoor chart-fallback receivers")
    factor=material[:,:3]*(1-material[:,3,None])/np.pi
    actual=hdr[:,:3]-direct[:,:3]
    predicted=energy*factor
    err=np.max(abs(actual-predicted)/np.maximum(.1,np.maximum(actual,predicted)),axis=1)
    if np.any(err[selected]>.003):
        bad=selected[np.argmax(err[selected])];raise ValueError(f"captured chart lookup mismatch: max={err[bad]:.6g} pixel={xy[bad].tolist()} chart={int(idx[bad])} actual={actual[bad].tolist()} predicted={predicted[bad].tolist()}")
    p=pos[selected].copy();faces=[]
    for j,k in enumerate(idx[selected]):
        q=4+10*int(k);face=int(chart[q]);faces.append(face)
        p[j,face//2]=float(chart[q+4:q+5].view("<f4")[0])
    faces=np.array(faces,"i8")
    # Receiver positions projected onto the authored chart plane, not texel centers.
    from bvg_bake_filtered_probes import integrate
    e64=integrate(p,faces,64,.35,*params).astype("f8")
    eref=integrate(p,faces,samples,.35,*params).astype("f8")
    if not np.isfinite(e64).all() or not np.isfinite(eref).all():raise ValueError("nonfinite integration")
    val64=actual.copy();valref=actual.copy()
    val64[selected]=e64*factor[selected];valref[selected]=eref*factor[selected]
    den=np.maximum(material[:,:3]@LUMA,.035)
    proxy=lambda z:z@LUMA/den
    ap,p64,pref=map(proxy,(actual,val64,valref));index={tuple(v):i for i,v in enumerate(xy)}
    rows=[];counts={}
    for pair in pairs:
        i,j=(index[tuple(pair[k])] for k in ("pixel","outward_pixel"))
        if path[i]=="chart" and path[j]=="chart":kind="same_chart" if idx[i]==idx[j] else "different_charts"
        elif path[i]=="chart" or path[j]=="chart":kind="chart_boundary"
        elif path[i]==path[j]:kind="same_"+str(path[i])
        else:kind="different_paths"
        counts[kind]=counts.get(kind,0)+1
        rows.append({"pixel":pair["pixel"],"outward_pixel":pair["outward_pixel"],"class":pair["class"],"chart_relation":kind,"paths":[str(path[i]),str(path[j])],"charts":[int(idx[i]),int(idx[j])],
                     "gi_delta":float(ap[i]-ap[j]),"exact_position_64_delta":float(p64[i]-p64[j]),"exact_position_reference_delta":float(pref[i]-pref[j]),
                     "interpolation_delta_error":float((ap[i]-ap[j])-(p64[i]-p64[j])),
                     "quadrature_delta_error":float((p64[i]-p64[j])-(pref[i]-pref[j]))})
    same=[q for q in rows if q["chart_relation"]=="same_chart"]
    def summary(key):
        if not same:return {"mean":None,"p95":None,"max":None,"over_002":0}
        a=np.abs([q[key] for q in same]);return {"mean":float(a.mean()),"p95":float(np.percentile(a,95)),"max":float(a.max()),"over_002":int((a>.02).sum())}
    path_counts={k:int((path==k).sum()) for k in ("oriented","triangle","chart","volume")}
    return {"scope":__doc__.strip(),"resolution":resolution,"pairs":len(pairs),"unique_pixels":len(xy),"chart_pixels":len(selected),
            "path_counts":path_counts,"chart_lookup_pixels":int((idx>=0).sum()),"chart_lookup_max_scaled_error":float(err[selected].max()),"relation_counts":counts,"reference_samples":samples,
            "same_chart_interpolation_error":summary("interpolation_delta_error"),"same_chart_quadrature_error":summary("quadrature_delta_error"),
            "field_sha256":digest(field),"chart_sha256":digest(charts),"oriented_sha256":digest(oriented) if oriented else None,"triangle_sha256":digest(triangle) if triangle else None,
            "manifest_sha256":digest(manifest),"attribution_sha256":digest(attribution),"rows":rows}


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("capture","control","attribution","field","charts","manifest"):p.add_argument(k)
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--samples",type=int,default=256);p.add_argument("--output",required=True)
    p.add_argument("--oriented",type=Path);p.add_argument("--triangle",type=Path)
    a=p.parse_args();r=evaluate(a.capture,a.control,a.attribution,a.field,a.charts,a.manifest,a.resolution,a.samples,a.oriented,a.triangle)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="rows"},indent=2),flush=True)
