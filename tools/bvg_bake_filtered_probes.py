"""Offline finite-support visibility integration of existing baked irradiance.
No image-space filtering, invented ambient or runtime ray budget exhaustion.
Static six verified room planes, optional mesh-derived additional planes;
uncharted geometry retains original GI.
"""
import argparse,json,hashlib,time,math
from pathlib import Path
import numpy as np
from numba import njit,prange
from bvg_bake_surface_transport import trace,unit

@njit
def radical(n,base):
    f=1.;out=0.
    while n:
        f/=base;out+=f*(n%base);n//=base
    return out

@njit(parallel=True)
def integrate(points,faces,samples,support,origin,spacing,dims,bias,lobes,nodes,bounds,a,e1,e2):
    out=np.zeros((len(points),3),np.float64)
    for i in prange(len(points)):
        p=points[i];face=faces[i];n=np.zeros(3);n[face//2]=1. if face%2==0 else -1.
        o=p+n*bias
        u=np.minimum(np.maximum((p-origin)/spacing,0.),dims-1)
        cell=np.minimum(u.astype(np.int64),dims-2);f=u-cell
        coverage=0.;energy=np.zeros(3)
        for k in range(8):
            corner=cell+np.array((k&1,(k>>1)&1,(k>>2)&1))
            w=1.
            for j in range(3):w*=f[j] if (k>>j)&1 else 1-f[j]
            if w<=0:continue
            q=origin+spacing*corner;clear=0
            for j in range(samples):
                # Same low-discrepancy sample sequence at every chart point.
                # This is an integral over a finite volume, not a random frame.
                off=np.array((radical(j+1,2),radical(j+1,3),radical(j+1,5)))*2-1
                end=np.minimum(np.maximum(q+support*off,origin),origin+spacing*(dims-1))
                d=end-o;dist=math.sqrt(np.dot(d,d))
                if dist<=bias or trace(o,d/dist,dist,nodes,bounds,a,e1,e2,True)[0]<0:clear+=1
            w*=clear/samples
            probe=(corner[2]*dims[1]+corner[1])*dims[0]+corner[0]
            energy+=lobes[probe,face]*w;coverage+=w
        out[i]=energy/max(coverage,.25)
    return out.astype(np.float32)

def fnv(words):
    h=14695981039346656037
    for v in words:h=((h^int(v))*1099511628211)&0xffffffffffffffff
    return [h&0xffffffff,h>>32]

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("field",type=Path);p.add_argument("capture",type=Path);p.add_argument("manifest",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--step",type=float,default=.08);p.add_argument("--samples",type=int,default=64);p.add_argument("--support",type=float,default=.35);p.add_argument("--mesh-charts",action="store_true");a=p.parse_args()
    if not .04<=a.step<=.2 or not 16<=a.samples<=256 or not .1<=a.support<=.5:raise ValueError("bounded bake")
    start=time.monotonic();f=np.fromfile(a.field,"<u4")
    if f[0]!=0x47495738 or f[1]!=len(f):raise ValueError("GIW5 required")
    b=f[16:16+int(f[3])];packed=b[4:int(b[2])].reshape(-1,12)
    nodes=packed.astype("i8");bounds=packed.view("<f4").astype("f8")
    tri=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    v=tri[:,0].copy();e1=tri[:,1]-v;e2=tri[:,2]-v;g=np.cross(e1,e2)
    g/=np.maximum(np.linalg.norm(g,axis=1,keepdims=True),1e-30)
    origin=f[8:11].view("<f4").astype("f8");spacing=f[12:15].view("<f4").astype("f8");dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)],"i8")
    bias=float(f[11:12].view("<f4")[0]);lobes=f[int(f[4]):int(f[4])+96*int(f[5])].view("<f4").reshape(-1,6,16)[:,:,:3].astype("f8")
    lo=np.array([1.56,32.76,-5.42]);hi=np.array([9.41,36.62,5.38])
    points=[];faces=[];charts=[];off=0
    for face in range(6):
        axis=face//2;sign=1 if face%2==0 else -1;uv=[j for j in range(3) if j!=axis];plane=lo[axis] if sign>0 else hi[axis]
        same=(abs(tri[:,:,axis]-plane).max(1)<.001)&(g[:,axis]*sign>.99)
        if not same.any():raise ValueError("unverified surface")
        w,h=np.ceil((hi[uv]-lo[uv])/a.step).astype(int)+1
        yy,xx=np.mgrid[:h,:w];pts=np.empty((h*w,3),"f8");pts[:,axis]=plane
        pts[:,uv[0]]=lo[uv[0]]+(hi[uv[0]]-lo[uv[0]])*xx.ravel()/(w-1)
        pts[:,uv[1]]=lo[uv[1]]+(hi[uv[1]]-lo[uv[1]])*yy.ravel()/(h-1)
        points.append(pts);faces.append(np.full(len(pts),face,"i8"))
        charts.append(dict(face=face,plane=float(plane),lo=lo[uv].tolist(),hi=hi[uv].tolist(),width=int(w),height=int(h),offset=off,source_triangles=int(same.sum())))
        off+=len(pts)
    if a.mesh_charts:
        # Derive additional chart planes from actual source triangles. No
        # camera or screen-space regions enter selection. Sort by face/plane.
        tri_lo=tri.min(1);tri_hi=tri.max(1);areas=.5*np.linalg.norm(np.cross(e1,e2),axis=1)
        inside=((tri_lo<=hi)&(tri_hi>=lo)).all(1);candidates=[]
        for face in range(6):
            axis=face//2;sign=1 if face%2==0 else -1;uv=[j for j in range(3) if j!=axis]
            ids=np.flatnonzero(inside&(g[:,axis]*sign>.99999)&(np.ptp(tri[:,:,axis],axis=1)<.0002))
            key=np.rint(tri[ids,:,axis].mean(1)*1000).astype(int)
            for k in np.unique(key):
                ix=ids[key==k];plane=float(np.median(tri[ix,:,axis]))
                if abs(plane-charts[face]["plane"])<=.006 or not lo[axis]<=plane<=hi[axis]:continue
                area=float(areas[ix].sum())
                if area<.035:continue
                mn=np.maximum(tri_lo[ix].min(0),lo)[uv];mx=np.minimum(tri_hi[ix].max(0),hi)[uv]
                if (mx-mn<.008).any():continue
                w,h=np.ceil((mx-mn)/min(a.step,.06)).astype(int)+1
                if max(w,h)>512:continue
                candidates.append((area,face,plane,mn,mx,int(w),int(h),len(ix)))
        chosen=[];used=off
        for c in sorted(candidates,key=lambda x:(-x[0],x[1],x[2])):
            _,face,plane,mn,mx,w,h,count=c
            # Plane bins that would overlap selection tolerances are excluded.
            if any(k[1]==face and abs(k[2]-plane)<.004 for k in chosen):continue
            if len(chosen)>=186 or used+w*h>240000:continue
            chosen.append(c);used+=w*h
        for area,face,plane,mn,mx,w,h,count in sorted(chosen,key=lambda x:(x[1],x[2])):
            axis=face//2;uv=[j for j in range(3) if j!=axis]
            yy,xx=np.mgrid[:h,:w];pts=np.empty((h*w,3),"f8");pts[:,axis]=plane
            pts[:,uv[0]]=mn[0]+(mx[0]-mn[0])*xx.ravel()/(w-1)
            pts[:,uv[1]]=mn[1]+(mx[1]-mn[1])*yy.ravel()/(h-1)
            points.append(pts);faces.append(np.full(len(pts),face,"i8"))
            charts.append(dict(face=face,plane=plane,lo=mn.tolist(),hi=mx.tolist(),width=w,height=h,offset=off,source_triangles=count,source_area_m2=area))
            off+=len(pts)
        print("Mesh-derived extra charts",len(chosen),"of",len(candidates),flush=True)
    print("Baking finite-support probe visibility",off,"texels",a.samples,"rays per probe",flush=True)
    energy=integrate(np.concatenate(points),np.concatenate(faces),a.samples,a.support,origin,spacing,dims,bias,lobes,nodes,bounds,v,e1,e2)
    if not np.isfinite(energy).all() or (energy<0).any():raise ValueError("invalid energy")
    head=4+10*len(charts);header=np.zeros(head,"<u4");header[:4]=[0x42534733 if a.mesh_charts else 0x42534732,head+4*len(energy)+141,len(charts),len(energy)]
    for i,c in enumerate(charts):
        j=4+10*i;header[j:j+4]=[c["face"],c["width"],c["height"],head+4*c["offset"]]
        header[j+4:j+9]=np.array([c["plane"],*c["lo"],*c["hi"]],"<f4").view("<u4")
    payload=np.zeros((len(energy),4),"<f4");payload[:,:3]=energy;payload[:,3]=1
    cam=np.fromfile(a.capture/"camera.raw","<u4").reshape(48,4)
    records=np.fromfile(a.capture/"light_records.raw","<u4")
    meta=np.concatenate((np.array(fnv(f)+fnv(a.manifest.read_bytes()),"<u4"),cam[5:7].ravel(),cam[46,2:3],records))
    if len(meta)!=141:raise ValueError("light records")
    with a.output.open("xb") as stream:np.concatenate((header,payload.view("<u4").ravel(),meta)).tofile(stream)
    report={"scope":__doc__,"charts":charts,"texels":len(energy),"samples":a.samples,"support_half_extent_m":a.support,"seconds":time.monotonic()-start,"mean":energy.mean(0).tolist(),"zero":int(np.all(energy==0,1).sum()),"field_sha256":hashlib.sha256(a.field.read_bytes()).hexdigest(),"output_sha256":hashlib.sha256(a.output.read_bytes()).hexdigest()}
    a.output.with_suffix(".json").write_text(json.dumps(report,indent=2));print(json.dumps(report),flush=True)
if __name__=="__main__":main()
