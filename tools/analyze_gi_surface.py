"""Compare native cached graphics against dense exact GPU receiver."""
from pathlib import Path
import json,numpy as np
from PIL import Image,ImageDraw
p=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis/v83_gi_surface"
def load(name):return np.asarray(Image.open(p/(name+".ppm")),dtype=np.int16)
rows={}
for api in ("vulkan","d3d12"):
    a=load(api);d=load(api+"_dense")
    raw=np.fromfile(p/(api+".bin"),dtype="<u4").reshape(64,64,24);v=raw.view("<f4")
    energy=v[:,:,:3]+v[:,:,4:7]
    energy=np.where(((raw[:,:,3]==0)&(v[:,:,7]>0))[:,:,None],energy,0.)
    def display(x):
        x=x/np.pi
        return np.floor(255*np.power(x/(1+x),1/2.2)+.5).astype(np.int16)
    y,x=np.indices((128,128))
    u=np.clip((x+.5)*.5-.5,0,63);w=np.clip((y+.5)*.5-.5,0,63)
    ix=u.astype(int);iy=w.astype(int);jx=np.minimum(ix+1,63);jy=np.minimum(iy+1,63)
    fx=u-ix;fy=w-iy
    nn=energy[np.where(fy<.5,iy,jy),np.where(fx<.5,ix,jx)]
    corners=[(iy,ix),(iy,jx),(jy,ix),(jy,jx)]
    counts=[raw[i,j,11] for i,j in corners]
    ok=np.logical_and.reduce([(raw[i,j,3]==0)&(v[i,j,7]>0)&(raw[i,j,11]==counts[0]) for i,j in corners])
    e=[energy[i,j] for i,j in corners]
    mix=lambda a,b,t:a*(1-t[:,:,None])+b*t[:,:,None]
    guarded=np.where(ok[:,:,None],mix(mix(e[0],e[1],fx),mix(e[2],e[3],fx),fy),nn)
    expected={"native64":display(energy),"nearest128":display(nn),"guard128":display(guarded)}
    for tag,ref in expected.items():
        result=load(api+"_"+tag);delta=np.abs(result-ref)
        assert delta.max()<=1,(api,tag,int(delta.max()))
        row=dict(oracle_max=int(delta.max()),oracle_changed=int(np.count_nonzero(np.any(delta,axis=2))))
        truth=a if tag=="native64" else d
        delta=np.abs(result-truth)
        row.update(mae=float(delta.mean()),max=int(delta.max()),changed=int(np.count_nonzero(np.any(delta,axis=2))),over2=int(np.count_nonzero(np.any(delta>2,axis=2))),dark_to_light=int(np.count_nonzero((truth.max(axis=2)==0)&(result.max(axis=2)>0))),light_to_dark=int(np.count_nonzero((truth.max(axis=2)>0)&(result.max(axis=2)==0))))
        rows[api+"_"+tag]=row
    assert not load(api+"_metal128").any()
    rows[api+"_guard128"]["bilinear_pixels"]=int(ok.sum())
for tag in ("native64","nearest128","guard128","metal128","guard1024","dense"):
    a=load("vulkan_"+tag);b=load("d3d12_"+tag);e=np.abs(a-b)
    rows["cross_"+tag]=dict(max=int(e.max()),changed=int(np.count_nonzero(np.any(e,axis=2))),mae=float(e.mean()))
print(json.dumps(rows,indent=2));(p/"metrics.json").write_text(json.dumps(rows,indent=2))
names=["vulkan_dense","vulkan_nearest128","vulkan_guard128","d3d12_dense","d3d12_nearest128","d3d12_guard128"]
sheet=Image.new("RGB",(768,560),(24,29,36));dr=ImageDraw.Draw(sheet)
for i,n in enumerate(names):
    x=i%3*256;y=i//3*280
    sheet.paste(Image.open(p/(n+".ppm")).resize((256,256),Image.Resampling.NEAREST),(x,y));dr.text((x+4,y+260),n,fill="white")
sheet.save(p/"comparison.png")
