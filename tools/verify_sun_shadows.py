import math
import os
import struct
from pathlib import Path
import subprocess
import tempfile
import sys
def curvature_oracle():
    """Exact piecewise-planar receiver model, independent of GPU rasterization.
    Investigates tangent extrapolation across facets, not an engine pass.
    """
    a,b=.98/math.hypot(.98,.2),.2/math.hypot(.98,.2)
    span=4*a+.165*b+.002
    def piece(p,lo,k,n):
        i=max(0,min(n-1,math.floor((p-lo)*8)))
        x=lo+i/8
        slope=k*(2*x+1/8)
        return k*x*x+(p-x)*slope,slope
    def depth_at(q,y):
        if not -1.5<=y<=1.5:return None
        zy,_=piece(y,-1.5,.02,24)
        def project(x):return b*x-a*(.03*x*x+zy)
        if not project(-2)<=q<=project(2):return None
        lo,hi=0,32
        while hi-lo>1:
            mid=(lo+hi)//2
            if project(-2+mid/8)<q:lo=mid
            else:hi=mid
        x=-2+lo/8
        slope=.03*(2*x+.125)
        xx=x+(q-project(x))/(b-a*slope)
        return (-a*xx-b*(.03*x*x+(xx-x)*slope+zy))/span
    for texel in (.001,.015625,.03125):
        for radius in (0,1):
            count=bad=candidate_bad=0
            rejected_taps=adaptive_bad=0
            safe_interior=[0]*3
            safe_interior_missed=[0]*3
            worst=candidate_worst=0.
            heights=(.045,.008,.002)
            blocked=[0]*len(heights)
            lost=[0]*len(heights)
            baseline_lost=[0]*len(heights)
            for j in range(90):
                for i in range(120):
                    x=-2+4*(i+.433)/120
                    y=-1.5+3*(j+.317)/90
                    zx,sx=piece(x,-2,.03,32)
                    zy,sy=piece(y,-1.5,.02,24)
                    z=zx+zy
                    q=b*x-a*z
                    d=(-a*x-b*z)/span
                    gx=(-a-b*sx)/(span*(b-a*sx))
                    gy=sy*(a*gx-b/span)
                    # Ideal analytic Hessian: optimistic model of the shader's
                    # finite differences of authored normal slopes.
                    nx,ny=.06*x,.04*y
                    qn=b-a*nx
                    ngx=(-a-b*nx)/(span*qn)
                    ngy=ny*(a*ngx-b/span)
                    hxx=-.06/(span*qn**3)
                    hxy=hxx*a*ny
                    hyy=hxx*(a*ny)**2+(a*ngx-b/span)*.04
                    for oy in range(-radius,radius+1):
                        for ox in range(-radius,radius+1):
                            qtap=(math.floor(q/texel)+ox+.5)*texel
                            ytap=(math.floor(y/texel)+oy+.5)*texel
                            actual=depth_at(qtap,ytap)
                            if actual is None:continue
                            X,Y=qtap-q,ytap-y
                            linear=gx*X+gy*Y
                            smooth=ngx*X+ngy*Y
                            second=.75*(hxx*X*X+2*hxy*X*Y+hyy*Y*Y)
                            disagreement=abs((gx-ngx)*X)+abs((gy-ngy)*Y)
                            requested=min(0.,smooth+second-disagreement-linear)
                            correction=max(-texel/span,requested)
                            predicted=d+linear
                            adjusted=predicted+correction
                            error=predicted-actual
                            candidate_error=adjusted-actual
                            count+=1
                            bad+=error>.0001
                            candidate_bad+=candidate_error>.0001
                            # Candidate adaptive footprint: retain the nearest
                            # tap but omit neighbours requiring over one texel
                            # of depth correction. Not yet a renderer feature.
                            reject=(ox!=0 or oy!=0) and requested<-texel/span
                            rejected_taps+=reject
                            adaptive_bad+=not reject and candidate_error>.0001
                            worst=max(worst,error)
                            candidate_worst=max(candidate_worst,candidate_error)
                            # True blocker depth at the tap, not a radiance heuristic.
                            for k,height in enumerate(heights):
                                bx=(qtap+a*height)/b
                                caster_depth=(-a*bx-b*height)/span
                                if abs(bx)<.336 and abs(ytap)<.336 and actual-caster_depth>.0001:
                                    blocked[k]+=1
                                    baseline_lost[k]+=predicted-caster_depth<=.0001
                                    lost[k]+=adjusted-caster_depth<=.0001
                                if radius==0:
                                    center_bx=(q+a*height)/b
                                    center_depth=(-a*center_bx-b*height)/span
                                    if (abs(center_bx)<.336-texel/b and abs(y)<.336-texel
                                            and d-center_depth>.001):
                                        safe_interior[k]+=1
                                        stored=min(actual,caster_depth) if abs(bx)<.336 and abs(ytap)<.336 else actual
                                        safe_interior_missed[k]+=adjusted-stored<=.0001
            print("CURVATURE_ORACLE",texel,2*radius+1,"taps",count,
                  "false shadow taps",bad,"maximum normalized error",worst,
                  "candidate false taps",candidate_bad,"candidate max error",candidate_worst,
                  "blocker heights",heights,"true blocked",blocked,
                  "baseline missed",baseline_lost,"candidate missed",lost,
                  "adaptive rejected",rejected_taps,"adaptive false taps",adaptive_bad,
                  "hard interior",safe_interior,"hard interior missed",safe_interior_missed)
    print("DIAGNOSTIC ONLY: first-order tangent is not exact across facets")

