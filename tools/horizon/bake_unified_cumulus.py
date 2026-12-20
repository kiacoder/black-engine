"""Offline volumetric cumulus bake for the Stayborough sky atlas.

Each cloud uses the same density, erosion and lighting model. Layout and
lobe dimensions determine shape. The game retains its low-cost atlas path.
"""
import argparse
from pathlib import Path
import numpy as np
from scipy.ndimage import map_coordinates
from PIL import Image,ImageDraw

ROOT=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--base",type=Path,default=ROOT/"assets/horizon/stayborough-cumulus-v17.png",
                    help="approved two-layer atlas; only its clear sky is reused")
parser.add_argument("--output",type=Path,required=True,help="new RGBA PNG; original asset is not replaced implicitly")
args=parser.parse_args()
OUT=args.output.parent
N=640
# Yaw, distance, base altitude, then individually authored local lobes
# (lateral center, height above base, depth center, three radii), in meters.
BODIES=(
 ("broad billowing bank",.42,2420,580,[
   (-600,167,-65,340,170,245),(-333,223,45,370,230,310),
   (-65,286,80,360,315,375),(133,399,59,268,385,272),
   (377,233,-40,335,230,286),(620,165,11,245,166,200),
   (-160,126,-172,640,145,215),(242,192,-165,300,175,270)]),
 ("small detached cumulus",-0.30,3580,750,[
   (-231,128,0,205,130,180),(-65,162,-10,250,176,195),
   (115,258,10,212,267,208),(294,109,5,170,115,153)]),
 ("low broken bank",1.58,4200,760,[
   (-570,110,60,370,125,240),(-240,145,12,363,146,265),
   (106,214,-36,360,229,264),(464,141,16,330,145,241),
   (665,90,25,165,92,170)]),
 ("tall cauliflower",-1.92,2780,640,[
   (-320,126,11,242,142,252),(-81,235,20,288,245,241),
   (75,370,-15,258,386,278),(135,540,-38,177,177,174),
   (289,192,42,242,202,215),(410,114,4,162,112,151)]),
 ("distant scalloped bank",2.75,5250,940,[
   (-625,130,6,355,140,258),(-322,190,10,285,204,238),
   (0,234,44,327,246,280),(353,172,3,300,180,254),(668,123,-26,247,133,217)]),
 ("compact tapered puff",-2.96,3650,780,[
   (-266,149,5,245,161,190),(-70,260,32,260,277,242),
   (152,255,-4,210,239,210),(344,112,2,169,121,160)]),
)
def smooth(lo,hi,x):
    t=np.clip((x-lo)/(hi-lo),0.,1.)
    return t*t*(3.-2.*t)

def rotate(x,y,z,c,s):
    return x*c-z*s,y,x*s+z*c

def prepare(lobes,yaw,dist,base,index):
    L=np.asarray(lobes,dtype=np.float32)
    lo=(L[:,:3]-L[:,3:]).min(axis=0)-105
    hi=(L[:,:3]+L[:,3:]).max(axis=0)+105
    # Fixed world-sized detail matters more than just sharpening a silhouette.
    dims=np.ceil((hi-lo)/13.).astype(int)+1
    step=(hi-lo)/(dims-1)
    X,Y,Z=np.ogrid[:dims[0],:dims[1],:dims[2]]
    xx,yy,zz=[lo[i]+q.astype(np.float32)*step[i] for i,q in enumerate([X,Y,Z])]
    shape=np.full(tuple(dims),-2000.,dtype=np.float32)
    for x,y,z,rx,ry,rz in L:
        rr=np.sqrt(((xx-x)/rx)**2+((yy-y)/ry)**2+((zz-z)/rz)**2)
        d=(1.-rr)*np.minimum(np.minimum(rx,ry),rz)
        blend=np.maximum(40.-np.abs(shape-d),0.)
        shape=np.maximum(shape,d)+blend*blend/160.
    coords=np.broadcast_arrays(xx,yy,zz)
    rng=np.random.default_rng(430+index)
    noise=np.zeros_like(shape)
    for scale,strength in ((124.,54.),(62.,34.),(29.,16.),(15.,7.)):
        nd=np.ceil((hi-lo)/scale).astype(int)+4
        field=rng.uniform(-1.,1.,size=nd).astype(np.float32)
        grid=np.asarray([(q-lo[i])/scale+1. for i,q in enumerate(coords)],dtype=np.float32)
        noise+=strength*map_coordinates(field,grid,order=1,mode='nearest',prefilter=False)
    # Shared condensation base, soft dissipation, sculpted edges.
    density=(.0062*smooth(-9.,85.,shape+noise)*smooth(-20.,74.,yy)*
             np.clip(.82+noise*.003,.63,1.05)).astype(np.float32)
    c=np.float32(np.cos(yaw));s=np.float32(np.sin(yaw))
    lx,ly,lz=rotate(.2687,.621,.7361,c,s)
    integral=np.zeros_like(density)
    weights=(34.,46.,58.,75.,92.,120.,160.,190.)
    z0=np.asarray(np.broadcast_arrays(X,Y,Z),dtype=np.float32)
    at=0.
    for delta in weights:
        offset=np.array([lx,ly,lz],dtype=np.float32)*(at+delta*.5)/step
        integral+=delta*map_coordinates(density,z0+offset[:,None,None,None],order=1,mode='constant',cval=0,prefilter=False)
        at+=delta
    light=np.exp(-integral*.84).astype(np.float32)
    return (lo,hi,(1./step).astype(np.float32),density,light,c,s,dist,base)

