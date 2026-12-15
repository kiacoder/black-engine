"""Offline world-space diffuse surface transport for the static Station region.

Deterministic cosine-hemisphere quadrature, exact regional BVH visibility,
two diffuse interactions, downward finite emitter samples, direct sun and
emission. Primary misses are not lit by invented ambient. Regional proxy
materials and source geometry are approximations, not a full scene path tracer.
"""
import argparse,json,hashlib,time,math
from pathlib import Path
import numpy as np
from numba import njit,prange

@njit(inline="always")
def dot(a,b):
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]

@njit(inline="always")
def cross(a,b):
    return np.array((a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]))

@njit(inline="always")
def unit(v):
    return v/math.sqrt(max(dot(v,v),1e-30))

@njit(inline="always")
def box(o,d,lo,hi,mx):
    mn=.0001
    for j in range(3):
        if abs(d[j])<1e-14:
            if o[j]<lo[j] or o[j]>hi[j]:return False
        else:
            a=(lo[j]-o[j])/d[j];b=(hi[j]-o[j])/d[j]
            mn=max(mn,min(a,b));mx=min(mx,max(a,b))
            if mx<mn:return False
    return True

@njit(inline="always")
def tri_t(o,d,a,e1,e2,mx):
    p=cross(d,e2);det=dot(e1,p)
    if abs(det)<1e-12:return mx
    s=o-a;u=dot(s,p)/det
    if u<0 or u>1:return mx
    q=cross(s,e1);v=dot(d,q)/det
    if v<0 or u+v>1:return mx
    t=dot(e2,q)/det
    return t if .0001<t<mx else mx

@njit
def trace(o,d,mx,nodes,bounds,a,e1,e2,anyhit):
    node=0;hit=-1
    while node<len(nodes):
        if not box(o,d,bounds[node,:3],bounds[node,4:7],mx):
            node=nodes[node,8];continue
        count=nodes[node,7]
        if count==0:
            node+=1;continue
        for j in range(count):
            i=nodes[node,3]+j
            t=tri_t(o,d,a[i],e1[i],e2[i],mx)
            if t<mx:
                if anyhit:return i,t
                mx=t;hit=i
        node=nodes[node,8]
    return hit,mx

@njit(inline="always")
def hemisphere(n,u,v):
    # Stable orthonormal basis; cosine-distributed hemisphere.
    helper=np.array((0.,1.,0.)) if abs(n[1])<.9 else np.array((1.,0.,0.))
    t=unit(cross(helper,n));b=cross(n,t)
    r=math.sqrt(u);phi=2*math.pi*v
    return t*(r*math.cos(phi))+b*(r*math.sin(phi))+n*math.sqrt(1-u)

@njit
def incoming(p,n,records,sun,sunrgb,extent,u,v,nodes,bounds,a,e1,e2):
    out=np.zeros(3);origin=p+n*.002
    cos=max(dot(n,sun),0.)
    if cos>0 and trace(origin,sun,100.,nodes,bounds,a,e1,e2,True)[0]<0:
        out+=sunrgb*cos
    for i in range(len(records)):
        # Square down-facing emitter, one stratified emitter sample per path.
        pr=records[i,0];ci=records[i,1]
        q=pr[:3].copy()
        q[0]+=(2*((u+i*.61803398875)%1)-1)*extent/math.sqrt(2.)
        q[2]+=(2*((v+i*.41421356237)%1)-1)*extent/math.sqrt(2.)
        delta=q-p;d2=dot(delta,delta)
        if d2<=1e-8 or d2>=pr[3]*pr[3] or delta[1]<=0:continue
        d=math.sqrt(d2);l=delta/d;cos=dot(n,l)
        if cos<=0:continue
        if trace(origin,l,max(.0002,d-.004),nodes,bounds,a,e1,e2,True)[0]>=0:continue
        fall=1-(d2/(pr[3]*pr[3]))**2
        out+=ci[:3]*(ci[3]*fall*fall*l[1]*cos/max(d2+extent*extent,.01))
    return out

