"""BVG lighting forensics: deterministic, localized, geometry-conditioned review gates.

A suspicious edge is NOT proof of a shadow leak. Material/geometry and sun
visibility controls reduce false positives; area-light and GI attribution
requires independent geometry/transport evidence. No automatic baseline acceptance.
"""
from pathlib import Path
import numpy as np

LUMA=np.array([.2126,.7152,.0722],np.float32)
POLICY={"contrast_ratio":1.40,"ridge_ratio":1.25,"chroma_log_delta":.28,
        "normal_dot":.965,"albedo_delta":.11,"roughness_delta":.08,
        "metal_delta":.05,"inverse_depth_residual":.0015,
        "sun_delta":.035,"min_component_pixels_720p":6}
NAMES={
 "BVG-LFX-001":"bright ridge / wedge / leak candidate",
 "BVG-LFX-002":"dark ridge / occlusion stripe candidate",
 "BVG-LFX-003":"unexplained sharp lighting boundary",
 "BVG-LFX-004":"localized chromatic lighting discontinuity",
 "BVG-LFX-005":"alternating illumination / acne candidate",
 "BVG-LFX-006":"bright contact inversion candidate",
 "BVG-LFX-007":"isolated lighting spike / pinhole",
 "BVG-LFX-008":"high-contrast underlit patch",
 "BVG-LFX-009":"GI negative contribution outside tolerance",
 "BVG-LFX-010":"GI-only localized discontinuity candidate",
 "BVG-LFX-011":"direct-only localized discontinuity candidate",
}