def curved_blocker_interior(width,height):
    """Front-camera rays into exact benchmark mesh and the raised blocker.
    Yield centre-ray shadow pixels far enough from filter and view boundaries.
    """
    tangent=math.tan(.78/2)
    def piece(p,lo,k,n):
        i=max(0,min(n-1,math.floor((p-lo)*8)))
        x=lo+i/8
        m=k*(2*x+1/8)
        return k*x*x+(p-x)*m,m
    for row in range(height):
        ry=(1-2*(row+.5)/height)*tangent
        if abs(ry)>.10:continue
        for col in range(width):
            rx=(2*(col+.5)/width-1)*tangent*width/height
            if abs(rx)>.18:continue
            t=4.
            for _ in range(5):
                x,y=rx*t,ry*t
                zx,_=piece(x,-2,.03,32)
                zy,_=piece(y,-1.5,.02,24)
                t=4-zx-zy
            x,y=rx*t,ry*t
            zx,sx=piece(x,-2,.03,32)
            zy,sy=piece(y,-1.5,.02,24)
            intercept=zx+zy-sx*x-sy*y
            t=(4-intercept)/(1+sx*rx+sy*ry)
            x,y,z=rx*t,ry*t,4-t
            # Tile lies exactly in z=.045. Ignore its camera-visible top.
            vx,vy=rx*(4-.045),ry*(4-.045)
            if abs(vx)<=.336+.005 and abs(vy)<=.336+.005:continue
            if z>=.045:continue
            bx=x+(.045-z)*.98/.2
            # Erode the light-space footprint by the finest PCF radius.
            # The x margin covers 1.5*0.015625 m projected onto the tile.
            if abs(bx)<.336-.12 and abs(y)<.336-.024:
                yield row*width+col

