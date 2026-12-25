"""Bake bounded arbitrary source triangles into a barycentric six-lobe lattice."""
import argparse,json,math
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from bvg_xray import mesh,instances
from bvg_gi_contact_chart_audit import field_inputs,fnv
from visual_guardian_report import digest
MAGIC=0x42544731
HEADER=16
RECORD=16
STRIDE=18

def lattice(n):
    if not 1<=n<=128:raise ValueError("subdivision limit")
    return np.array([(i/n,j/n) for j in range(n+1) for i in range(n+1-j)],"f8")

def basis(t):
    t=np.asarray(t,dtype="f8")
    if t.shape!=(3,3) or not np.isfinite(t).all():raise ValueError("triangle")
    # Keep winding, prefer the best-conditioned corner.
    def score(i):
        u=t[(i+1)%3]-t[i];v=t[(i+2)%3]-t[i]
        return abs(u@v)/max(np.linalg.norm(u)*np.linalg.norm(v),1e-30)
    i=min(range(3),key=score)
    o=t[i];u=t[(i+1)%3]-o;v=t[(i+2)%3]-o
    normal=np.cross(u,v);area=np.linalg.norm(normal)
    if area<1e-8 or min(np.linalg.norm(u),np.linalg.norm(v))<.0005:raise ValueError("degenerate triangle")
    return o,u,v,normal/area

def bake(field,charts,oriented,root,manifest,asset,ids,output,samples=256):
    if len(set(ids))!=len(ids) or not 1<=len(ids)<=64 or samples not in (64,128,256):raise ValueError("selection")
    f,params=field_inputs(field);chart=np.fromfile(charts,"<u4");prior=np.fromfile(oriented,"<u4")
    if list(prior[4:8])!=fnv(f)+fnv(chart) or list(chart[-139:-137])!=fnv(Path(manifest).read_bytes()):raise ValueError("provenance")
    found=[x for x in instances(root,manifest) if x[1]==asset]
    if len(found)!=1:raise ValueError("ambiguous asset")
    instance,name,path,off,scale=found[0];v,idx,_,mat=mesh(path)
    if mat.get("alphaMode","OPAQUE")!="OPAQUE" or scale<=0:raise ValueError("unsupported mesh")
    v=v*scale+off;rows=[];sources=[]
    for i in sorted(ids):
        if not 0<=i<len(idx):raise ValueError("triangle ID")
        o,u,w,n=basis(v[idx[i]])
        subdivisions=max(2,math.ceil(max(np.linalg.norm(u),np.linalg.norm(w),np.linalg.norm(u-w))/.008))
        if subdivisions>128:raise ValueError("triangle subdivision budget")
        rows.append((o,u,w,n,subdivisions));sources.append({"instance":instance,"asset":name,"asset_sha256":digest(path),"triangle":i,"subdivisions":subdivisions})
    count=sum((n+1)*(n+2)//2 for *_,n in rows)
    if count>32768:raise ValueError("texel budget")
    head=HEADER+RECORD*len(rows);header=np.zeros(head,"<u4")
    header[:8]=[MAGIC,head+STRIDE*count,len(rows),count,*fnv(prior),*fnv(chart)]
    points=[];normals=[];corners=[];cursor=head
    for i,(o,u,v,n,k) in enumerate(rows):
        q=HEADER+RECORD*i;header[q:q+12]=np.concatenate((o,u,v,n)).astype("<f4").view("<u4")
        header[q+12:q+14]=[k,cursor]
        o,u,v,n=header[q:q+12].view("<f4").astype("f8").reshape(4,3)
        corners.extend((o,o+u,o+v))
        uv=lattice(k);p=o+uv[:,0,None]*u+uv[:,1,None]*v
        points.append(p);normals.append(np.broadcast_to(n,p.shape).copy());cursor+=STRIDE*len(p)
    header[8:14]=np.concatenate((np.min(corners,axis=0),np.max(corners,axis=0))).astype("<f4").view("<u4")
    from bvg_oriented_gi import integrate_lobes
    e=integrate_lobes(np.concatenate(points),np.concatenate(normals),samples,.35,*params)
    if e.shape!=(count,6,3) or not np.isfinite(e).all() or np.any(e<0):raise ValueError("energy")
    result=np.concatenate((header,e.astype("<f4").view("<u4").ravel()))
    if len(result)!=cursor:raise ValueError("payload")
    with Path(output).open("xb") as file:result.tofile(file)
    report={"scope":__doc__.strip(),"triangles":len(rows),"texels":count,"bytes":result.nbytes,"samples":samples,"sources":sources,"field_sha256":digest(field),"chart_sha256":digest(charts),"oriented_sha256":digest(oriented),"manifest_sha256":digest(manifest),"output_sha256":digest(output)}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print(report,flush=True)

if __name__=="__main__":
    with cli_failures("bvg_pack_triangle_gi"):
        p=argparse.ArgumentParser(description=__doc__)
        for k in ("field","charts","oriented","root","manifest","asset","output"):p.add_argument(k)
        p.add_argument("--triangle",type=int,action="append",required=True);a=parse_cli(p,"bvg_pack_triangle_gi")
        bake(a.field,a.charts,a.oriented,a.root,a.manifest,a.asset,a.triangle,a.output)