def analyze(hdr,base,normal,depth,sun,emission,*,direct=None,leaf=None):
    """Inputs linear RGB and unit normals, perspective depth or inverse distance.
    Depth must be affine on a projected planar surface (native D32 qualifies).
    All output masks have native resolution; no ROI or screenshot dependency.
    """
    hdr=np.asarray(hdr,dtype="f4");base=np.asarray(base,dtype="f4")
    normal=np.asarray(normal,dtype="f4");depth=np.asarray(depth,dtype="f4")
    sun=np.asarray(sun,dtype="f4");emission=np.asarray(emission,dtype="f4")
    h,w=depth.shape
    leaf=np.zeros((h,w),bool) if leaf is None else np.asarray(leaf,dtype=bool)
    if leaf.shape!=(h,w):raise ValueError('invalid leaf mask')
    if h<32 or w<32 or hdr.shape!=(h,w,3) or base.shape!=(h,w,4) or normal.shape!=(h,w,4) or sun.shape!=(h,w) or emission.shape!=(h,w,3):
        raise ValueError("lighting forensics input shape")
    if any(not np.isfinite(a).all() for a in (hdr,base,normal,depth,sun,emission)) or np.any(hdr<0) or np.any(emission<0) or np.any((depth<0)|(depth>1)):
        raise ValueError("invalid lighting forensics buffers")
    # Demodulated luminance is a diagnostic proxy, not physical irradiance.
    # Exclude dark, metallic, glossy and self-emissive materials.
    alb=base[:,:,:3]@LUMA
    valid=(depth<1)&~leaf&(alb>.035)&(base[:,:,3]<.25)&(normal[:,:,3]>.3)&(emission.max(2)<1e-5)
    valid&=abs(np.linalg.norm(normal[:,:,:3],axis=2)-1)<.01
    lum=np.maximum(hdr@LUMA,0)
    proxy=lum/np.maximum(alb,.035)
    log=np.log(np.maximum(proxy,.002))
    chroma=np.log(np.maximum(hdr,.0005)/np.maximum(base[:,:,:3],.035))
    chroma-=chroma.mean(2,keepdims=True)
    scores={k:np.zeros((h,w),np.float32) for k in list(NAMES)[:8]}
    if direct is not None:
        direct=np.asarray(direct,dtype="f4")
        if direct.shape!=hdr.shape or not np.isfinite(direct).all() or np.any(direct<0):raise ValueError("invalid direct control")
        negative=np.max((direct-hdr)/np.maximum(.1,np.maximum(hdr,direct)),axis=2)
        scores["BVG-LFX-009"]=np.where((depth<1)&~leaf&(negative>1e-5),negative,0)
        gi=np.maximum(hdr-direct,0)@LUMA/np.maximum(alb,.035)
        dl=direct@LUMA/np.maximum(alb,.035)
        glog=np.log(np.maximum(gi,.002));dlog=np.log(np.maximum(dl,.002))
        scores["BVG-LFX-010"]=np.zeros((h,w),np.float32)
        scores["BVG-LFX-011"]=np.zeros((h,w),np.float32)
    coverage=np.zeros((h,w),bool)
    # Symmetric pairs along four orientations and four spatial scales.
    scales=sorted({max(1,round(v*h/720)) for v in (1,3,7,15)})
    def compatible(a,b):
        return (valid[a]&valid[b]&
                (np.sum(normal[a][...,:3]*normal[b][...,:3],axis=2)>POLICY["normal_dot"])&
                (abs(normal[a][...,3]-normal[b][...,3])<POLICY["roughness_delta"])&
                (abs(base[a][...,3]-base[b][...,3])<POLICY["metal_delta"])&
                (np.max(abs(base[a][...,:3]-base[b][...,:3]),axis=2)<POLICY["albedo_delta"]))
    def put(k,region,score,condition):
        np.maximum(scores[k][region],np.where(condition,score,0),out=scores[k][region])
    for s in scales:
        for dy,dx in ((0,s),(s,0),(s,s),(s,-s)):
            margin_y=abs(dy);margin_x=abs(dx)
            def sl(y,x):
                return np.s_[margin_y+y:h-margin_y+y,margin_x+x:w-margin_x+x]
            c=sl(0,0);a=sl(-dy,-dx);b=sl(dy,dx)
            same=compatible(c,a)&compatible(c,b)
            # Projective depth must agree with a single planar receiver.
            zc,za,zb=depth[c],depth[a],depth[b]
            same&=(abs(2*zc-za-zb)<POLICY["inverse_depth_residual"]*np.maximum(.002,1-zc))
            # Exclude clear sun transitions, but not local light/GI changes.
            stableSun=(np.maximum(abs(sun[c]-sun[a]),abs(sun[c]-sun[b]))<POLICY["sun_delta"])
            eligible=same&stableSun
            coverage[c]|=eligible
            la,lc,lb=log[a],log[c],log[b]
            bright=np.minimum(lc-la,lc-lb);dark=np.minimum(la-lc,lb-lc)
            # Require appreciable absolute contrast as well as a ratio.
            brightAbs=proxy[c]-np.maximum(proxy[a],proxy[b])
            darkAbs=np.minimum(proxy[a],proxy[b])-proxy[c]
            put("BVG-LFX-001",c,bright,eligible&(bright>np.log(POLICY["ridge_ratio"]))&(brightAbs>.018))
            put("BVG-LFX-002",c,dark,eligible&(dark>np.log(POLICY["ridge_ratio"]))&(darkAbs>.018))
            # One side follows the center; other changes abruptly. A legitimate
            # local-light shadow may satisfy this, so this is a review gate.
            edge=np.maximum(abs(lc-la),abs(lc-lb))
            flat=np.minimum(abs(lc-la),abs(lc-lb))
            edgeMask=eligible&(edge>np.log(POLICY["contrast_ratio"]))&(flat<.07)&(abs(proxy[a]-proxy[b])>.025)
            if s<=max(1,round(3*h/720)):
                put("BVG-LFX-003",c,edge,edgeMask)
                ca=np.max(abs(chroma[c]-chroma[a]),2);cb=np.max(abs(chroma[c]-chroma[b]),2)
                color=np.maximum(ca,cb)
                neutral=(base[c][...,:3].min(2)>.07)&(lum[c]>.008)&(lum[a]>.008)&(lum[b]>.008)
                put("BVG-LFX-004",c,color,eligible&neutral&(np.minimum(ca,cb)<.08)&(color>POLICY["chroma_log_delta"]))
            if s==scales[0]:
                put("BVG-LFX-007",c,np.maximum(bright,dark),eligible&(np.maximum(bright,dark)>np.log(2.5))&(np.maximum(brightAbs,darkAbs)>.04))
            if s>=max(2,round(7*h/720)):
                put("BVG-LFX-008",c,dark,eligible&(proxy[c]<.04)&(np.minimum(proxy[a],proxy[b])>.12))
            if direct is not None:
                # Evidence of which contribution contains a sharp edge; not
                # evidence that the underlying visibility is physically wrong.
                for k,v,vproxy in (("BVG-LFX-010",glog,gi),("BVG-LFX-011",dlog,dl)):
                    jump=np.maximum(abs(v[c]-v[a]),abs(v[c]-v[b]))
                    flat2=np.minimum(abs(v[c]-v[a]),abs(v[c]-v[b]))
                    absolute=np.maximum(abs(vproxy[c]-vproxy[a]),abs(vproxy[c]-vproxy[b]))
                    if s<=max(1,round(3*h/720)):
                        put(k,c,jump,eligible&(jump>np.log(1.5))&(flat2<.09)&(absolute>.02))
            # Brightening immediately beside a closer, geometrically distinct
            # surface on an upward-facing receiver, with matching outward floor.
            if s==max(1,round(3*h/720)):
                for near,far in ((a,b),(b,a)):
                    close=(depth[near]<depth[c]-.0008)&(~compatible(c,near))
                    ratio=log[c]-log[far]
                    put("BVG-LFX-006",c,ratio,compatible(c,far)&close&(normal[c][...,1]>.8)&(abs(sun[c]-sun[far])<.035)&(ratio>np.log(1.18))&(proxy[c]-proxy[far]>.02))
    # Alternating signed curvature over adjacent same-surface samples.
    for axis in (0,1):
        c=np.s_[2:-2,2:-2]
        def shifted(k):return np.s_[2+k:h-2+k,2:w-2] if axis==0 else np.s_[2:h-2,2+k:w-2+k]
        a,b,d,e=[shifted(k) for k in (-2,-1,1,2)]
        seq=[log[a],log[b],log[c],log[d],log[e]]
        dif=[seq[i+1]-seq[i] for i in range(4)]
        periodic=(dif[0]*dif[1]<0)&(dif[1]*dif[2]<0)&(dif[2]*dif[3]<0)
        strength=np.minimum.reduce([abs(x) for x in dif])
        ok=coverage[c]
        for q in (a,b,d,e):ok=ok&compatible(c,q)&(abs(sun[c]-sun[q])<.035)
        put("BVG-LFX-005",c,strength,ok&periodic&(strength>.10))
    return scores,{"eligible_pixels":int(valid.sum()),"tested_pixels":int(coverage.sum()),"resolution":[w,h],"scales_px":scales}

