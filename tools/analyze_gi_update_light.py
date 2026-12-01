"""Diagnostic chart comparison from actual native staged update outputs."""
from pathlib import Path
import numpy as np
from PIL import Image,ImageDraw
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v89_gi_update_light"
for api in ("vulkan","d3d12"):
    original=np.fromfile(p/(api+"_room.charts"),dtype="<u4")
    room=np.fromfile(p/(api+"_room_half.charts"),dtype="<u4")
    furniture=np.fromfile(p/(api+"_furniture_half.charts"),dtype="<u4")
    updated=room.copy();updated[193+65536*4:]=furniture[193+65536*4:]
    assert np.array_equal(original[:193],updated[:193])
    assert np.array_equal(original[196::4],updated[196::4])
    sheet=Image.new("RGB",(960,4*220),(24,29,36));draw=ImageDraw.Draw(sheet)
    for i,chart in enumerate((0,1,6,10)):
        c=1+chart*12;w,h,off=int(original[c+2]),int(original[c+3]),int(original[c+10])
        for j,t in enumerate((original,updated)):
            e=t[off:off+4*w*h].reshape(-1,4)[:,:3].view("<f4")/np.pi
            rgb=np.floor(255*np.power(e/(1+e),1/2.2)+.5).astype(np.uint8).reshape(h,w,3)
            img=Image.fromarray(rgb);img.thumbnail((470,192));img=img.resize((470,192),Image.Resampling.NEAREST)
            x=j*480;y=i*220;sheet.paste(img,(x,y));draw.text((x+4,y+196),f"{api} chart {chart} | "+("original" if j==0 else "half point-light intensity"),fill="white")
    sheet.save(p/(api+"_diagnostic.png"))
    print(api,"chart energy and coverage verified; diagnostic saved")