@njit(parallel=True)
def bake(points,norms,samples,records,sun,sunrgb,extent,nodes,bounds,a,e1,e2,normal,albedo,emission,bounces):
    output=np.zeros((len(points),3),np.float64)
    for i in prange(len(points)):
        p=points[i];n=norms[i];acc=np.zeros(3)
        # Cranley-Patterson offsets decorrelate neighboring chart texels.
        # Fixed sequence, no mutable RNG or view dependency.
        rot=(math.sin((i+1)*12.9898)*43758.5453)%1.
        for j in range(samples):
            u=(j+.5)/samples;v=(j*.6180339887498949+rot)%1.
            d=hemisphere(n,u,v)
            origin=p+n*.002;throughput=np.ones(3)
            for bounce in range(bounces):
                hit,t=trace(origin,d,100.,nodes,bounds,a,e1,e2,False)
                if hit<0:break
                hit=int(hit);q=origin+d*t;gn=normal[hit].copy()
                # Two-sided opaque regional material proxy, same blocker geometry.
                if dot(gn,d)>0:gn=-gn
                du=(j*.7548776662466927+bounce*.38196601125+rot)%1.
                dv=(j*.5698402909980532+bounce*.70710678118+rot)%1.
                rad=emission[hit]+albedo[hit]*incoming(q,gn,records,sun,sunrgb,extent,du,dv,nodes,bounds,a,e1,e2)/math.pi
                acc+=throughput*rad
                throughput*=albedo[hit]
                d=hemisphere(gn,du,dv);origin=q+gn*.002
        output[i]=acc*(math.pi/samples)
    return output.astype(np.float32)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("snapshot",type=Path);p.add_argument("capture",type=Path);p.add_argument("output",type=Path)
    p.add_argument("--step",type=float,default=.12);p.add_argument("--samples",type=int,default=64)
    p.add_argument("--bounces",type=int,choices=(1,2),default=2)
    args=p.parse_args()
    if not .04<=args.step<=.25 or not 16<=args.samples<=512:raise ValueError("bounded chart bake")
    start=time.monotonic();f=np.fromfile(args.snapshot,"<u4")
    if f[0]!=0x47495331 or len(f)!=4+sum(map(int,f[1:4])):raise ValueError("snapshot ABI")
    b=f[4:4+int(f[1])];params=f[4+int(f[1]):4+int(f[1])+int(f[2])]
    packed_nodes=b[4:int(b[2])].reshape(-1,12);bounds=packed_nodes.view("<f4").astype("f8");nodes=packed_nodes.astype("i8")
    tri=b[int(b[2]):].reshape(-1,12);t=tri.view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    a=t[:,0].copy();e1=t[:,1]-a;e2=t[:,2]-a
    gn=np.cross(e1,e2);gn/=np.maximum(np.linalg.norm(gn,axis=1,keepdims=True),1e-30)
    materials=params[8:int(params[6])].reshape(-1,8).view("<f4").astype("f8")
    albedo=materials[tri[:,3],:3].copy();emission=materials[tri[:,3],4:7].copy()
    camera=np.fromfile(args.capture/"camera.raw","<f4").reshape(48,4).astype("f8")
    records=np.fromfile(args.capture/"light_records.raw","<f4").reshape(-1,2,4).astype("f8")
    sun=unit(camera[5,:3]);sunrgb=camera[6,:3]*camera[6,3];extent=float(camera[46,2])
    if len(records)!=16 or extent!=float(np.float32(.55)):raise ValueError("expected Station downward emitter policy")
    lo=np.array([1.56,32.76,-5.42]);hi=np.array([9.41,36.62,5.38])
    points=[];norms=[];charts=[];off=0
    for face in range(6):
        axis=face//2;sign=1 if face%2==0 else -1
        uv=[i for i in range(3) if i!=axis];plane=lo[axis] if sign>0 else hi[axis]
        same=(abs(t[:,:,axis]-plane).max(1)<.001)&(gn[:,axis]*sign>.99)
        if not same.any():raise ValueError("unverified room plane")
        w,h=np.ceil((hi[uv]-lo[uv])/args.step).astype(int)+1
        yy,xx=np.mgrid[:h,:w];pts=np.empty((h*w,3),"f8");pts[:,axis]=plane
        pts[:,uv[0]]=lo[uv[0]]+(hi[uv[0]]-lo[uv[0]])*xx.ravel()/(w-1)
        pts[:,uv[1]]=lo[uv[1]]+(hi[uv[1]]-lo[uv[1]])*yy.ravel()/(h-1)
        n=np.zeros(3);n[axis]=sign
        points.append(pts);norms.append(np.broadcast_to(n,pts.shape).copy())
        charts.append(dict(face=face,plane=float(plane),lo=lo[uv].tolist(),hi=hi[uv].tolist(),width=int(w),height=int(h),offset=off,source_triangles=int(same.sum())))
        off+=len(pts)
    print("Baking",off,"world surface texels",args.samples,"paths",args.bounces,"bounces",flush=True)
    energy=bake(np.concatenate(points),np.concatenate(norms),args.samples,records,sun,sunrgb,extent,nodes,bounds,a,e1,e2,gn,albedo,emission,args.bounces)
    if not np.isfinite(energy).all() or (energy<0).any():raise ValueError("invalid irradiance")
    # ABI: magic, total words, six chart count, payload texels; chart records
    # face, width, height, absolute payload offset, plane, loUV, hiUV, reserved.
    header=np.zeros(4+10*len(charts),"<u4");header[:4]=[0x42534731,len(header)+4*len(energy),len(charts),len(energy)]
    for i,c in enumerate(charts):
        j=4+10*i;header[j:j+4]=[c["face"],c["width"],c["height"],len(header)+4*c["offset"]]
        header[j+4:j+9]=np.array([c["plane"],*c["lo"],*c["hi"]],"<f4").view("<u4")
    payload=np.zeros((len(energy),4),"<f4");payload[:,:3]=energy;payload[:,3]=1
    with args.output.open("xb") as file:np.concatenate((header,payload.view("<u4").ravel())).tofile(file)
    report={"scope":__doc__,"charts":charts,"texels":len(energy),"samples":args.samples,"bounces":args.bounces,"seconds":time.monotonic()-start,
            "mean":energy.mean(0).tolist(),"max":energy.max(0).tolist(),"zero":int(np.all(energy==0,1).sum()),
            "snapshot_sha256":hashlib.sha256(args.snapshot.read_bytes()).hexdigest(),"camera_sha256":hashlib.sha256((args.capture/"camera.raw").read_bytes()).hexdigest(),
            "light_records_sha256":hashlib.sha256((args.capture/"light_records.raw").read_bytes()).hexdigest(),"output_sha256":hashlib.sha256(args.output.read_bytes()).hexdigest()}
    args.output.with_suffix(".json").write_text(json.dumps(report,indent=2));print(json.dumps(report),flush=True)
if __name__=="__main__":main()
