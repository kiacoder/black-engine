"""Independent sampled point-shadow atlas geometry oracle.

Uses actual opaque source mesh triangles, not stored GI visibility or GPU
shadow-map depth to decide intersection. Compare texel centers in FP64.
No alpha-cutout test, arbitrary LOD, dynamic transforms or raster-edge proof.
Differences are candidate caster/raster defects, not certified image bugs.
"""
import json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_xray import instances,mesh
from black_visual_guardian import Guardian,PROFILE
from visual_guardian_report import digest

BASIS=np.array([[[0,0,-1],[0,1,0]],[[0,0,1],[0,1,0]],
                [[1,0,0],[0,0,-1]],[[1,0,0],[0,0,1]],
                [[1,0,0],[0,1,0]],[[-1,0,0],[0,1,0]]],dtype="f8")
TILE=260
GUARD=1.015625
NEAR=.1

def taps(q,tile=TILE):
    axis=int(np.argmax(abs(q)));face=2*axis+int(q[axis]<0)
    z=abs(q[axis]);p=BASIS[face]@q
    if z<NEAR:return face,[]
    center=(.5+p*np.array([1,-1])/(2*z*GUARD))*tile-.5
    lo=np.floor(center).astype(int);f=center-lo
    return face,[(tuple(np.clip(lo+[x,y],0,tile-1)),float((f[0] if x else 1-f[0])*(f[1] if y else 1-f[1]))) for y in range(2) for x in range(2)]