def label_regions(active):
    """Cross dilation + 8-connected run-length union-find, NumPy only."""
    active=np.asarray(active,dtype=bool)
    dilated=active.copy()
    dilated[1:]|=active[:-1];dilated[:-1]|=active[1:]
    dilated[:,1:]|=active[:,:-1];dilated[:,:-1]|=active[:,1:]
    h,w=active.shape
    parent=[];runs=[];previous=[]
    def find(i):
        while parent[i]!=i:
            parent[i]=parent[parent[i]];i=parent[i]
        return i
    def union(a,b):
        a,b=find(a),find(b)
        if a!=b:parent[max(a,b)]=min(a,b)
    for y,row in enumerate(dilated):
        edges=np.flatnonzero(np.diff(np.r_[False,row,False]))
        current=[];j=0
        for start,end in edges.reshape(-1,2):
            start,end=int(start),int(end)
            i=len(parent);parent.append(i)
            current.append((start,end,i));runs.append((y,start,end,i))
            while j<len(previous) and previous[j][1]<start:j+=1
            k=j
            while k<len(previous) and previous[k][0]<=end:
                union(i,previous[k][2]);k+=1
        previous=current
    roots={};labels=np.zeros(active.shape,np.int32)
    for y,start,end,i in runs:
        r=find(i)
        if r not in roots:roots[r]=len(roots)+1
        labels[y,start:end]=roots[r]
    return labels,len(roots)


