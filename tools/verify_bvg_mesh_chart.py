"""Independent world-space chart lookup and native indirect-light comparison.

Uses captured depth, normal, material, and matched GI-zero radiance. CPU
linear scan of validated chart records (shader uses a binary search).
Preview mode substitutes only newly charted pixels in an archived capture;
it is an explicitly non-native estimate, not a quality certificate.
"""
import argparse,json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_lighting import analyze,components,POLICY
from visual_guardian_report import digest

def chart_lookup(field,pos,normal):
    f=np.fromfile(field,"<u4")
    if len(f)<64 or f[0]!=0x42534733 or f[1]!=len(f) or not 6<=f[2]<=192:raise ValueError("chart ABI")
    head=4+10*int(f[2]);meta=head+4*int(f[3])
    if meta+141!=len(f):raise ValueError("chart payload")
    axis=np.argmax(abs(normal),axis=-1);v=np.take_along_axis(normal,axis[...,None],-1)[...,0]
    face=axis*2+(v<0);shape=axis.shape
    matched=np.full(shape,-1,np.int16);energy=np.zeros((*shape,3),np.float64)
    cursor=head
    for i in range(int(f[2])):
        q=4+10*i;fc,w,h,offset=map(int,f[q:q+4]);ax=fc//2;uv=[j for j in range(3) if j!=ax]
        if fc>5 or min(w,h)<2 or max(w,h)>512 or offset!=cursor or offset+4*w*h>meta:raise ValueError("chart extent")
        cursor+=4*w*h
        plane,*bounds=f[q+4:q+9].view("<f4")
        lo,hi=np.array(bounds[:2]),np.array(bounds[2:])
        if not np.isfinite([plane,*bounds]).all() or (hi<=lo).any():raise ValueError("chart bounds")
        z=pos[...,uv]
        mask=(matched<0)&(face==fc)&(abs(v)>=.98)&(abs(pos[...,ax]-plane)<=(.004 if i<6 else .0015))&(z>=lo-.001).all(-1)&(z<=hi+.001).all(-1)
        if not mask.any():continue
        xy=np.clip((z[mask]-lo)/(hi-lo),0,1)*[w-1,h-1]
        a=np.floor(xy).astype(int);b=np.minimum(a+1,[w-1,h-1]);t=xy-a
        e=f[offset:offset+4*w*h].view("<f4").reshape(h,w,4)[...,:3]
        if not np.isfinite(e).all() or (e<0).any():raise ValueError("chart energy")
        blend=lambda p,q,t:p*(1-t[:,None])+q*t[:,None]
        energy[mask]=blend(blend(e[a[:,1],a[:,0]],e[a[:,1],b[:,0]],t[:,0]),blend(e[b[:,1],a[:,0]],e[b[:,1],b[:,0]],t[:,0]),t[:,1])
        matched[mask]=i
    if cursor!=meta:raise ValueError("chart payload length")
    return matched,energy

def run(field,capture,control,res,output,preview):
    w,h=(1280,720) if res=="720p" else (1920,1080)
    capture=Path(capture);control=Path(control);output=Path(output)
    def read(p,f,dt,ch):return np.fromfile(p/f,dt).reshape(h,w,ch)
    c=np.fromfile(capture/"camera.raw","<f4").reshape(48,4)
    cc=np.fromfile(control/"camera.raw","<f4").reshape(48,4)
    temp=c.copy();temp[46,0]=0
    if not np.array_equal(temp,cc):raise ValueError("camera/policy mismatch")
    for f,dt,ch in (("plane0.raw","u1",4),("plane1.raw","<f2",4),("plane2.raw","<f4",1),("visibility.raw","u1",4),("emission.raw","<f2",4)):
        if not np.array_equal(read(capture,f,dt,ch),read(control,f,dt,ch)):raise ValueError("geometry/control mismatch: "+f)
    for file in ("light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw"):
        if digest(capture/file)!=digest(control/file):raise ValueError("control evidence mismatch: "+file)
    hdr=read(capture,"plane3.raw","<f4",4);direct=read(control,"plane3.raw","<f4",4)
    if not np.array_equal(hdr[...,3],direct[...,3]):raise ValueError("depth mismatch")
    base=read(capture,"plane0.raw","u1",4).astype("f4")/255
    n0=read(capture,"plane1.raw","<f2",4).astype("f4")
    n=n0[...,:3]/np.maximum(np.linalg.norm(n0[...,:3],axis=-1,keepdims=True),1e-8)
    d=read(capture,"plane2.raw","<f4",1)[...,0]
    sun=read(capture,"visibility.raw","u1",4)[...,0].astype("f4")/255
    em=read(capture,"emission.raw","<f2",4).astype("f4")
    y,x=np.mgrid[:h,:w]
    pos=c[0,:3]+hdr[...,3,None]*(c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3])
    match,energy=chart_lookup(field,pos,n)
    # Leaf BSDF changes in GI-zero and is not a valid subtraction control.
    select=(match>=6)&(d<1)&(em[...,3]<=1)&(base[...,3]<.999)&((base[...,:3]**2).sum(-1)>3e-12)
    expected=energy*base[...,:3]*(1-base[...,3,None])/np.pi
    # All selected chart bounds are inside the room; outdoorSky must be zero.
    if np.any(pos[...,0][select]>c[46,1]):raise ValueError("unexpected outdoor chart")
    actual=hdr[...,:3]-direct[...,:3]
    error=np.max(abs(actual-expected)/np.maximum(.1,np.maximum(actual,expected)),axis=-1)
    output.mkdir(exist_ok=False,parents=True)
    report={"scope":"CPU archived preview, NOT a native render" if preview else "native chart interpolation against FP64 independent lookup","original_chart_pixels":int(((match>=0)&(match<6)).sum()),"new_chart_pixels":int(select.sum())}
    if not select.any():raise ValueError("no chart receivers")
    if preview:
        result=hdr[...,:3].copy();result[select]=(direct[...,:3]+expected)[select]
        for name,img in (("archived",hdr[...,:3]),("estimated",result)):
            s,_=analyze(img,base,n0,d,sun,em[...,:3],direct=direct[...,:3],leaf=em[...,3]>1)
            report[name]={}
            for k,score in s.items():
                threshold=1 if k in ("BVG-LFX-007","BVG-LFX-009") else max(3,round(POLICY["min_component_pixels_720p"]*(h/720)**2))
                m,_,_=components(score,threshold)
                report[name][k]=int(m.sum())
        Image.fromarray(np.uint8(np.clip((result/(1+result))**(1/2.2)*255,0,255))).save(output/"estimated.png")
    else:
        report.update(p99_error=float(np.percentile(error[select],99)),max_error=float(error[select].max()),over_003=int((error[select]>.003).sum()))
    Image.fromarray(np.uint8(select)*255).save(output/"new_chart_coverage.png")
    (output/"report.json").write_text(json.dumps(report,indent=2))
    print(json.dumps(report),flush=True)
    return 0 if preview or report["over_003"]==0 else 1
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("field",type=Path);p.add_argument("capture",type=Path);p.add_argument("control",type=Path);p.add_argument("output",type=Path);p.add_argument("--resolution",choices=("720p","1080p"),default="1080p");p.add_argument("--preview",action="store_true");a=p.parse_args()
    raise SystemExit(run(a.field,a.capture,a.control,a.resolution,a.output,a.preview))
