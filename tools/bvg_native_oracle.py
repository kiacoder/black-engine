"""Independent FP64 direct-light reference for the native GI-zero Station fixture.
Reads visibility and point depth maps as inputs. Brute-forces all authored lights,
never trusts GPU cluster membership. This checks BRDF and atlas sampling, not
independent caster rasterization or baked indirect transport.
"""
import json
from pathlib import Path
import numpy as np
from black_visual_guardian import Guardian,PROFILE
from bvg_oracle import unit

def brdf(base,metal,n,rough,v,l,incoming):
    nl=np.maximum(np.sum(n*l,axis=1),0);nv=np.maximum(np.sum(n*v,axis=1),0)
    hv=l+v;half=unit(hv);nh=np.maximum(np.sum(n*half,axis=1),0);vh=np.maximum(np.sum(v*half,axis=1),0)
    a2=rough**4;den=(1-nh*nh)+nh*nh*a2
    distribution=a2/(np.pi*np.maximum(den**2,1e-14))
    smith=.5/np.maximum(nl*np.sqrt(nv*nv*(1-a2)+a2)+nv*np.sqrt(nl*nl*(1-a2)+a2),1e-7)
    f0=.04*(1-metal[:,None])+base*metal[:,None];f=f0+(1-f0)*(1-vh[:,None])**5
    radiance=((1-f)*(1-metal[:,None])*base/np.pi+(distribution*smith)[:,None]*f)*incoming*nl[:,None]
    return np.where(((nl>0)&(nv>0)&(np.sum(hv*hv,axis=1)>=1e-10))[:,None],radiance,0)