def components(score,min_pixels):
    """Group neighboring candidates, preserving actual flagged pixels."""
    active=score>0
    labels,n=label_regions(active)
    yy,xx=np.nonzero(active);ids=labels[yy,xx]
    counts=np.bincount(ids,minlength=n+1);counts[0]=0
    keep=np.flatnonzero(counts>=min_pixels);keep=keep[keep!=0]
    accepted=active&np.isin(labels,keep)
    x0=np.full(n+1,score.shape[1],np.int32);y0=np.full(n+1,score.shape[0],np.int32)
    x1=np.zeros(n+1,np.int32);y1=x1.copy();peaks=np.zeros(n+1,np.float32)
    np.minimum.at(x0,ids,xx);np.minimum.at(y0,ids,yy)
    np.maximum.at(x1,ids,xx+1);np.maximum.at(y1,ids,yy+1)
    np.maximum.at(peaks,ids,score[yy,xx])
    ranked=sorted(keep,key=lambda i:(-counts[i],-peaks[i],i))
    rows=[{"pixels":int(counts[i]),"bbox_xyxy":[int(x0[i]),int(y0[i]),int(x1[i]),int(y1[i])],
           "peak_score":float(peaks[i])} for i in ranked[:16]]
    return accepted,rows,len(keep)


def lighting_group(g,control=None):
    from PIL import Image
    hdr=g.array("plane3.raw","<f4",4)
    base=g.array("plane0.raw","u1",4).astype("f4")/255
    n=g.array("plane1.raw","<f2",4).astype("f4")
    depth=g.array("plane2.raw","<f4",1)[:,:,0]
    sun=g.array("visibility.raw","u1",4)[:,:,0].astype("f4")/255
    material_emission=g.array("emission.raw","<f2",4).astype("f4")
    emission=material_emission[:,:,:3]
    leaf=material_emission[:,:,3]>1
    direct=None
    if control:
        ref=type(g)(control,g.p,g.w,g.h)
        c=g.camera().copy();r=ref.camera()
        if c[46,0]<=0 or r[46,0]!=0:raise ValueError("lighting control requires GI-on and GI-zero captures")
        c[46,0]=0
        if not np.array_equal(c,r):raise ValueError("lighting control camera/policy mismatch")
        for file,dt,ch in (("plane0.raw","u1",4),("plane1.raw","<f2",4),("plane2.raw","<f4",1),("visibility.raw","u1",4),("emission.raw","<f2",4)):
            if not np.array_equal(g.array(file,dt,ch),ref.array(file,dt,ch)):raise ValueError("lighting control mismatch: "+file)
        for file in ("light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw"):
            from visual_guardian_report import digest
            if digest(g.root/file)!=digest(ref.root/file):raise ValueError("lighting control mismatch: "+file)
        control_hdr=ref.array("plane3.raw","<f4",4)
        if not np.array_equal(hdr[:,:,3],control_hdr[:,:,3]):raise ValueError("lighting control HDR depth mismatch")
        direct=control_hdr[:,:,:3]
    scores,coverage=analyze(hdr[:,:,:3],base,n,depth,sun,emission,direct=direct,leaf=leaf)
    g.metric("BVG-LFX-000","lighting forensic eligible coverage",coverage["tested_pixels"]/(g.w*g.h),low=.01,kind="coverage")
    coverage["excluded_leaf_pixels"]=int(leaf.sum())
    g.results[-1]["detail"]=coverage
    combined=np.zeros((g.h,g.w),bool)
    for code,score in scores.items():
        hard=code=="BVG-LFX-009"
        threshold=1 if hard or code=="BVG-LFX-007" else max(3,round(POLICY["min_component_pixels_720p"]*(g.h/720)**2))
        mask,regions,total=components(score,threshold)
        combined|=mask
        g.require(code,NAMES[code],mask,kind="invariant" if hard else "lighting_review")
        g.results[-1]["detail"]={"interpretation":"negative non-leaf GI residual exceeds matched-control tolerance (1e-5); GI-zero also changes leaf BSDF" if hard else "candidate requires physical confirmation; legitimate local shadows may trigger",
            "policy":POLICY,"minimum_component_pixels":threshold,"component_count":total,"largest_regions":regions,"coverage":coverage}
    if g.output:
        rgb=g.array("display.raw","u1",4)[:,:,:3].copy()
        rgb[combined]=(.45*rgb[combined]+.55*np.array([255,32,32])).astype("u1")
        Image.fromarray(rgb).save(g.output/"lighting-overlay.png")
    return coverage
