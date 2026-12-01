from pathlib import Path
import numpy as np,json
from PIL import Image,ImageDraw
p=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis/v86_gi_room"
charts=json.loads((p/"charts.json").read_text())
def bits(x):return np.float32(x).view(np.uint32)
def compact(raw):
    v=raw.view("<f4");valid=v[:,7]>0
    e=np.where(valid[:,None],v[:,:3]+v[:,4:7],0.).astype("<f4")
    assert np.isfinite(e).all() and (e>=0).all() and (raw[:,3]==0).all() and (raw[:,11]<=8).all()
    r=np.zeros((len(raw),4),dtype="<u4");r[:,:3]=e.view("<u4");r[:,3]=np.where(valid,raw[:,11]|256,0)
    return r
caches={}
for api in ("vulkan","d3d12"):
    raw=np.fromfile(p/(api+".bin"),dtype="<u4").reshape(-1,24);assert len(raw)==65536
    cache=compact(raw);caches[api]=cache
    header=[len(charts)];off=0
    sheet=Image.new("RGB",(768,560),(24,29,36));draw=ImageDraw.Draw(sheet)
    for i,c in enumerate(charts):
        w,h=c["width"],c["height"];size=w*h
        # Bounds extend to verified physical room edges, with sample centres
        # originally inset 2cm. Shader clamps the inset at edges.
        header.extend([c["group"],c["face"],w,h,bits(c["plane"]),bits(c["lo"][0]),bits(c["lo"][1]),bits(c["hi"][0]),bits(c["hi"][1]),bits(.045),1+12*len(charts)+4*off,0])
        e=cache[off:off+size,:3].view("<f4")/np.pi
        rgb=np.floor(255*np.power(e/(1+e),1/2.2)+.5).astype(np.uint8).reshape(h,w,3)
        x,y=i%3*256,i//3*280;sheet.paste(Image.fromarray(rgb).resize((256,256)),(x,y));draw.text((x+5,y+260),c["name"],fill="white")
        print(api,c["name"],"coverage",int(np.count_nonzero(cache[off:off+size,3])),"/",size)
        off+=size
    assert off==len(cache)
    table=np.concatenate((np.array(header,dtype="<u4"),cache.ravel()));table.tofile(p/(api+".charts"));sheet.save(p/(api+"_charts.png"))
    print(api,"chart bytes",table.nbytes)
a,b=caches.values();print("flags exact",np.array_equal(a[:,3],b[:,3]),"max RGB",np.abs(a[:,:3].view("<f4")-b[:,:3].view("<f4")).max())