def texel_ray(face,xy,tile=TILE):
    q=np.zeros(3);q[face//2]=-1 if face%2 else 1
    v=((np.asarray(xy)+.5)/tile*2-1)*GUARD*[1,-1]
    return q+BASIS[face].T@v

def box_hits(lo,hi,o,d,near,far):
    zero=abs(d)<1e-14
    if np.any(zero&((o<lo)|(o>hi))):return False
    inv=np.divide(1.,d,out=np.zeros(3),where=~zero)
    a=(lo-o)*inv;b=(hi-o)*inv
    return max(near,np.where(zero,-np.inf,np.minimum(a,b)).max())<=min(far,np.where(zero,np.inf,np.maximum(a,b)).min())

def triangle_hit(tri,o,d,near,far):
    if not len(tri):return None
    e1=tri[:,1]-tri[:,0];e2=tri[:,2]-tri[:,0];p=np.cross(d,e2)
    det=np.einsum("ij,ij->i",e1,p);ok=abs(det)>1e-12
    inv=np.divide(1.,det,out=np.zeros_like(det),where=ok)
    tvec=o-tri[:,0];u=np.einsum("ij,ij->i",tvec,p)*inv
    q=np.cross(tvec,e1);v=(q@d)*inv;t=np.einsum("ij,ij->i",e2,q)*inv
    good=ok&(u>=-1e-8)&(v>=-1e-8)&(u+v<=1+1e-8)&(t>=near)&(t<far)
    ids=np.flatnonzero(good)
    if not len(ids):return None
    i=int(ids[np.argmin(t[ids])])
    return float(t[i]),i,float(min(u[i],v[i],1-u[i]-v[i]))

def classify_depth(actual,expected,hit):
    margin=max(.02,.002*expected)
    if hit and hit["barycentric_margin"]<1e-4:return "edge_ambiguous"
    if actual-expected>margin:return "potential_missing_caster"
    if expected-actual>margin:return "potential_unexpected_depth"
    return "match"

class Scene:
    def __init__(self,root,manifest):
        self.items=[];self.cache={};self.total=0;self.assets={}
        for i,name,path,offset,scale in instances(root,manifest):
            if not np.isfinite(scale) or scale<=0:raise ValueError("invalid instance scale")
            if path not in self.cache:
                pos,idx,_,mat=mesh(path)
                self.assets[name]=digest(path)
                self.cache[path]=(pos,idx,mat,pos.min(0),pos.max(0))
            pos,idx,mat,lo,hi=self.cache[path]
            if mat.get("alphaMode","OPAQUE")!="OPAQUE":continue
            self.items.append((i,name,path,offset,scale,lo*scale+offset,hi*scale+offset))
            self.total+=len(idx)
        if not self.items or self.total>10_000_000:raise ValueError("unsupported caster count")
    def nearest(self,o,d,far):
        best=far;hit=None
        for i,name,path,offset,scale,lo,hi in self.items:
            if not box_hits(lo-.001,hi+.001,o,d,NEAR,best):continue
            # Match the caster plan's sphere/AABB exclusion.
            if np.linalg.norm(np.maximum(np.maximum(lo-.001-o,o-hi-.001),0))>far:continue
            pos,idx,_,_,_=self.cache[path]
            r=triangle_hit(pos[idx],(o-offset)/scale,d/scale,NEAR,best)
            if r:
                best,k,margin=r;hit={"instance":i,"asset":name,"triangle":k,"barycentric_margin":margin}
        return best,hit

def choose_pixels(mask,count):
    # Deterministic spatial stratification, filled to the requested count.
    y,x=np.nonzero(mask)
    if not len(x):return []
    h,w=mask.shape;bins=max(1,int(np.ceil(np.sqrt(count))))
    group=(y*bins//h)*bins+x*bins//w
    selected=[]
    for k in np.unique(group):
        ids=np.flatnonzero(group==k)
        selected.append(int(ids[len(ids)//2]))
    target=min(count,len(x))
    if len(selected)<target:
        remaining=np.setdiff1d(np.arange(len(x)),np.asarray(selected,dtype=int),assume_unique=False)
        extra=remaining[np.linspace(0,len(remaining)-1,target-len(selected),dtype=int)]
        selected.extend(map(int,extra))
    if len(selected)>target:selected=[selected[i] for i in np.linspace(0,len(selected)-1,target,dtype=int)]
    return [(int(x[i]),int(y[i])) for i in selected]

def evaluate(report_path,root,manifest,samples=24):
    if not 1<=samples<=64:raise ValueError("samples must be 1..64")
    report_path=Path(report_path);report=json.loads(report_path.read_text(encoding="utf-8"))
    w,h=(1280,720) if report["resolution"]=="720p" else (1920,1080)
    capture=Path(report["capture"]);g=Guardian(capture,json.loads(PROFILE.read_text()),w,h)
    evidence=report["evidence_sha256"]["buffers"]
    for file in ("plane0.raw","plane1.raw","plane2.raw","plane3.raw","point_depth.raw","light_records.raw","camera.raw"):
        if file in evidence and digest(capture/file)!=evidence[file]:raise ValueError("capture differs: "+file)
    masks={}
    for check in report["checks"]:
        if check["id"] not in ("BVG-LFX-001","BVG-LFX-002","BVG-LFX-003","BVG-LFX-006","BVG-LFX-007","BVG-LFX-011"):continue
        name=check.get("diagnostic_mask")
        if name and Path(name).name==name:
            expected=report["evidence_sha256"].get("diagnostic_masks",{}).get(name)
            if expected and digest(report_path.parent/name)!=expected:raise ValueError("diagnostic mask changed")
            m=np.asarray(Image.open(report_path.parent/name).convert("L"))>0
            if m.shape!=(h,w) or int(m.sum())!=check.get("affected_pixels"):raise ValueError("bad diagnostic mask")
            masks[check["id"]]=m
    pixels=[(code,x,y) for code,m in masks.items() for x,y in choose_pixels(m,samples)]
    if not pixels:raise ValueError("no localized lighting candidates")
    scene=Scene(root,manifest)
    c=g.camera().astype("f8");n=g.array("plane1.raw","<f2",4);d=g.array("plane2.raw","<f4",1)[:,:,0]
    atlas=g.array("point_depth.raw","<f4",1,3120,2080,packed=True)[:,:,0]
    records=np.fromfile(capture/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    if not 1<=len(records)<=16 or not np.isfinite(records).all():raise ValueError("invalid point lights")
    rows=[];seen=set()
    for check_id,x,y in pixels:
        z=c[4,1]/(d[y,x]-c[4,0]);ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        pos=c[0,:3]+ray*z;delta=records[:,0,:3]-pos
        ds=np.sum(delta*delta,axis=1);radius=records[:,0,3]
        angular=np.maximum(delta[:,1]/np.sqrt(np.maximum(ds,1e-8)),0) if c[46,2]>0 else 1
        value=np.maximum(delta@n[y,x,:3].astype("f8"),0)/np.sqrt(np.maximum(ds,1e-8))*records[:,1,3]*np.maximum(1-(ds/radius**2)**2,0)**2*angular/np.maximum(ds+c[46,2]**2,.01)
        value=np.where((ds<radius**2)&(ds>1e-8),value,0)
        if value.max()<=0:continue
        i=int(value.argmax());center=records[i,0,:3];far=float(radius[i])
        area=c[47,0]>.5
        for sample in range(4 if area else 1):
            tile=130 if area else TILE
            light=center.copy()
            if area:
                light+=np.array([(1 if sample&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if sample&2 else -1)*c[47,2]/np.sqrt(3)])
            limit=far+.65 if area else far
            face,coords=taps(pos-light,tile);slot=i*6+face
            for xy,weight in coords:
                if weight<.05:continue
                key=(check_id,i,face,sample,*xy)
                if key in seen:continue
                seen.add(key)
                stored=float(atlas[(slot//12)*TILE+(sample>>1)*tile+xy[1],(slot%12)*TILE+(sample&1)*tile+xy[0]])
                actual=NEAR*limit/((1-stored)*limit+stored*NEAR)
                expected,hit=scene.nearest(light,texel_ray(face,xy,tile),limit)
                classification=classify_depth(actual,expected,hit)
                rows.append({"mask":check_id,"pixel":[x,y],"light":i,"face":face,"sample":sample,"texel":[int(xy[0]),int(xy[1])],"weight":weight,
                             "atlas_z":actual,"mesh_z":expected,"classification":classification,"hit":hit})
    if not rows:raise ValueError("no eligible local-light texels")
    classes=("match","edge_ambiguous","potential_missing_caster","potential_unexpected_depth")
    counts={k:sum(r["classification"]==k for r in rows) for k in classes}
    by_mask={}
    for code in masks:
        subset=[r for r in rows if r["mask"]==code]
        by_mask[code]={"sampled_pixels":sum(p[0]==code for p in pixels),"unique_texels":len(subset),
                       "counts":{k:sum(r["classification"]==k for r in subset) for k in classes}}
    return {"scope":__doc__.strip(),"sampled_pixels":len(pixels),"sampled_pixels_by_mask":{k:v["sampled_pixels"] for k,v in by_mask.items()},
            "unique_texels":len(rows),"unique_texels_by_mask":{k:v["unique_texels"] for k,v in by_mask.items()},"counts":counts,"counts_by_mask":by_mask,
            "caster_instances":len(scene.items),"source_triangles":scene.total,"manifest_sha256":digest(manifest),"asset_sha256":scene.assets,
            "rows":rows,"passed":not (counts["potential_missing_caster"] or counts["potential_unexpected_depth"])}
