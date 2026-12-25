"""Build budget-certified replacement lists for full-BVH sentinel cells.

For each of eight corner rays, bound all original node visits and triangle
tests over the padded receiver subcell. Only admit a cell if both summed
bounds are <= the existing shared budgets. This preserves exhaustion
semantics, rather than assuming observed absence of exhaustion is a proof.
"""
import argparse,json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from bvg_pack_fallback_refinement import unpack
from bvg_gi_contact_chart_audit import fnv
from visual_guardian_report import digest
MAGIC=0x42465331

def domain(ray,sub,origin,spacing,bias):
    cell=ray//8;k=ray%8;xyz=np.array([cell%sub[0],(cell//sub[0])%sub[1],cell//(sub[0]*sub[1])])
    lo=origin+spacing*xyz/8;hi=origin+spacing*(xyz+1)/8
    q=origin+spacing*(xyz//8+((k>>np.arange(3))&1))
    pad=bias+.005+1e-5*np.maximum(1,np.maximum(abs(lo),np.maximum(abs(hi),abs(q))))
    return lo-pad-.03*(xyz==0),hi+pad+.03*(xyz==sub-1),q

def bake(source,output):
    from numba import njit
    from pack_gi_world_candidates import intersects
    @njit
    def bound(nodes,nf,lo,hi,q):
        n=0;visits=0;tests=0;count=0
        leaves=np.empty(len(nodes),np.uint32)
        while n<len(nodes):
            visits+=1
            if not intersects(lo,hi,q,q,nf[n,:3],nf[n,4:7]):
                n=nodes[n,8];continue
            c=nodes[n,7]
            if c==0:n+=1;continue
            leaves[count]=n;count+=1;tests+=c;n=nodes[n,8]
        return visits,tests,leaves[:count]
    f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias=unpack(source)
    cells=np.unique(np.flatnonzero(tab[:,1]==0xffffffff)//8)
    selected=[];rejected=[];records=[]
    for cell in cells:
        cell=int(cell);nb=tb=0;items=[]
        for k in range(8):
            ray=cell*8+k;off,count=map(int,tab[ray])
            if count!=0xffffffff:
                nb+=count;tb+=int(nodes[idx[off:off+count],7].sum())
            else:
                lo,hi,q=domain(ray,sub,origin,spacing,bias)
                n,t,leaves=bound(nodes,nodes.view("<f4"),lo,hi,q)
                nb+=n;tb+=t;items.append((ray,leaves,int(n),int(t)))
        row={"cell":cell,"node_bound":nb,"triangle_bound":tb,"sentinel_rays":len(items)}
        if nb>int(f[6]) or tb>int(f[7]):rejected.append(row);continue
        selected.append(row)
        records.extend((ray,leaves,n,t,nb,tb) for ray,leaves,n,t in items)
    if not records:raise ValueError("no budget-certified cells")
    mapping=np.zeros(len(tab),"<u4");entries=np.zeros((len(records),4),"<u4");lists=[];cursor=0
    for i,(ray,leaves,n,t,nb,tb) in enumerate(records):
        mapping[ray]=i+1;entries[i]=[cursor,len(leaves),n,t];lists.append(leaves);cursor+=len(leaves)
    header=np.array([MAGIC,8+len(mapping)+entries.size+cursor,len(mapping),len(records),*fnv(f),0,0],"<u4")
    packed=np.concatenate((header,mapping,entries.ravel(),*lists))
    if packed.nbytes>16*1024*1024:raise ValueError("budget")
    with Path(output).open("xb") as file:packed.tofile(file)
    report={"scope":__doc__.strip(),"source_sha256":digest(source),"output_sha256":digest(output),"source_cells":len(cells),"certified_cells":len(selected),"rejected_cells":len(rejected),"sentinel_rays":len(records),"bytes":packed.nbytes,"leaf_entries":cursor,"max_certified_node_bound":max(x["node_bound"] for x in selected),"max_certified_triangle_bound":max(x["triangle_bound"] for x in selected),"selected":selected,"rejected":rejected}
    with Path(output).with_suffix(".json").open("x",encoding="utf-8") as file:json.dump(report,file,indent=2)
    print({k:v for k,v in report.items() if k not in ("selected","rejected")},flush=True)
if __name__=="__main__":
    with cli_failures("bvg_pack_sentinel_cache"):
        p=argparse.ArgumentParser(description=__doc__);p.add_argument("source");p.add_argument("output");a=parse_cli(p,"bvg_pack_sentinel_cache");bake(a.source,a.output)