def point_visibility(q,radius,gn,atlas,i,sample=None,metric_bias=False):
    a=abs(q);axis=np.argmax(a,axis=1);z=a[np.arange(len(q)),axis];near=.1;guard=1.015625;tile=130 if sample is not None else 260
    valid=z>=near
    f=axis*2+(q[np.arange(len(q)),axis]<0)
    transforms=np.array([[[0,0,-1],[0,1,0]],[[0,0,1],[0,1,0]],[[1,0,0],[0,0,-1]],[[1,0,0],[0,0,1]],[[1,0,0],[0,1,0]],[[-1,0,0],[0,1,0]]])
    p=np.einsum("nij,nj->ni",transforms[f],q)
    pn=np.einsum("nij,nj->ni",transforms[f],gn)
    denom=np.maximum(z,near)
    center=(.5+p*np.array([1,-1])/(2*denom[:,None]*guard))*tile-.5
    origin=np.floor(center).astype(int);fraction=center-origin
    depth=radius/(radius-near)*(1-near/denom)
    pd=np.sum(gn*q,axis=1);slope=abs(pd)>0
    grazing=np.clip(abs(pd)/(1e-3*np.maximum(np.linalg.norm(q,axis=1),1e-4)),0,1)
    fade=grazing*grazing*(3-2*grazing)
    grad=np.zeros_like(p)
    grad[slope]=-radius/(radius-near)*near*2*guard*pn[slope]*[1,-1]/(np.sign(pd[slope,None])*np.maximum(abs(pd[slope,None]),1e-3*np.maximum(np.linalg.norm(q[slope],axis=1,keepdims=True),1e-4))*tile)
    slot=i*6+f;base=np.column_stack(((slot%12)*260,(slot//12)*260))
    if sample is not None:base+=np.array([sample&1,sample>>1])*tile
    visibility=np.zeros(len(q));amb=np.zeros(len(q),bool)
    # A cube-face tie may switch the atlas face under FP32 reconstruction.
    ordered=np.sort(a,axis=1)
    amb|=(ordered[:,-1]-ordered[:,-2])<2e-5*np.maximum(1,z)
    for y in range(2):
        for x in range(2):
            tap=np.clip(origin+[x,y],0,tile-1)
            w=(fraction[:,0] if x else 1-fraction[:,0])*(fraction[:,1] if y else 1-fraction[:,1])
            corrected=depth+np.clip(np.sum(grad*(tap-center),axis=1),-.002,.002)*fade
            if metric_bias:
                A=radius/(radius-near);tapz=A*near/np.maximum(A-corrected,1e-6)
                corrected-=np.maximum(0,A*near*(1/np.maximum(near,tapz-.005)-1/tapz))
            else:corrected-=.00035
            stored=atlas[base[:,1]+tap[:,1],base[:,0]+tap[:,0]]
            visibility+=w*(corrected<=stored)
            amb|=abs(corrected-stored)<5e-6
    return np.where(valid,visibility,1),amb&valid

def evaluate(capture,resolution,max_samples=150000,view=None):
    w,h=(1280,720) if resolution=="720p" else (1920,1080)
    profile=json.loads(PROFILE.read_text())
    if view is not None:
        from bvg_holdout_view import check_pose
        c=np.fromfile(Path(capture)/"camera.raw","<f4").astype("f8").reshape(48,4)
        check_pose(c,view)
        profile.update(camera_eye=c[0,:3].tolist(),camera_forward=c[3,:3].tolist())
    g=Guardian(capture,profile,w,h)
    c=g.camera().astype("f8")
    if c[46,0]!=0:raise ValueError("native direct oracle requires GI-zero control")
    d=g.array("plane2.raw","<f4",1)[:,:,0].astype("f8");hdr=g.array("plane3.raw","<f4",4)
    if not np.isfinite(d).all() or not np.isfinite(hdr).all():raise ValueError("invalid native buffers")
    yy,xx=np.nonzero(d<1)
    if not len(xx) or not 1<=max_samples<=2_100_000:raise ValueError("sample bounds")
    if len(xx)>max_samples:
        select=np.linspace(0,len(xx)-1,max_samples,dtype=int);yy,xx=yy[select],xx[select]
    def reconstruct(y,x):
        dist=c[4,1]/(np.where(d[y,x]<1,d[y,x],.999999)-c[4,0])
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
        return c[0,:3]+ray*dist[:,None],dist,ray
    pos,z,ray=reconstruct(yy,xx)
    p0,z0,_=reconstruct(yy,xx&~1);p1,z1,_=reconstruct(yy,(xx&~1)+1)
    p2,z2,_=reconstruct(yy&~1,xx);p3,z3,_=reconstruct((yy&~1)+1,xx)
    dx=p1-p0;dy=p3-p2;ddx=z1-z0;ddy=z3-z2
    if c[47,0]>2.5:
        bad=np.maximum(abs(ddx),abs(ddy))>np.maximum(.04,z*.025)
        for ax,coord,derivative,gradient,bound in ((0,xx,ddx,dx,w),(1,yy,ddy,dy,h)):
            sign=1-2*(coord&1);other=coord-sign
            ids=np.flatnonzero(bad&(other>=0)&(other<bound))
            if not len(ids):continue
            y2=yy[ids] if ax==0 else other[ids];x2=other[ids] if ax==0 else xx[ids]
            pp,zz,_=reconstruct(y2,x2);alt=(z[ids]-zz)*sign[ids]
            keep=(d[y2,x2]<1)&(abs(alt)<abs(derivative[ids]))
            ix=ids[keep];derivative[ix]=alt[keep];gradient[ix]=(pos[ix]-pp[keep])*sign[ix,None]
    gn=np.cross(dx,dy);dz=np.maximum(abs(ddx),abs(ddy));length=np.sum(gn*gn,axis=1)
    limit=np.maximum(.04,z*.025)
    ambiguous=(abs(dz-limit)<1e-5)|(abs(length-1e-14)<1e-15)
    gn=unit(gn);gn[(dz>limit)|(length<1e-14)]=0
    if c[47,0]==5:
        u=np.fromfile(Path(capture)/"shadow_uniform.raw","<f4")
        if len(u)!=64 or u[58]!=5:raise ValueError("local metric requires compact raster plane")
        slopes=g.array("raster_plane.raw","<f2",4)[yy,xx].astype("f8")
        dd=-z[:,None]*(slopes[:,:2]/1024)/(d[yy,xx]-c[4,0])[:,None]
        rx=ray*dd[:,0,None]+2*c[4,2]*c[1,:3]*z[:,None]
        ry=ray*dd[:,1,None]+2*c[4,3]*c[2,:3]*z[:,None]
        ng=np.cross(rx,ry);valid=(slopes[:,3]>.5)&np.isfinite(ng).all(1)&(np.sum(ng*ng,axis=1)>1e-14)
        gn[valid]=unit(ng[valid])
    a=g.array("plane0.raw","u1",4)[yy,xx].astype("f8")/255
    n0=g.array("plane1.raw","<f2",4)[yy,xx].astype("f8");n=unit(n0[:,:3]);v=unit(-ray)
    base,metal,rough=a[:,:3],a[:,3],n0[:,3]
    sun=g.array("visibility.raw","u1",4)[yy,xx,0].astype("f8")/255
    expected=brdf(base,metal,n,rough,v,np.broadcast_to(c[5,:3],n.shape),c[6,:3]*c[6,3])*sun[:,None]
    atlas=g.array("point_depth.raw","<f4",1,3120,2080,packed=True)[:,:,0]
    records=np.fromfile(Path(capture)/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    if not 1<=len(records)<=16 or not np.isfinite(records).all():raise ValueError("point records invalid")
    for i,(pr,ci) in enumerate(records):
        delta=pr[:3]-pos;d2=np.sum(delta*delta,axis=1)
        if c[47,0]>.5:
            center=(d2<pr[3]**2)&(d2>=1e-8)&(ci[3]>0)
            for k in range(4):
                offset=np.array([(1 if k&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if k&2 else -1)*c[47,2]/np.sqrt(3)])
                sd=pr[:3]+offset-pos;sd2=np.sum(sd*sd,axis=1)
                idx=np.flatnonzero(center&(sd2>=1e-8)&(sd[:,1]>0)&(np.sum(n*sd,axis=1)>0))
                if not len(idx):continue
                q=d2[idx]/pr[3]**2;fall=np.maximum(1-q*q,0)
                angular=sd[idx,1]/np.sqrt(sd2[idx])
                incoming=ci[:3]*(.25*ci[3]*fall**2*angular/np.maximum(sd2[idx],.01))[:,None]
                visibility,amb=point_visibility(-sd[idx],pr[3]+.65,gn[idx],atlas,i,k,metric_bias=1.5<c[47,0]<3.5 or c[47,0]==5)
                expected[idx]+=brdf(base[idx],metal[idx],n[idx],rough[idx],v[idx],unit(sd[idx]),incoming)*visibility[:,None]
                ambiguous[idx]|=amb
            continue
        active=(d2<pr[3]**2)&(d2>=1e-8)&(np.sum(n*delta,axis=1)>0)&(ci[3]>0)
        idx=np.flatnonzero(active)
        if not len(idx):continue
        q=d2[idx]/pr[3]**2;fall=np.maximum(1-q*q,0)
        extent=c[46,2]
        angular=np.maximum(delta[idx,1]/np.sqrt(d2[idx]),0) if extent>0 else 1
        incoming=ci[:3]*(ci[3]*fall**2*angular/np.maximum(d2[idx]+extent**2,.01))[:,None]
        visibility,amb=point_visibility(-delta[idx],pr[3],gn[idx],atlas,i)
        expected[idx]+=brdf(base[idx],metal[idx],n[idx],rough[idx],v[idx],unit(delta[idx]),incoming)*visibility[:,None]
        ambiguous[idx]|=amb
    expected+=g.array("emission.raw","<f2",4)[yy,xx,:3].astype("f8")
    actual=hdr[yy,xx,:3].astype("f8")
    error=np.max(abs(actual-expected)/np.maximum(.1,np.maximum(actual,expected)),axis=1)
    good=~ambiguous
    if not good.any():raise ValueError("no unambiguous oracle samples")
    bad=good&(error>.003)
    return {"scope":"native GI-zero FP64 brute force BRDF, existing shadow maps, quad derivatives","samples":len(xx),
            "unambiguous":int(good.sum()),"excluded":int(ambiguous.sum()),"bad_pixels":int(bad.sum()),
            "max_scaled_error":float(error[good].max()),"p999_scaled_error":float(np.percentile(error[good],99.9)),
            "worst":[{"x":int(xx[i]),"y":int(yy[i]),"error":float(error[i]),"expected":expected[i].tolist(),"actual":actual[i].tolist()} for i in np.argsort(error*good)[-5:][::-1]],
            "passed":bool(good.mean()>.5 and not bad.any())}