def screen_curvature_oracle():
    """Independent finite-quad CPU model of the four benchmark cameras.
    It excludes incomplete silhouette quads and ignores raster precision.
    These results predict, but never qualify, a GPU shader candidate.
    """
    w,h=641,361
    a,b=.98/math.hypot(.98,.2),.2/math.hypot(.98,.2)
    span=4*a+.165*b+.002
    tangent=math.tan(.78/2)
    def unit(v):
        length=math.hypot(*v)
        return tuple(x/length for x in v)
    def cross(u,v):
        return (u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
    def piece(p,lo,k,n):
        i=max(0,min(n-1,math.floor((p-lo)*8)))
        x=lo+i/8
        slope=k*(2*x+.125)
        return k*x*x+(p-x)*slope,slope,i
    def sample(q,y):
        q=-q
        if not -1.5<=y<=1.5:return None
        zy,_,_=piece(y,-1.5,.02,24)
        def project(x):return b*x-a*(.03*x*x+zy)
        if not project(-2)<=q<=project(2):return None
        lo,hi=0,32
        while hi-lo>1:
            mid=(lo+hi)//2
            if project(-2+mid/8)<q:lo=mid
            else:hi=mid
        x=-2+lo/8
        slope=.03*(2*x+.125)
        xx=x+(q-project(x))/(b-a*slope)
        return (-a*xx-b*(.03*x*x+(xx-x)*slope+zy))/span
    normals=[[unit((-.06*(-2+i/8),-.04*(-1.5+j/8),1.))
              for i in range(33)] for j in range(25)]
    for eye in ((0,0,4),(.6,.2,4),(2.5,.2,2),(-.55,-.2,4)):
        f=unit(tuple(-v for v in eye))
        right=unit(cross(f,(0,1,0)))
        up=cross(right,f)
        def pixel(c,r):
            rx=(2*(c+.5)/w-1)*tangent*w/h
            ry=(1-2*(r+.5)/h)*tangent
            ray=tuple(f[i]+right[i]*rx+up[i]*ry for i in range(3))
            t=-eye[2]/ray[2]
            for _ in range(8):
                zx,_,_=piece(eye[0]+ray[0]*t,-2,.03,32)
                zy,_,_=piece(eye[1]+ray[1]*t,-1.5,.02,24)
                t=(zx+zy-eye[2])/ray[2]
            x,y,z=(eye[i]+ray[i]*t for i in range(3))
            if not (-2<x<2 and -1.5<y<1.5):return None
            _,_,ix=piece(x,-2,.03,32)
            _,_,iy=piece(y,-1.5,.02,24)
            fx=(x+2-ix/8)*8
            fy=(y+1.5-iy/8)*8
            na,nd=normals[iy][ix],normals[iy+1][ix+1]
            nb=normals[iy][ix+1] if fx>=fy else normals[iy+1][ix]
            weights=(1-max(fx,fy),abs(fx-fy),min(fx,fy))
            nx,ny,nz=(na[i]*weights[0]+nb[i]*weights[1]+nd[i]*weights[2] for i in range(3))
            nl=-a*nx-b*nz
            numerator=(b*nx-a*nz,-ny)
            denominator=nl*span
            return (-b*x+a*z,y,(-a*x-b*z)/span,
                    numerator[0]/denominator,numerator[1]/denominator,
                    numerator[0],numerator[1],denominator)
        pixels=[pixel(c,r) for r in range(h) for c in range(w)]
        valid=0
        counts=[[0,0] for _ in range(5)]
        # baseline, first bounded curvature, adaptive footprint,
        # adaptive with half-quad uncertainty, quotient derivative adaptive
        for r in range(h-1):
            for c in range(w-1):
                p0=pixels[r*w+c]
                xl,xr=pixels[r*w+(c&~1)],pixels[r*w+(c&~1)+1]
                yt,yb=pixels[(r&~1)*w+c],pixels[((r&~1)+1)*w+c]
                if any(v is None for v in (p0,xl,xr,yt,yb)):continue
                q,y,d,ngx,ngy,_,_,denominator=p0
                sx=(xr[0]-xl[0],xr[1]-xl[1])
                sy=(yb[0]-yt[0],yb[1]-yt[1])
                det=sx[0]*sy[1]-sx[1]*sy[0]
                if abs(det)<=1.e-8:continue
                dx,dy=xr[2]-xl[2],yb[2]-yt[2]
                gx=(dx*sy[1]-dy*sx[1])/det
                gy=(dy*sx[0]-dx*sy[0])/det
                nsx=(xr[3]-xl[3],xr[4]-xl[4])
                nsy=(yb[3]-yt[3],yb[4]-yt[4])
                hx=tuple((nsx[i]*sy[1]-nsy[i]*sx[1])/det for i in range(2))
                hy=tuple((nsy[i]*sx[0]-nsx[i]*sy[0])/det for i in range(2))
                denDx=xr[7]-xl[7]
                denDy=yb[7]-yt[7]
                qnsx=((xr[5]-xl[5]-ngx*denDx)/denominator,
                      (xr[6]-xl[6]-ngy*denDx)/denominator)
                qnsy=((yb[5]-yt[5]-ngx*denDy)/denominator,
                      (yb[6]-yt[6]-ngy*denDy)/denominator)
                qhx=tuple((qnsx[i]*sy[1]-qnsy[i]*sx[1])/det for i in range(2))
                qhy=tuple((qnsy[i]*sx[0]-qnsx[i]*sy[0])/det for i in range(2))
                texel=.015625
                for l in range(4):
                    page=texel*128
                    cx=math.floor((-b*eye[0]+a*eye[2])/page)-1
                    cy=math.floor(eye[1]/page)-1
                    if cx<=math.floor(q/page)<cx+3 and cy<=math.floor(y/page)<cy+3:break
                    texel*=2
                valid+=1
                bad=[False]*5
                for oy in range(-1,2):
                    for ox in range(-1,2):
                        px=(math.floor(q/texel)+ox+.5)*texel
                        py=(math.floor(y/texel)+oy+.5)*texel
                        actual=sample(px,py)
                        if actual is None:continue
                        X,Y=px-q,py-y
                        lin=gx*X+gy*Y
                        smooth=ngx*X+ngy*Y
                        second=.75*(X*(hx[0]*X+hy[0]*Y)+Y*(hx[1]*X+hy[1]*Y))
                        disagreement=abs((gx-ngx)*X)+abs((gy-ngy)*Y)
                        quad=.5*(abs(nsx[0]*X+nsx[1]*Y)+abs(nsy[0]*X+nsy[1]*Y))
                        raw=min(0.,smooth+second-disagreement-lin)
                        expanded=min(0.,raw-quad)
                        qsecond=.75*(X*(qhx[0]*X+qhy[0]*Y)+Y*(qhx[1]*X+qhy[1]*Y))
                        qraw=min(0.,smooth+qsecond-disagreement-linear)
                        limit=texel/span
                        base=d+lin-actual
                        hard=(ox==0 and oy==0)
                        e=base+max(-limit,raw)
                        e2=base+max(-limit,expanded)
                        e3=base+max(-limit,qraw)
                        tests=(base>.0001,e>.0001,
                               e>.0001 and (hard or raw>=-limit),
                               e2>.0001 and (hard or expanded>=-limit),
                               e3>.0001 and (hard or qraw>=-limit))
                        for k,failed in enumerate(tests):
                            if hard:counts[k][0]+=failed
                            bad[k]|=failed
                for k,failed in enumerate(bad):counts[k][1]+=failed
        print("SCREEN_CURVATURE_ORACLE",eye,"complete quads",valid,
              "baseline, bounded, adaptive, half-quad uncertainty, quotient adaptive",counts,flush=True)
    print("DIAGNOSTIC ONLY: no GPU qualification")

if len(sys.argv)==2 and sys.argv[1]=="--screen-curvature-oracle":
    screen_curvature_oracle()
    sys.exit(0)

if len(sys.argv)==2 and sys.argv[1]=="--curvature-oracle":
    curvature_oracle()
    sys.exit(0)

def locate_hard_residual(reference,shadowed,width,height,track):
    """Diagnose actual hard-shadow failures against analytic receiver geometry.
    This does not substitute for the strict HDR qualification.
    """
    from collections import Counter
    eye=((0,0,4),(.6,.2,4),(2.5,.2,2),(-.55,-.2,4))[track]
    a,b=.98/math.hypot(.98,.2),.2/math.hypot(.98,.2)
    span=4*a+.165*b+.002
    def unit(v):
        length=math.hypot(*v)
        return tuple(x/length for x in v)
    def cross(u,v):return (u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
    def piece(x,lo,k,n):
        i=max(0,min(n-1,math.floor((x-lo)*8)))
        start=lo+i/8
        m=k*(2*start+.125)
        return k*start*start+(x-start)*m,m
    f=unit(tuple(-v for v in eye))
    right=unit(cross(f,(0,1,0)))
    up=cross(right,f)
    tangent=math.tan(.78/2)
    def ray(c,r):
        xx=(2*(c+.5)/width-1)*tangent*width/height
        yy=(1-2*(r+.5)/height)*tangent
        return tuple(f[i]+right[i]*xx+up[i]*yy for i in range(3))
    def point(c,r):
        direction=ray(c,r)
        t=-eye[2]/direction[2]
        for _ in range(8):
            zx,_=piece(eye[0]+direction[0]*t,-2,.03,32)
            zy,_=piece(eye[1]+direction[1]*t,-1.5,.02,24)
            t=(zx+zy-eye[2])/direction[2]
        x,y,z=(eye[i]+direction[i]*t for i in range(3))
        return x,y,z
    def exact_depth(q,y):
        q=-q
        if not -1.5<=y<=1.5:return None
        zy,_=piece(y,-1.5,.02,24)
        def proj(x):return b*x-a*(.03*x*x+zy)
        if not proj(-2)<=q<=proj(2):return None
        lo,hi=0,32
        while hi-lo>1:
            mid=(lo+hi)//2
            if proj(-2+mid/8)<q:lo=mid
            else:hi=mid
        x=-2+lo/8
        m=.03*(2*x+.125)
        xx=x+(q-proj(x))/(b-a*m)
        return (-a*xx-b*(.03*x*x+(xx-x)*m+zy))/span
    xy_screen=[];levels=Counter();classes=Counter();examples=[]
    cells=Counter();worst=0.
    for i,(ref,pixel) in enumerate(zip(struct.iter_unpack("<eeee",reference),struct.iter_unpack("<eeee",shadowed))):
        if not any(ref[k]-pixel[k]>.005 for k in range(3)):continue
        row,col=divmod(i,width)
        xy_screen.append((col,row))
        x,y,z=point(col,row)
        if abs(x)>2.00001 or abs(y)>1.50001:
            classes["outside_analytic_mesh"]+=1
            continue
        edge=min(2-abs(x),1.5-abs(y))
        if edge<.02:classes["world_silhouette_2cm"]+=1
        if min(col,row,width-1-col,height-1-row)<2:classes["viewport_edge_2px"]+=1
        q=-b*x+a*z;d=(-a*x-b*z)/span
        texel=.015625
        for level in range(4):
            page=texel*128
            cx=math.floor((-b*eye[0]+a*eye[2])/page)-1
            cy=math.floor(eye[1]/page)-1
            if cx<=math.floor(q/page)<cx+3 and cy<=math.floor(y/page)<cy+3:break
            texel*=2
        levels[level]+=1
        if min(q%page,page-q%page,y%page,page-y%page)<2*texel:classes["page_edge_2texels"]+=1
        cells[(math.floor((x+2)*8),math.floor((y+1.5)*8))]+=1
        px=(math.floor(q/texel)+.5)*texel
        py=(math.floor(y/texel)+.5)*texel
        actual=exact_depth(px,py)
        if actual is None:
            classes["clear_exact_tap"]+=1
            continue
        X,Y=px-q,py-y
        _,sx=piece(x,-2,.03,32)
        _,sy=piece(y,-1.5,.02,24)
        # Exact facet plane and ideal smooth Hessian in signed light coordinates.
        gx=(a+b*sx)/(span*(b-a*sx))
        gy=sy*(-a*gx-b/span)
        nx,ny=.06*x,.04*y
        qn=b-a*nx
        ngx=(a+b*nx)/(span*qn)
        ngy=ny*(-a*ngx-b/span)
        hxx=-.06/(span*qn**3)
        hxy=-hxx*a*ny
        hyy=hxx*(a*ny)**2+(-a*ngx-b/span)*.04
        linear=gx*X+gy*Y
        smooth=ngx*X+ngy*Y
        second=.75*(hxx*X*X+2*hxy*X*Y+hyy*Y*Y)
        disagreement=abs((gx-ngx)*X)+abs((gy-ngy)*Y)
        requested=min(0.,smooth+second-disagreement-linear)
        correction=max(-texel/span,requested)
        predicted=d+linear+correction-actual
        worst=max(worst,predicted)
        if predicted>.0001:classes["ideal_model_also_dark"]+=1
        else:classes["ideal_model_lit_gpu_dark"]+=1
        if requested<-texel/span:classes["ideal_model_cap_limited"]+=1
        if len(examples)<8:examples.append((col,row,round(x,4),round(y,4),level,round(predicted,8)))
    bbox=(min(x for x,y in xy_screen),min(y for x,y in xy_screen),
          max(x for x,y in xy_screen),max(y for x,y in xy_screen)) if xy_screen else None
    print("HARD_RESIDUAL_LOCATION",track,"pixels",len(xy_screen),"bbox",bbox,
          "levels",dict(levels),"classes",dict(classes),"most_common_cells",cells.most_common(5),
          "ideal_max_error",worst,"samples",examples,flush=True)

exe=Path(sys.argv[1]).resolve()
api=sys.argv[2]
preset=sys.argv[3] if len(sys.argv)>3 else "smoke"
w,h=(641,361) if preset=="smoke" else (1920,1080)
clipmap="clipmap" in sys.argv[4:]
curved="curved" in sys.argv[4:]
family_args=[a[7:] for a in sys.argv[4:] if a.startswith("family=")]
if len(family_args)>1 or (family_args and (not curved or family_args[0] not in ("0","1","2","3"))):
    raise RuntimeError("Invalid curved material family")
family=family_args[0] if family_args else "0"
locate="locate-hard" in sys.argv[4:]
if locate and not curved:raise RuntimeError("locate-hard requires curved fixture")
env=dict(os.environ,BLACK_ENGINE_SUN_SHADOW_CLIPMAP="1" if clipmap else "0",BLACK_ENGINE_CURVED_MATERIAL_FAMILY=family)
with tempfile.TemporaryDirectory(prefix="black-sun-shadows-") as tmp:
    dirs=[]
    for mode in ((0,1) if locate else (0,1,2)):
        cwd=Path(tmp)/str(mode);cwd.mkdir()
        subprocess.run([str(exe),api,preset,str(mode)]+(["curved"] if curved else []),cwd=cwd,check=True,timeout=180,env=env)
        dirs.append(cwd/("Testing/CurvedSunShadows" if curved else "Testing/LiveSunShadows"))
    if locate:
        for track in range(4):
            ref,shadowed=[(d/f"{track}.rgba16f").read_bytes() for d in dirs]
            if any(len(v)!=w*h*8 for v in (ref,shadowed)):raise RuntimeError("Bad diagnostic HDR size")
            locate_hard_residual(ref,shadowed,w,h,track)
        print("DIAGNOSTIC ONLY: hard-shadow location, not full qualification",flush=True)
        sys.exit(0)
    if curved:
        import hashlib
        failures=0
        for track in range(8):
            a,b,c=[(d/f"{track}.rgba16f").read_bytes() for d in dirs]
            if any(len(v)!=w*h*8 for v in (a,b,c)):raise RuntimeError("Bad curved HDR size")
            changed=[0,0];increased=[0,0];maxdiff=[0.,0.];dark=[0,0];partial=0
            for x,y,z in zip(struct.iter_unpack("<eeee",a),struct.iter_unpack("<eeee",b),struct.iter_unpack("<eeee",c)):
                if not all(math.isfinite(v) for pixel in (x,y,z) for v in pixel):raise RuntimeError("Nonfinite curved HDR")
                for i,pixel in enumerate((y,z)):
                    changed[i]+=pixel!=x
                    increased[i]+=any(pixel[k]>x[k]+.001 for k in range(3))
                    dark[i]+=any(x[k]-pixel[k]>.005 for k in range(3))
                    maxdiff[i]=max(maxdiff[i],max(abs(pixel[k]-x[k]) for k in range(3)))
                partial+=y!=z
            print("CURVED_HDR",api,"clipmap",clipmap,"track",track,"changed",changed,"dark",dark,
                  "increased",increased,"hard/filter different",partial,"max",maxdiff,
                  "sha",hashlib.sha256(a).hexdigest()[:16],flush=True)
            if track<4:
                # The slope bound proves no physical self occlusion.
                failures+=int(a!=b or a!=c)
            else:
                failures+=int(any(increased) or not all(dark) or not partial)
                if track==4:
                    interior=list(curved_blocker_interior(w,h))
                    misses=[0,0]
                    for i in interior:
                        ref=struct.unpack_from("<eeee",a,i*8)
                        for j,buf in enumerate((b,c)):
                            pix=struct.unpack_from("<eeee",buf,i*8)
                            misses[j]+=not any(ref[k]-pix[k]>.005 for k in range(3))
                    print("CURVED_BLOCKER exact-ray interior",len(interior),"missed",misses,flush=True)
                    failures+=int(not interior or any(misses))
        if failures:raise RuntimeError(f"Curved receiver qualification failed on {failures} tracks")
        print("CURVED_RECEIVER PASS analytic unoccluded curved surface and near-contact shadows",flush=True)
        sys.exit(0)
    sunoff=(dirs[0]/"5.rgba16f").read_bytes()
    tan=math.tan(.78/2)
    for track in range(6):
        a,b,c=[(d/f"{track}.rgba16f").read_bytes() for d in dirs]
        if any(len(v)!=w*h*8 for v in (a,b,c)):raise RuntimeError("Bad HDR size")
        if track>=3:
            if a!=b or a!=c:
                for mode,buf in enumerate((b,c),1):
                    bad=[(i//8,struct.unpack_from("<eeee",a,i),struct.unpack_from("<eeee",buf,i)) for i in range(0,len(a),8) if a[i:i+8]!=buf[i:i+8]]
                    print("BEP025 mismatch",track,mode,len(bad),bad[:8],flush=True)
                raise RuntimeError(f"Unshadowed parity failed track={track}")
            print("BEP025 exact unshadowed HDR",track,flush=True)
            continue
        dark=0;partial=0;unchanged=0;quad=[0]*4
        for i,(x,y,z) in enumerate(zip(struct.iter_unpack("<eeee",a),struct.iter_unpack("<eeee",b),struct.iter_unpack("<eeee",c))):
            if not all(math.isfinite(v) for pixel in (x,y,z) for v in pixel):raise RuntimeError("Nonfinite HDR")
            if any(y[k]>x[k]+.001 or z[k]>x[k]+.001 for k in range(3)):raise RuntimeError(f"Shadow increased radiance {track} {i}")
            if any(x[k]-y[k]>.005 for k in range(3)):
                dark+=1;quad[2*(i//w>=h//2)+(i%w>=w//2)]+=1
            if y!=z:partial+=1
            if x==y==z:unchanged+=1
        if not dark or not partial or not unchanged:raise RuntimeError(f"Nontrivial shadow failed {track}")
        if track==0 and min(quad)<100:raise RuntimeError(f"Missing material shadow {quad}")
        print("BEP025 HDR track",track,"dark",dark,"PCF difference",partial,"unchanged",unchanged,"quadrants",quad,flush=True)
        if track==0:
            blocked=visible=0
            for row in range(h):
                wy=(1-2*(row+.5)/h)*4*tan
                if abs(wy)<.025 or abs(wy)> .8+1.64*.48-.025:continue
                for col in range(w):
                    wx=(2*(col+.5)/w-1)*4*tan*w/h
                    if abs(wx)<.025 or abs(wx)>1.4+2.9*.48-.025:continue
                    if abs(abs(wx)-2.4*.48)<.05 or abs(abs(wy)-2.7*.48)<.05:continue
                    i=(row*w+col)*8
                    expected=sunoff[i:i+8] if abs(wx)<2.4*.48 and abs(wy)<2.7*.48 else a[i:i+8]
                    if b[i:i+8]!=expected or c[i:i+8]!=expected:
                        raise RuntimeError(f"Analytic shadow footprint mismatch {row},{col} world {wx},{wy}")
                    if expected==sunoff[i:i+8]:blocked+=1
                    else:visible+=1
            if not blocked or not visible:raise RuntimeError("Empty analytic reference")
            print("BEP025 analytic exact interior",blocked,"shadowed",visible,"lit",flush=True)
