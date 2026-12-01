"""Baked surface charts for verified desk/seat planes in east room.
Only selected authored planes receive this experimental GI; not a general unwrap.
"""
from pathlib import Path
import numpy as np,json
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
p=root/"v87_gi_furniture";p.mkdir(exist_ok=False)
src=np.fromfile(root/"v86_gi_room/room.gip",dtype="<u4")
magic,n,k,q=map(int,src[:4]);assert magic==0x47495331
query=src[4+n+k:];assert query[3]==105
# name,material group,face,plane,u0,v0,u1,v1,width,height
spec=[
("desk_single_top",4,2,33.56,2.93,-3.87,5.07,-2.93,64,32),
("desk_single_bottom",4,3,33.48,2.93,-3.87,5.07,-2.93,64,32),
("desk_row_top",4,2,33.615,4.159375,-4.010625,8.840625,4.210625,96,128),
("desk_row_bottom",4,3,33.54,4.159375,-4.010625,8.840625,4.210625,96,128),
("seat_top",5,2,33.27,4.9575,-4.7875,8.0425,3.0875,64,96),
("seat_bottom",5,3,33.17,4.9575,-4.7875,8.0425,3.0875,64,96),
("back_single_front",5,5,-4.83,7.5575,33.2825,8.0425,33.7875,32,32),
("back_single_rear",5,4,-4.73,7.5575,33.2825,8.0425,33.7875,32,32),
("back_row_front",5,5,2.57,4.9575,33.2825,8.0425,33.7875,64,32),
("back_row_rear",5,4,2.67,4.9575,33.2825,8.0425,33.7875,64,32)]
axes=np.array([[1,0,0],[-1,0,0],[0,1,0],[0,-1,0],[0,0,1],[0,0,-1]],dtype=np.float32)
charts=[];records=[]
for name,group,face,plane,u0,v0,u1,v1,w,h in spec:
    ax=face//2;uv=[i for i in range(3) if i!=ax]
    rec=np.repeat(query[16:28][None,:],w*h,axis=0);f=rec.view("<f4")
    yy,xx=np.indices((h,w));f[:,ax]=plane+axes[face,ax]*.012
    f[:,uv[0]]=u0+(u1-u0)*(xx.ravel()+.5)/w;f[:,uv[1]]=v0+(v1-v0)*(yy.ravel()+.5)/h
    f[:,4:7]=axes[face];records.append(rec)
    charts.append(dict(name=name,group=group,face=face,width=w,height=h,plane=plane,lo=[u0,v0],hi=[u1,v1],thickness=.013))
rec=np.concatenate(records);assert len(rec)<=65536
header=query[:16].copy();header[0]=len(rec)
data=np.concatenate((np.array([magic,n,k,16+len(rec)*12],dtype="<u4"),src[4:4+n+k],header,rec.ravel()))
data.tofile(p/"furniture.gip");(p/"charts.json").write_text(json.dumps(charts,indent=2))
print("furniture charts",len(charts),"queries",len(rec),"bytes",data.nbytes)
