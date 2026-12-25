"""Source-derived rectangular bevel patches with six directional GI lobes.

Only paired, indexed, coplanar rectangular faces are accepted; no screen
coordinates or receiver brightness drive patch geometry. Experimental bounded
appendix to BSG3, preserving existing chart and fallback paths.
"""
import argparse,json,math
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from bvg_xray import mesh,instances
from bvg_gi_contact_chart_audit import field_inputs,fnv
from visual_guardian_report import digest

MAGIC=0x424F4731
HEADER=16
RECORD=16
STRIDE=18
MAX_PATCHES=64
MAX_TEXELS=32768
PLANE_TOL=.00015
UV_TOL=.0001

def rectangles(vertices,indices):
    t=vertices[indices]
    cross=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])
    area=np.linalg.norm(cross,axis=1)*.5
    gn=cross/np.maximum(2*area[:,None],1e-30)
    # Near-horizontal sloping surfaces, excluding already axis-aligned charts.
    candidates=np.flatnonzero((gn[:,1]>.9)&(gn[:,1]<.99999)&(area>.0001))
    edges={}
    for i in candidates:
        for j in range(3):
            key=tuple(sorted((int(indices[i,j]),int(indices[i,(j+1)%3]))))
            edges.setdefault(key,[]).append(int(i))
    used=set();out=[]
    for edge,ids in sorted(edges.items()):
        if len(ids)!=2 or any(i in used for i in ids):continue
        i,j=ids
        if gn[i]@gn[j]<.999999:continue
        unique=sorted(set(map(int,indices[i]))|set(map(int,indices[j])))
        if len(unique)!=4:continue
        # Shared edge must be the rectangle diagonal, not an outer edge.
        others=[k for k in unique if k not in edge]
        o=vertices[others[0]];u=vertices[edge[0]]-o;v=vertices[edge[1]]-o
        lu,lv=np.linalg.norm(u),np.linalg.norm(v)
        if min(lu,lv)<.0005 or abs(u@v)>1e-5*lu*lv:continue
        if np.linalg.norm(o+u+v-vertices[others[1]])>1e-5:continue
        if lu<lv:u,v=v,u;lu,lv=lv,lu
        if lv>.05 or lu<.05:continue
        w,h=max(2,math.ceil(lu/.01)+1),max(2,math.ceil(lv/.001)+1)
        if max(w,h)>256:continue
        out.append((o,u,v,gn[i],w,h,[i,j]));used.update(ids)
    return out

def pack(field,charts,root,manifest,asset,output,samples=256):
    if samples not in (64,128,256):raise ValueError("invalid samples")
    f,params=field_inputs(field);chart=np.fromfile(charts,"<u4")
    if len(chart)<64 or chart[0]!=0x42534733 or chart[1]!=len(chart) or list(chart[-141:-139])!=fnv(f) or list(chart[-139:-137])!=fnv(Path(manifest).read_bytes()):raise ValueError("field/chart/manifest mismatch")
    rows=[];sources=[]
    for i,name,path,off,scale in instances(root,manifest):
        if name!=asset:continue
        v,idx,_,mat=mesh(path)
        if mat.get("alphaMode","OPAQUE")!="OPAQUE" or scale<=0:raise ValueError("unsupported mesh")
        for r in rectangles(v*scale+off,idx):
            rows.append(r);sources.append({"instance":i,"asset":name,"asset_sha256":digest(path),"triangles":r[-1]})
    total=sum(r[4]*r[5] for r in rows)
    if not 1<=len(rows)<=MAX_PATCHES or not 1<=total<=MAX_TEXELS:raise ValueError("patch budget exceeded or no rectangles")
    head=HEADER+RECORD*len(rows);header=np.zeros(head,"<u4")
    header[:8]=[MAGIC,head+STRIDE*total,len(rows),total,*fnv(f),*fnv(chart)]
    corners=np.array([p for o,u,v,*_ in rows for p in (o,o+u,o+v,o+u+v)])
    header[8:14]=np.concatenate((corners.min(0),corners.max(0))).astype("<f4").view("<u4")
    points=[];normals=[];cursor=head
    for i,(o,u,v,n,w,h,ids) in enumerate(rows):
        q=HEADER+i*RECORD
        header[q:q+12]=np.concatenate((o,u,v,n)).astype("<f4").view("<u4")
        header[q+12:q+15]=[w,h,cursor];cursor+=STRIDE*w*h
        # Use precisely the encoded basis as runtime does.
        o,u,v,n=header[q:q+12].view("<f4").astype("f8").reshape(4,3)
        yy,xx=np.mgrid[:h,:w]
        p=o+xx.ravel()[:,None]/(w-1)*u+yy.ravel()[:,None]/(h-1)*v
        points.append(p);normals.append(np.broadcast_to(n,p.shape).copy())
        sources[i].update(width=w,height=h,normal=n.tolist(),origin=o.tolist(),u=u.tolist(),v=v.tolist())
    from bvg_oriented_gi import integrate_lobes
    e=integrate_lobes(np.concatenate(points),np.concatenate(normals),samples,.35,*params)
    if e.shape!=(total,6,3) or not np.isfinite(e).all() or np.any(e<0):raise ValueError("invalid energy")
    result=np.concatenate((header,e.astype("<f4").view("<u4").ravel()))
    with Path(output).open("xb") as file:result.tofile(file)
    report={"scope":__doc__.strip(),"patches":len(rows),"texels":total,"samples":samples,"bytes":result.nbytes,"field_sha256":digest(field),"chart_sha256":digest(charts),"manifest_sha256":digest(manifest),"output_sha256":digest(output),"sources":sources}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print({k:v for k,v in report.items() if k!="sources"},flush=True)

if __name__=="__main__":
    with cli_failures("bvg_pack_oriented_charts"):
        p=argparse.ArgumentParser(description=__doc__)
        for k in ("field","charts","root","manifest","asset","output"):p.add_argument(k)
        p.add_argument("--samples",type=int,default=256);a=parse_cli(p,"bvg_pack_oriented_charts")
        pack(a.field,a.charts,a.root,a.manifest,a.asset,a.output,a.samples)
