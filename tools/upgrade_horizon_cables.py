from pathlib import Path
import numpy as np
import json
from upgrade_horizon_furniture import ROOT,load,save,read,append
SRC=ROOT/'architecture/v48_cables/cables.glb'
OUT=ROOT/'architecture/v59_cable_quality'
SCENE=ROOT/'scenes/v59_cable_quality'
def main():
    assert not OUT.exists() and not SCENE.exists()
    j,data=load(SRC);pr=j['meshes'][0]['primitives'][0]
    old={k:read(j,data,v) for k,v in pr['attributes'].items()}
    p=old['POSITION'];idx=read(j,data,pr['indices']).reshape(-1,3)
    ids=np.flatnonzero(p[:,1]<33.6)
    assert len(ids)==360 and np.array_equal(ids,np.arange(ids[0],len(p)))
    start=ids[0];assert np.all((idx<start).all(1)|(idx>=start).all(1))
    pos=list(p[:start]);norm=list(old['NORMAL'][:start]);uv=list(old['TEXCOORD_0'][:start]);tri=idx[(idx<start).all(1)].ravel().tolist()
    for i in range(start,len(p),36):
        rings=p[i:i+36].reshape(6,6,3)
        center=rings.mean(1);radius=float(np.linalg.norm(rings-center[:,None,:],axis=2).mean())
        assert .009<radius<.015 and np.max(np.abs(center[:,2]-center[0,2]))<1e-4
        # Endpoint-preserving corner cutting. The centerline stays inside the
        # original convex hull, preserves the cable anchors and eliminates kinks.
        curve=center.astype(np.float64)
        for _ in range(3):
            a=curve[:-1];b=curve[1:]
            curve=np.vstack((curve[0],np.stack((.75*a+.25*b,.25*a+.75*b),axis=1).reshape(-1,3),curve[-1]))
        direction=np.gradient(curve,axis=0);direction/=np.linalg.norm(direction,axis=1)[:,None]
        side=np.cross(direction,np.array([0.,0.,1.]));side/=np.linalg.norm(side,axis=1)[:,None]
        axis=np.cross(direction,side);N=10;offset=len(pos);tex=old['TEXCOORD_0'][i]
        for c,u,v in zip(curve,side,axis):
            for theta in np.arange(N)*2*np.pi/N:
                n=np.cos(theta)*u+np.sin(theta)*v
                pos.append(c+radius*n);norm.append(n);uv.append(tex)
        for k in range(len(curve)-1):
            for a in range(N):
                x=offset+k*N+a;y=offset+k*N+(a+1)%N;z=x+N;t=y+N;tri.extend((x,y,z,y,t,z))
        for end in (0,len(curve)-1):
            mid=len(pos);normal=direction[end]*(1 if end else -1);pos.append(curve[end]);norm.append(normal);uv.append(tex)
            # Duplicate end-ring normals for flat caps.
            cap=len(pos)
            for a in range(N):pos.append(pos[offset+end*N+a]);norm.append(normal);uv.append(tex)
            for a in range(N):tri.extend((mid,cap+a,cap+(a+1)%N))
        assert np.allclose(curve[0],center[0]) and np.allclose(curve[-1],center[-1])
    pos=np.array(pos,dtype=np.float32);norm=np.array(norm,dtype=np.float32);uv=np.array(uv,dtype=np.float32);tri=np.array(tri,dtype=np.uint32).reshape(-1,3)
    t=pos[tri];cross=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0]);assert np.isfinite(pos).all() and np.min(np.linalg.norm(cross,axis=1))>1e-10
    flip=np.sum(cross*norm[tri].mean(1),axis=1)<0;tri[flip]=tri[flip][:,[0,2,1]]
    pr['attributes']={k:append(j,data,v,typ,34962) for k,v,typ in [('POSITION',pos,'VEC3'),('NORMAL',norm,'VEC3'),('TEXCOORD_0',uv,'VEC2')]}
    pr['indices']=append(j,data,tri.ravel(),'SCALAR',34963)
    OUT.mkdir(parents=True);SCENE.mkdir(parents=True);save(OUT/'cables.glb',j,data)
    s=(ROOT/'scenes/v58_furniture_quality/scene.txt').read_text();oldpath='architecture/v48_cables/cables.glb';assert s.count(oldpath)==1
    (SCENE/'scene.txt').write_text(s.replace(oldpath,'architecture/v59_cable_quality/cables.glb'))
    report={'smoothed_desk_cables':10,'preserved_other_cables':28,'old_triangles':len(idx),'new_triangles':len(tri),'endpoints_preserved':True,'gi_requires_rebake':True}
    (OUT/'metrics.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
if __name__=='__main__':main()