q=(np.arange(N,dtype=np.float32)+.5)/(.5*N)-1.
u,v=np.meshgrid(q,q)
one=np.ones_like(u)
rays=((one,-v,u),(-one,-v,-u),(-u,one,v),(-u,-one,-v),(-u,-v,one),(u,-v,-one))
with Image.open(args.base) as im:
    assert im.size==(3072,4096)
    atlas=np.array(im.convert("RGBA"))

source=atlas.copy()
cache=[prepare(lobes,yaw,dist,base,i) for i,(_,yaw,dist,base,lobes) in enumerate(BODIES)]
clip_counts=0
for f,(x,y,z) in enumerate(rays):
    norm=np.sqrt(x*x+y*y+z*z)
    x,y,z=x/norm,y/norm,z/norm
    yy,xx=f//3*1024,f%3*1024
    orig=atlas[yy:yy+1024,xx:xx+1024,:3].copy()
    base=np.array(Image.fromarray(orig).resize((N,N),Image.Resampling.BILINEAR),dtype=np.float32)/255
    col=base.copy()
    # Far-to-near. Distinct clouds are authored in separate sectors.
    for lo,hi,inv,density,light,c,s,dist,alt in sorted(cache,key=lambda a:-a[-2]):
        u0,u1,u2=rotate(x,y,z,c,s)
        org=np.array([0.,-alt,-dist],dtype=np.float32)
        safe=lambda t:np.where(np.abs(t)>1.e-7,t,np.copysign(1.e-7,t))
        inv_ray=np.array([1/safe(u0),1/safe(u1),1/safe(u2)],dtype=np.float32)
        t0=(lo-org)[:,None,None]*inv_ray
        t1=(hi-org)[:,None,None]*inv_ray
        enter=np.maximum(np.minimum(t0,t1).max(axis=0),0)
        leave=np.maximum(t0,t1).min(axis=0)
        hit=(leave>enter)
        count=np.count_nonzero(hit)
        if not count:continue
        dr=np.array([u0[hit],u1[hit],u2[hit]])
        start=enter[hit]; inc=(leave[hit]-start)/48
        carry=np.ones(count,dtype=np.float32)
        c0=np.zeros((count,3),dtype=np.float32)
        H=np.array([.640,.678,.724],dtype=np.float32)
        S=np.array([.330,.289,.234],dtype=np.float32)
        for k in range(48):
            t=start+(k+.5)*inc
            point=org[:,None]+dr*t
            grid=(point-lo[:,None])*inv[:,None]
            rho=map_coordinates(density,grid,order=1,mode='constant',cval=0.,prefilter=False)
            lit=map_coordinates(light,grid,order=1,mode='constant',cval=0.,prefilter=False)
            weight=-np.expm1(-inc*rho)*carry
            direct=np.power(lit,.65)
            shade=H+direct[:,None]*S
            fade=np.clip((t-1500.)/20000,0,.26)
            shade=shade*(1-fade[:,None])+base[hit]*fade[:,None]
            c0+=weight[:,None]*shade
            carry-=weight
        col[hit]=c0+col[hit]*carry[:,None]
    pix=np.clip(np.rint((col-base)*255),-128,127).astype(np.int16)
    clip_counts+=int(np.count_nonzero((pix==127)|(pix==-128)))
    enc=Image.fromarray((pix+128).astype(np.uint8)).resize((1024,1024),Image.Resampling.BILINEAR)
    atlas[2048+yy:3072+yy,xx:xx+1024,:3]=np.asarray(enc)
    print(f"face {f}: {np.count_nonzero(np.any(pix!=0,axis=2))} cloud pixels",flush=True)
assert np.array_equal(atlas[:2048],source[:2048]),'clear sky unexpectedly modified'
Image.fromarray(atlas).save(args.output,compress_level=8)
contact=Image.new('RGB',(1260,420),(16,24,32));d=ImageDraw.Draw(contact)
for row,version in enumerate((source,atlas)):
    d.text((8,row*210+7),('Old: smooth puffs','New: one cumulus family, varied shapes')[row],fill='white')
    for col,f in enumerate((4,0,5,1,2,3)):
        y,x=f//3*1024,f%3*1024
        sky=version[y:y+1024,x:x+1024,:3].astype(np.int16)
        cloud=version[2048+y:3072+y,x:x+1024,:3].astype(np.int16)-128
        img=Image.fromarray(np.clip(sky+cloud,0,255).astype(np.uint8))
        contact.paste(img.resize((210,185)),(col*210,row*210+23))
contact.save(OUT/'Bake-Comparison.jpg',quality=95)
print('Saturated signed RGB values:',clip_counts)
