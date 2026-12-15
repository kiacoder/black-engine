"""V55 independent replay of the exact GI volume/probe fallback for captured witnesses.

Reproduces the deferred shader depth-derived geometric normal, trilinear probe
weights, normal-lobe selection, two-bit visibility certificates, cached per-cell
BVH node lists, preorder escape traversal, narrow edge overrides, ray budgets,
and unresolved-weight normalization. Matched GI-on/off controls are checked for
identical geometry/material/lighting inputs; leaf contributions remain excluded.
Outdoor-sky replay is opt-in for subset audits only. This validates the baked volume transport and visibility
replay, not independent ground-truth GI or every scene/camera.
"""
import argparse,json,math,hashlib
from pathlib import Path
import numpy as np

def outdoor_sky(world, normal, base, metal, camera):
    # Independent FP64 evaluation of the six directional sky coefficients.
    # CameraLights: sky[6] occupies rows 40..45, giPolicy row 46.
    t=float(np.clip((world[0]-camera[46,1])/.2,0.,1.))
    fade=t*t*(3.-2.*t)
    energy=sum((normal[k]**2)*camera[40+2*k+int(normal[k]<0),:3] for k in range(3))
    return fade*energy*base*(1.-metal)

def digest(path):
    h=hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda:f.read(1024*1024),b""):h.update(chunk)
    return h.hexdigest()

def field_inputs(path):
    f=np.fromfile(path,"<u4")
    if len(f)<32 or f[0]!=0x47495738 or f[1]!=len(f):raise ValueError("GIW8 header")
    b=f[16:16+int(f[3])]
    if len(b)!=int(f[3]) or int(b[0])<=0 or int(b[2])>len(b):raise ValueError("GIW8 body")
    packed=b[4:int(b[2])].reshape(-1,12)
    nodes=packed.astype("i8");bounds=packed.view("<f4").astype("f8")
    tri=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    origin=f[8:11].view("<f4").astype("f8");spacing=f[12:15].view("<f4").astype("f8")
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)],"i8")
    bias=float(f[11:12].view("<f4")[0])
    lobes=f[int(f[4]):int(f[4])+96*int(f[5])].view("<f4").reshape(-1,6,16)[:,:,:3].astype("f8")
    if np.any(dims<2) or np.any(spacing<=0) or not 0<bias<.1 or len(lobes)!=np.prod(dims):raise ValueError("invalid GIW8 probe data")
    if not np.isfinite(tri).all() or not np.isfinite(bounds).all() or not np.isfinite(lobes).all() or np.any(lobes<0):raise ValueError("invalid GIW8 numeric data")
    return f,(origin,spacing,dims,bias,lobes,nodes,bounds,tri[:,0].copy(),tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])

def box_hit(lo,hi,o,d,mn,mx):
    parallel=(d==0)
    if np.any(parallel & ((o<lo)|(o>hi))): return False
    inv=np.divide(1.,d,out=np.ones(3),where=~parallel)
    a=(lo-o)*inv;b=(hi-o)*inv
    lower=np.where(parallel,-np.inf,np.minimum(a,b))
    upper=np.where(parallel,np.inf,np.maximum(a,b))
    t0=max(mn,float(np.max(lower)));t1=min(mx,float(np.min(upper)))
    return t0<=t1

def tri_hit(a,e1,e2,o,d,mn,mx):
    v=np.cross(d,e2);det=float(e1@v)
    scale=math.sqrt(float(e1@e1)*float(e2@e2)*float(d@d))
    if abs(det)<=1e-7*scale:return False
    inv=1.0/det;s=o-a;u=float(s@v)*inv
    if u< -8e-6 or u>1+8e-6:return False
    q=np.cross(s,e1);w=float(d@q)*inv
    if w< -8e-6 or u+w>1+8e-6:return False
    t=float(e2@q)*inv
    return t>=mn and t<=mx and t<mx

