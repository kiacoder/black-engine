"""Refine the busiest bounded GI receiver-cell/probe lists into eight children.

Only original sorted leaf subsets are retained, with conservative swept
triangle bounds. No source geometry, lighting, or chart bytes change.
"""
import argparse,json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_gi_contact_chart_audit import fnv
MAGIC=0x42465231

def unpack(source):
    f=np.fromfile(source,"<u4")
    if len(f)<16 or f[0]!=0x47495738 or f[1]!=len(f):raise ValueError("GIW8")
    dims=np.array([(int(f[15])>>(8*i))&255 for i in range(3)])
    sub=(dims-1)*8;cells=int(np.prod(sub));start=int(f[4])+96*int(f[5])
    tab=f[start+cells:start+17*cells].reshape(-1,2);idx=f[start+17*cells:]
    b=f[16:16+int(f[3])];nodes=b[4:int(b[2])].reshape(-1,12)
    tri=b[int(b[2]):].reshape(-1,12).view("<f4")[:,[0,1,2,4,5,6,8,9,10]].reshape(-1,3,3).astype("f8")
    origin=f[8:11].view("<f4").astype("f8");spacing=f[12:15].view("<f4").astype("f8");bias=float(f[11:12].view("<f4")[0])
    return f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias

def child_bounds(ray,child,sub,origin,spacing,bias):
    cell=ray//8;k=ray%8;xyz=np.array([cell%sub[0],(cell//sub[0])%sub[1],cell//(sub[0]*sub[1])])
    fine=xyz*2+((child>>np.arange(3))&1)
    lo=origin+spacing*fine/16;hi=origin+spacing*(fine+1)/16
    q=origin+spacing*(xyz//8+((k>>np.arange(3))&1))
    pad=bias+.005+1e-5*np.maximum(1,np.maximum(abs(lo),np.maximum(abs(hi),abs(q))))
    return lo-pad-.03*(fine==0),hi+pad+.03*(fine==2*sub-1),q

def bake(source,ranking,output,limit=512):
    from pack_gi_world_candidates import intersects
    f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias=unpack(source)
    r=json.loads(Path(ranking).read_text())
    if r["field_sha256"]!=digest(source) or not 1<=limit<=2048:raise ValueError("ranking provenance")
    tlo,thi=tri.min(1),tri.max(1);selected=[]
    for row in r["heavy_rays"][:limit]:
        ray=row["ray"];off,count=map(int,tab[ray])
        if count!=row["leaves"] or not 1<=count<=256 or np.any(tab[(ray//8)*8:(ray//8+1)*8,1]==0xffffffff):raise ValueError("unbounded ray")
        children=[];leaves=idx[off:off+count]
        for child in range(8):
            lo,hi,q=child_bounds(ray,child,sub,origin,spacing,bias)
            keep=[]
            for leaf in leaves:
                start=int(nodes[leaf,3]);end=start+int(nodes[leaf,7])
                if any(intersects(lo,hi,q,q,tlo[j],thi[j]) for j in range(start,end)):keep.append(leaf)
            children.append(np.array(keep,"<u4"))
        mean=np.mean([len(q) for q in children])
        if mean<=.9*count:selected.append((ray,children,row,mean))
    selected.sort(key=lambda t:t[0])
    if not selected:raise ValueError("no refinements")
    mapping=np.zeros(len(tab),"<u4");entries=np.zeros((len(selected)*8,2),"<u4");lists=[];cursor=0
    rows=[]
    for i,(ray,children,row,mean) in enumerate(selected):
        mapping[ray]=i+1
        for child,leaves in enumerate(children):
            entries[i*8+child]=[cursor,len(leaves)];lists.append(leaves);cursor+=len(leaves)
        rows.append(dict(row,mean_child_leaves=float(mean),max_child_leaves=max(map(len,children))))
    header=np.array([MAGIC,8+len(mapping)+entries.size+cursor,len(mapping),len(selected),*fnv(f),0,0],"<u4")
    packed=np.concatenate((header,mapping,entries.ravel(),*lists))
    if packed.nbytes>16*1024*1024:raise ValueError("refinement budget")
    with Path(output).open("xb") as file:packed.tofile(file)
    report={"scope":__doc__.strip(),"source_sha256":digest(source),"ranking_sha256":digest(ranking),"output_sha256":digest(output),"selected_rays":len(selected),"bytes":packed.nbytes,"leaf_entries":cursor,"weighted_old_candidates":sum(q["visits"]*q["leaves"] for q in rows),"weighted_mean_child_candidates":sum(q["visits"]*q["mean_child_leaves"] for q in rows),"rows":rows}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print({k:v for k,v in report.items() if k!="rows"},flush=True)

if __name__=="__main__":
    with cli_failures("bvg_pack_fallback_refinement"):
        p=argparse.ArgumentParser(description=__doc__);p.add_argument("source");p.add_argument("ranking");p.add_argument("output");p.add_argument("--limit",type=int,default=512);a=parse_cli(p,"bvg_pack_fallback_refinement")
        bake(a.source,a.ranking,a.output,a.limit)
