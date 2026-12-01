"""Create six axis-aligned chart queries from verified east-room mesh planes."""
from pathlib import Path
import numpy as np,json
root=Path(__file__).resolve().parents[1]/"artifacts/project-horizon/analysis"
folder=root/"v86_gi_room";folder.mkdir(exist_ok=False)
src=np.fromfile(root/"v80_gi_scene/scene.gip",dtype="<u4")
magic,n,p,q=map(int,src[:4]);assert magic==0x47495331 and q==16+4096*12
params=src[4+n:4+n+p];query=src[4+n+p:]
lo=np.array([1.56,32.76,-5.42]);hi=np.array([9.41,36.62,5.38])
dims=(5,3,7);origin=(lo+.01).astype(np.float32);spacing=((hi-lo-.02)/(np.array(dims)-1)).astype(np.float32)
axes=np.array([[1,0,0],[-1,0,0],[0,1,0],[0,-1,0],[0,0,1],[0,0,-1]],dtype=np.float32)
qb=int(params[7]);tpl=params[qb:qb+12]
lobes=np.repeat(tpl[None,:],np.prod(dims)*6,axis=0);l=lobes.view("<f4")
i=0
for z in range(dims[2]):
    for y in range(dims[1]):
        for x in range(dims[0]):
            for normal in axes:
                l[i,:3]=origin+spacing*np.array([x,y,z],dtype=np.float32)
                l[i,4:7]=normal;i+=1
prefix=params[:qb].copy();prefix[0]=len(lobes)
params=np.concatenate((prefix,lobes.ravel()))
charts=[];records=[]
# group: floor=1, liner=2, shell=3. Face order +X,-X,+Y,-Y,+Z,-Z.
for name,group,face,w,h in [("floor",1,2,128,128),("ceiling",2,3,128,128),("partition_x",2,0,128,64),("partition_z",2,4,128,64),("shell_x",3,1,128,64),("shell_z",3,5,128,64)]:
    ax=face//2;sign=1 if face%2==0 else -1;uv=[a for a in range(3) if a!=ax];plane=lo[ax] if sign==1 else hi[ax]
    rec=np.repeat(query[16:28][None,:],w*h,axis=0);f=rec.view("<f4")
    yy,xx=np.indices((h,w))
    f[:,ax]=plane+sign*.03
    f[:,uv[0]]=lo[uv[0]]+.02+(hi[uv[0]]-lo[uv[0]]-.04)*(xx.ravel()+.5)/w
    f[:,uv[1]]=lo[uv[1]]+.02+(hi[uv[1]]-lo[uv[1]]-.04)*(yy.ravel()+.5)/h
    f[:,4:7]=axes[face];records.append(rec)
    charts.append(dict(name=name,group=group,face=face,width=w,height=h,plane=float(plane),lo=[float(lo[a]+.02) for a in uv],hi=[float(hi[a]-.02) for a in uv]))
rec=np.concatenate(records);header=query[:16].copy();header[0]=len(rec);header[3]=np.prod(dims);header[12:15]=dims
hf=header.view("<f4");hf[4:7]=origin;hf[8:11]=spacing
data=np.concatenate((np.array([magic,n,len(params),16+len(rec)*12],dtype="<u4"),src[4:4+n],params,header,rec.ravel()))
data.tofile(folder/"room.gip");(folder/"charts.json").write_text(json.dumps(charts,indent=2))
print("charts",len(charts),"probes",np.prod(dims),"lobes",len(lobes),"receivers",len(rec),"bytes",data.nbytes)