class VolumeField:
    def __init__(self,path,surface_path):
        self.path=Path(path);base=np.fromfile(self.path,"<u4")
        if len(base)<32 or base[0]!=0x47495738 or base[1]!=len(base):
            raise ValueError("V55 expects the captured GIW8 base field")
        self.surface_path=Path(surface_path);surface=np.fromfile(self.surface_path,"<u4")
        if len(surface)<64 or surface[0]!=0x42534733 or surface[1]!=len(surface):
            raise ValueError("V55 expects the appended BSG3 surface field")
        self.f=np.concatenate((base,surface))
        self.raw,self.params=field_inputs(self.path)
        self.origin,self.spacing,self.dims,self.bias,self.lobes,self.nodes,self.bounds,*_=self.params
        self.dims=np.asarray(self.dims,dtype=np.int64);self.subdims=(self.dims-1)*8
        self.start=int(self.f[4]);self.probe_count=int(self.f[5])
        self.mask_start=self.start+96*self.probe_count
        self.mask_count=int(np.prod(self.subdims))
        self.table=self.mask_start+self.mask_count
        self.list_data=self.table+self.mask_count*16
        if self.list_data>len(self.f):raise ValueError("GIW8 cache table exceeds field")
        self.node_count=int(self.f[16]);self.tri_base=int(self.f[18])
        self.node_budget=int(self.f[6]);self.tri_budget=int(self.f[7])
        if self.node_count<=0 or self.node_budget<=0 or self.tri_budget<=0:
            raise ValueError("invalid GIW8 BVH budgets")
        self.surface_base=int(self.f[1]);self.surface_magic=int(self.f[self.surface_base])
        self.surface_charts=int(self.f[self.surface_base+2])
        self.narrow_enabled=(len(self.f)>self.surface_base+4 and int(self.f[self.surface_base+3])==8800)
        self.stats={"cached_rays":0,"full_bvh_rays":0,"narrow_rays":0,"certificate_blocked":0,
                    "certificate_clear":0,"ray_blocked":0,"ray_clear":0,"budget_exhaustions":0,
                    "node_visits":0,"triangle_tests":0,"edge_receivers":0,"outside_domain":0}

    def node(self,node_id):
        a=4+int(node_id)*12;base=16+a
        lo=self.f[base:base+3].view("<f4").astype("f8")
        first=int(self.f[base+3])
        hi=self.f[base+4:base+7].view("<f4").astype("f8")
        count=int(self.f[base+7]);escape=int(self.f[base+8])
        return lo,hi,first,count,escape

    def triangle(self,index):
        b=self.tri_base+int(index)*12+16
        a=self.f[b:b+3].view("<f4").astype("f8")
        v1=self.f[b+4:b+7].view("<f4").astype("f8")
        v2=self.f[b+8:b+11].view("<f4").astype("f8")
        return a,v1-a,v2-a

    def trace(self,o,d,distance,nt,tt,node_ids=None):
        full=node_ids is None
        if full:
            self.stats["full_bvh_rays"]+=1
            it=0
            while it<self.node_count:
                if nt>=self.node_budget or tt>=self.tri_budget:
                    self.stats["budget_exhaustions"]+=1;return 2,nt,tt
                nt+=1;self.stats["node_visits"]+=1
                lo,hi,first,count,escape=self.node(it)
                if not box_hit(lo,hi,o,d,0.,distance):it=escape;continue
                if count==0:
                    it+=1;continue
                for j in range(count):
                    if tt>=self.tri_budget:
                        self.stats["budget_exhaustions"]+=1;return 2,nt,tt
                    tt+=1;self.stats["triangle_tests"]+=1
                    a,e1,e2=self.triangle(first+j)
                    if tri_hit(a,e1,e2,o,d,0.,distance):return 1,nt,tt
                it=escape
            return 0,nt,tt
        self.stats["cached_rays"]+=1
        for node_id in node_ids:
            if nt>=self.node_budget or tt>=self.tri_budget:
                self.stats["budget_exhaustions"]+=1;return 2,nt,tt
            nt+=1;self.stats["node_visits"]+=1
            lo,hi,first,count,_=self.node(int(node_id))
            if not box_hit(lo,hi,o,d,0.,distance):continue
            for j in range(count):
                if tt>=self.tri_budget:
                    self.stats["budget_exhaustions"]+=1;return 2,nt,tt
                tt+=1;self.stats["triangle_tests"]+=1
                a,e1,e2=self.triangle(first+j)
                if tri_hit(a,e1,e2,o,d,0.,distance):return 1,nt,tt
        return 0,nt,tt

    def segment(self,o,delta,dist,cell_ray,narrow_entry,nt,tt):
        entry=self.table+cell_ray*2
        offset,count=map(int,self.f[entry:entry+2])
        if count==0xffffffff:
            return self.trace(o,delta/dist,dist,nt,tt)
        data=self.table+self.mask_count*16+offset
        if narrow_entry is not None:
            noff,ncount=map(int,self.f[narrow_entry:narrow_entry+2])
            if ncount!=0xffffffff:
                count=ncount
                data=self.surface_base+4+2*self.surface_charts+noff
                self.stats["narrow_rays"]+=1
        if data+count>len(self.f):raise ValueError("cached node list outside GIW8 field")
        ids=self.f[data:data+count]
        return self.trace(o,delta/dist,dist,nt,tt,ids)

    def evaluate_receiver(self,world,gn,normal,base,metal):
        if metal>=.999 or float(base@base)<=3e-12:
            return np.zeros(3),{"coverage":0.,"unresolved_weight":0.,"node_visits":0,"triangle_tests":0,"rays":0,"outside":True}
        u=(world-self.origin)/self.spacing
        margin=.03/self.spacing
        below=u<0;above=u>(self.dims-1)
        if np.any(u< -margin) or np.any(u>self.dims-1+margin):
            self.stats["outside_domain"]+=1
            return np.zeros(3),{"coverage":0.,"unresolved_weight":0.,"node_visits":0,"triangle_tests":0,"rays":0,"outside":True}
        edge=bool(np.any(below)|np.any(above))
        if edge:self.stats["edge_receivers"]+=1
        uc=np.minimum(np.maximum(u,0.),self.dims-1)
        cell=np.minimum(uc.astype(np.int64),self.dims-2);frac=uc-cell
        sub=np.minimum((frac*8).astype(np.int64),7)
        si=cell*8+sub
        subcell=int((si[2]*self.subdims[1]+si[1])*self.subdims[0]+si[0])
        cert=0 if edge else int(self.f[self.mask_start+subcell])
        ray_origin=world+gn*self.bias
        narrow_base=None
        if edge and self.narrow_enabled:
            axes=np.flatnonzero(below|above)
            if len(axes)==1:
                axis=int(axes[0]);side=1 if above[axis] else 0
                edge_plane=self.origin[axis]+side*self.spacing[axis]*(self.dims[axis]-1)
                outside=(ray_origin[axis]-edge_plane)*(1. if side else -1.)
                if .006<=outside<=.0088:
                    a=(axis+1)%3;b=(axis+2)%3
                    face=0 if axis==0 else (2*self.subdims[1]*self.subdims[2] if axis==1 else 2*self.subdims[2]*self.subdims[0])
                    face+=side*self.subdims[a]*self.subdims[b]+si[b]*self.subdims[a]+si[a]
                    narrow_base=self.surface_base+4+16*face
        energy=np.zeros(3,dtype="f8");coverage=0.;unresolved=0.;nt=0;tt=0;rays=0
        for k in range(8):
            w=(frac[0] if k&1 else 1-frac[0])*(frac[1] if k&2 else 1-frac[1])*(frac[2] if k&4 else 1-frac[2])
            if w<=0:continue
            vis=(cert>>(2*k))&3
            if vis==2:
                self.stats["certificate_blocked"]+=1;continue
            if vis==0:
                self.stats["certificate_clear"]+=1
                corner=cell+np.array((k&1,(k>>1)&1,(k>>2)&1))
                probe=self.origin+self.spacing*corner
                delta=probe-ray_origin;dist=float(np.linalg.norm(delta))
                if dist>self.bias:
                    cell_ray=subcell*8+k
                    narrow_entry=(narrow_base+2*k) if narrow_base is not None else None
                    state,nt,tt=self.segment(ray_origin,delta,dist,cell_ray,narrow_entry,nt,tt);rays+=1
                    if state==2:
                        unresolved+=w;continue
                    if state==1:
                        self.stats["ray_blocked"]+=1;continue
                    self.stats["ray_clear"]+=1
            else:self.stats["certificate_clear"]+=1
            probe=(int((cell[2]+((k>>2)&1))*self.dims[1]+cell[1]+((k>>1)&1))*self.dims[0]+cell[0]+(k&1))
            for axis in range(3):
                nw=normal[axis]*normal[axis]
                if nw>1e-8:
                    sign=1 if normal[axis]<0 else 0
                    energy+=self.lobes[probe,axis*2+sign]*w*nw
            coverage+=w
        denom=max(coverage+unresolved,.25)
        value=energy/denom*base*((1-metal)/np.pi)
        return value,{"coverage":coverage,"unresolved_weight":unresolved,"node_visits":nt,"triangle_tests":tt,"rays":rays,"outside":False,"edge":edge}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ("capture","control","path_audit","contacts","field"):p.add_argument(k,type=Path)
    p.add_argument("--surface",type=Path,required=True);p.add_argument("--oriented",type=Path,required=True);p.add_argument("--triangle",type=Path,required=True)
    p.add_argument("--allow-subset",action="store_true",help="validate a sampled subset of volume-path witnesses instead of the original 74-pixel V55 inventory")
    p.add_argument("--include-outdoor-sky",action="store_true",help="replay the separate outdoor sky term for subset witnesses")
    p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",type=Path,required=True)
    a=p.parse_args();w,h=(1280,720) if a.resolution=="720p" else (1920,1080)
    if a.include_outdoor_sky and not a.allow_subset:p.error("--include-outdoor-sky requires --allow-subset")
    cap,ctl=Path(a.capture),Path(a.control)
    paths=json.loads(a.path_audit.read_text());contacts=json.loads(a.contacts.read_text())
    run_path=cap.parent/"run.json";run=json.loads(run_path.read_text());command=run["command"]
    required=("--bvg-repair","--bvg-surface-gi","--bvg-chart50-refined","--bvg-triangle-gi","--bvg-oriented-grid","--bvg-warped-triangle")
    if any(flag not in command for flag in required) or any(flag in command for flag in ("--bvg-fallback-fine","--bvg-sentinel-cache","--bvg-fallback-shell")):raise ValueError("unexpected GI shader/appendix mode")
    if paths["resolution"]!=a.resolution:raise ValueError("path audit resolution mismatch")
    if a.allow_subset:
        if paths["path_counts"].get("volume",0)<=0 or sum(paths["path_counts"].values())!=len(paths["rows"]):raise ValueError("invalid subset GI dispatch inventory")
    elif paths["path_counts"]!={"oriented":0,"triangle":2,"chart":56,"volume":74}:
        raise ValueError("unexpected original V55 GI dispatch inventory")
    if paths["chart_sha256"]!=digest(a.surface) or paths["oriented_sha256"]!=digest(a.oriented) or paths["triangle_sha256"]!=digest(a.triangle):raise ValueError("surface dispatch field provenance mismatch")
    if contacts["resolution"]!=a.resolution or contacts["target_hdr_sha256"]!=digest(cap/"plane3.raw") or contacts["control_hdr_sha256"]!=digest(ctl/"plane3.raw"):raise ValueError("contact capture provenance mismatch")
    for f,hsh in contacts["source_sha256"].items():
        if digest(cap/f)!=hsh:raise ValueError("capture source changed: "+f)
    for f in ("plane0.raw","plane1.raw","plane2.raw","visibility.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw","raster_plane.raw"): 
        if digest(cap/f)!=digest(ctl/f):raise ValueError("GI-zero control input mismatch: "+f)
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    cc=np.fromfile(ctl/"camera.raw","<f4").astype("f8").reshape(48,4);c0=c.copy();c0[46,0]=0
    if c[46,0]!=1 or c[46,3]!=3 or not np.array_equal(c0,cc):raise ValueError("unexpected GI camera policy")
    hdr=np.fromfile(cap/"plane3.raw","<f4").reshape(h,w,4).astype("f8")
    direct=np.fromfile(ctl/"plane3.raw","<f4").reshape(h,w,4).astype("f8")
    dep=np.fromfile(cap/"plane2.raw","<f4").reshape(h,w).astype("f8")
    emission=np.fromfile(cap/"emission.raw","<f2").reshape(h,w,4).astype("f8")
    sn=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4)[...,:3].astype("f8")
    sn/=np.maximum(np.linalg.norm(sn,axis=-1,keepdims=True),1e-30)
    material=np.fromfile(cap/"plane0.raw","u1").reshape(h,w,4).astype("f8")/255
    vol={tuple(q["pixel"]):q for q in paths["rows"] if q["path"]=="volume"}
    if len(vol)!=paths["path_counts"]["volume"]:raise ValueError("duplicate volume pixels")
    masks={}
    for q in contacts["rows"]:
        for key in ("pixel","outward_pixel"):masks.setdefault(tuple(q[key]),set()).add(q["mask"])
    field=VolumeField(a.field,a.surface)
    rows=[]
    for xy,q in sorted(vol.items()):
        x,y=xy
        if not (0<=x<w and 0<=y<h) or dep[y,x]>=1:raise ValueError("invalid volume receiver")
        if hdr[y,x,3]!=direct[y,x,3]:raise ValueError("GI-on/off depth mismatch")
        if emission[y,x,3]>1.0:raise ValueError("leaf term contaminates GI delta")
        d=float(dep[y,x]);zc=d if d<1.0 else .999999
        distance=float(c[4,1]/(zc-c[4,0]))
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        world=c[0,:3]+ray*distance
        if world[0]>c[46,1] and not a.include_outdoor_sky:raise ValueError("outdoor sky term contaminates GI delta")
        zx=float(dep[y,min(x^1,w-1)]);zy=float(dep[min(y^1,h-1),x])
        zx=zx if zx<1.0 else .999999;zy=zy if zy<1.0 else .999999
        sx=1.0 if (x&1)==0 else -1.0;sy=1.0 if (y&1)==0 else -1.0
        ddx=-distance*(zx-zc)/(zx-c[4,0])*sx;ddy=-distance*(zy-zc)/(zy-c[4,0])*sy
        step_x=2*c[4,2]*c[1,:3];step_y=2*c[4,3]*c[2,:3]
        dx=ray*ddx+step_x*(distance+sx*ddx);dy=ray*ddy+step_y*(distance+sy*ddy)
        dz=max(abs(ddx),abs(ddy));threshold=max(.04,distance*.025)
        if c[47,0]>2.5 and dz>threshold and d<1.0:
            px=x-int(sx);py=y-int(sy)
            if 0<=px<w:
                qd=float(dep[y,px])
                if qd<1.0:
                    v=distance*(qd-zc)/(qd-c[4,0])*sx
                    if abs(v)<abs(ddx):ddx=v;dx=ray*v+step_x*(distance-sx*v)
            if 0<=py<h:
                qd=float(dep[py,x])
                if qd<1.0:
                    v=distance*(qd-zc)/(qd-c[4,0])*sy
                    if abs(v)<abs(ddy):ddy=v;dy=ray*v+step_y*(distance-sy*v)
            dz=max(abs(ddx),abs(ddy))
        gn=np.cross(dx,dy);gn2=float(gn@gn)
        if dz>threshold or gn2<1e-14:gn=sn[y,x].copy()
        else:gn/=math.sqrt(gn2)
        if gn@sn[y,x]<0:gn=-gn
        base=material[y,x,:3];metal=float(material[y,x,3]);actual=hdr[y,x,:3]-direct[y,x,:3]
        volume,stats=field.evaluate_receiver(world,gn,sn[y,x],base,metal)
        sky=outdoor_sky(world,sn[y,x],base,metal,c) if a.include_outdoor_sky else np.zeros(3)
        predicted=volume+sky
        err=float(np.max(np.abs(actual-predicted)/np.maximum(.1,np.maximum(actual,predicted))))
        rows.append({"pixel":[x,y],"masks":sorted(masks.get(xy,set())),"world":world.tolist(),"normal":sn[y,x].tolist(),"geometric_normal":gn.tolist(),
                     "actual_gi":actual.tolist(),"predicted_gi":predicted.tolist(),"volume_gi":volume.tolist(),"outdoor_sky":sky.tolist(),"scaled_error":err,**stats})
    errors=np.array([r["scaled_error"] for r in rows])
    summary={"resolution":a.resolution,"volume_receivers":len(rows),"passed":int((errors<=.003).sum()),"over_003":int((errors>.003).sum()),
             "max_scaled_error":float(errors.max()),"p95_scaled_error":float(np.percentile(errors,95)),"median_scaled_error":float(np.median(errors)),
             "zero_actual":int(sum(bool(np.all(np.array(r["actual_gi"])==0)) for r in rows)),"zero_predicted":int(sum(bool(np.all(np.array(r["predicted_gi"])==0)) for r in rows)),
             "coverage_sum":float(sum(float(r["coverage"]) for r in rows)),"unresolved_weight_sum":float(sum(float(r["unresolved_weight"]) for r in rows)),
             "edge_receivers":int(sum(bool(r.get("edge",False)) for r in rows)),
             "field_sha256":digest(a.field),"surface_sha256":digest(a.surface),"oriented_sha256":digest(a.oriented),"triangle_sha256":digest(a.triangle),
             "run_sha256":digest(run_path),"path_counts":paths["path_counts"],"path_audit_sha256":digest(a.path_audit),"contacts_sha256":digest(a.contacts),
             "capture_hdr_sha256":digest(cap/"plane3.raw"),"control_hdr_sha256":digest(ctl/"plane3.raw"),"visibility_and_bvh_stats":field.stats,
             "scope":__doc__.strip(),"rows":rows}
    a.output.write_text(json.dumps(summary,indent=2,allow_nan=False),encoding="utf-8")
    print(json.dumps({k:v for k,v in summary.items() if k!="rows"},indent=2),flush=True)
    return 0 if not summary["over_003"] else 2

if __name__=="__main__":raise SystemExit(main())
