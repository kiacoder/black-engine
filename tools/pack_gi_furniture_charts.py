"""Combine original room records with independently baked furniture charts."""
from pathlib import Path
import numpy as np,json
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v87_gi_furniture";old=root/"v86_gi_room"
charts=json.loads((p/"charts.json").read_text());assert len(charts)==10
def bits(x):return np.float32(x).view(np.uint32)
caches={}
for api in ("vulkan","d3d12"):
    raw=np.fromfile(p/(api+".bin"),dtype="<u4").reshape(-1,24);assert len(raw)==47104 and (raw[:,3]==0).all() and (raw[:,11]<=8).all()
    v=raw.view("<f4");valid=v[:,7]>0
    e=np.where(valid[:,None],v[:,:3]+v[:,4:7],0.).astype("<f4")
    assert np.isfinite(e).all() and (e>=0).all()
    cache=np.zeros((len(raw),4),dtype="<u4");cache[:,:3]=e.view("<u4");cache[:,3]=np.where(valid,256|raw[:,11],0)
    caches[api]=cache
    room=np.fromfile(old/(api+".charts"),dtype="<u4");assert room[0]==6
    records=room[1:73].copy().reshape(-1,12);records[:,10]+=120
    header=[16,*records.ravel()];off=0
    sheet=Image.new("RGB",(1024,840),(24,29,36));draw=ImageDraw.Draw(sheet)
    for i,c in enumerate(charts):
        w,h=c["width"],c["height"];size=w*h
        header.extend([c["group"],c["face"],w,h,bits(c["plane"]),bits(c["lo"][0]),bits(c["lo"][1]),bits(c["hi"][0]),bits(c["hi"][1]),bits(c["thickness"]),193+65536*4+off*4,0])
        v=cache[off:off+size,:3].view("<f4")/np.pi
        rgb=np.floor(255*np.power(v/(1+v),1/2.2)+.5).astype(np.uint8).reshape(h,w,3)
        x,y=i%4*256,i//4*280;sheet.paste(Image.fromarray(rgb).resize((256,256)),(x,y));draw.text((x+4,y+260),c["name"],fill="white")
        print(api,c["name"],int(np.count_nonzero(cache[off:off+size,3])),"/",size)
        off+=size
    assert off==len(cache) and len(header)==193
    table=np.concatenate((np.array(header,dtype="<u4"),room[73:],cache.ravel()))
    table.tofile(p/(api+".charts"));sheet.save(p/(api+"_charts.png"))
    print(api,"bytes",table.nbytes,"valid",valid.sum(),"lit",np.count_nonzero(np.any(e>0,axis=1)))
a,b=caches.values();print("flags exact",np.array_equal(a[:,3],b[:,3]),"max RGB",np.abs(a[:,:3].view("<f4")-b[:,:3].view("<f4")).max())
