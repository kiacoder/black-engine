"""Independent sampled FP64 original-BVH vs BFS1 leaf-list oracle."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_sentinel_cache import MAGIC,domain
from bvg_pack_fallback_refinement import unpack
from bvg_gi_contact_chart_audit import fnv
from visual_guardian_report import digest

def verify(source,packed,seed=20261203):
    from numba import njit
    @njit
    def box(lo,hi,o,d,dist):
        a=0.;b=dist
        for k in range(3):
            if d[k]==0:
                if o[k]<lo[k] or o[k]>hi[k]:return False
            else:
                x=(lo[k]-o[k])/d[k];y=(hi[k]-o[k])/d[k]
                a=max(a,min(x,y));b=min(b,max(x,y))
                if a>b:return False
        return True
    @njit
    def hit(t,o,d,dist):
        a=t[0];e=t[1]-a;h=t[2]-a;p=np.cross(d,h);det=np.dot(e,p)
        if abs(det)<=1e-7*np.sqrt(np.dot(e,e)*np.dot(h,h)*np.dot(d,d)):return False
        s=o-a;u=np.dot(s,p)/det
        if u< -8e-6 or u>1+8e-6:return False
        v=np.cross(s,e);w=np.dot(d,v)/det
        if w< -8e-6 or u+w>1+8e-6:return False
        z=np.dot(h,v)/det
        return z>=0 and z<dist
    @njit
    def walk(nodes,nf,tri,o,q,ids,full):
        d=q-o;dist=np.sqrt(np.dot(d,d))
        if dist==0:return False,0,0
        d=d/dist;i=0;nv=0;tv=0
        stop=len(nodes) if full else len(ids)
        while i<stop:
            j=i if full else ids[i];nv+=1
            if not box(nf[j,:3],nf[j,4:7],o,d,dist):
                i=nodes[j,8] if full else i+1;continue
            c=nodes[j,7]
            if c==0:i+=1;continue
            for k in range(c):
                tv+=1
                if hit(tri[nodes[j,3]+k],o,d,dist):return True,nv,tv
            i=nodes[j,8] if full else i+1
        return False,nv,tv
    f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias=unpack(source)
    t=np.fromfile(packed,"<u4")
    if len(t)<8 or t[0]!=MAGIC or t[1]!=len(t) or t[2]!=len(tab) or list(t[4:6])!=fnv(f):raise ValueError("provenance")
    m=t[8:8+len(tab)];entries=t[8+len(tab):8+len(tab)+4*int(t[3])].reshape(-1,4);data=t[8+len(tab)+4*int(t[3]):]
    selected=np.flatnonzero(m);cursor=0
    if not np.array_equal(m[selected],np.arange(1,len(selected)+1)):raise ValueError("mapping")
    rng=np.random.default_rng(seed);corners=((np.arange(8)[:,None]>>np.arange(3))&1)
    mismatch=[];cost_increases=0;cells={};samples=blocked=badbounds=oldnodes=newnodes=oldtri=newtri=0
    nf=nodes.view("<f4").astype("f8")
    for ray in selected:
        off,count,nb,tb=map(int,entries[m[ray]-1]);leaves=data[off:off+count]
        if off!=cursor or tab[ray,1]!=0xffffffff or np.any(leaves>=len(nodes)) or np.any(nodes[leaves,7]==0) or np.any(leaves[1:]<=leaves[:-1]) or count>nb or int(nodes[leaves,7].sum())!=tb:raise ValueError("entry")
        cursor+=count
        cell=int(ray)//8
        cellnb=celltb=0
        for k in range(8):
            i=8*cell+k
            if tab[i,1]==0xffffffff:
                if not m[i]:raise ValueError("partial cell")
                row=entries[m[i]-1];cellnb+=int(row[2]);celltb+=int(row[3])
            else:
                o,c=map(int,tab[i]);cellnb+=c;celltb+=int(nodes[idx[o:o+c],7].sum())
        if cellnb>int(f[6]) or celltb>int(f[7]):raise ValueError("cell budget")
        row=cells.setdefault(cell,dict(cell=cell,old_nodes=0,new_nodes=0,samples=0))
        lo,hi,q=domain(int(ray),sub,origin,spacing,bias)
        for o in lo+(hi-lo)*np.vstack((corners,rng.random((64,3)))):
            a,n,x=walk(nodes,nf,tri,o,q,leaves,True);b,mv,y=walk(nodes,nf,tri,o,q,leaves,False)
            samples+=1;blocked+=a;oldnodes+=n;newnodes+=mv;oldtri+=x;newtri+=y
            badbounds+=int(n>nb or x>tb)
            row['old_nodes']+=int(n);row['new_nodes']+=int(mv);row['samples']+=1
            cost_increases+=int(mv>n)
            if a!=b or y!=x:mismatch.append({"ray":int(ray),"blocked":[bool(a),bool(b)],"nodes":[int(n),int(mv)],"triangle_tests":[int(x),int(y)]})
    if cursor!=len(data):raise ValueError("payload")
    return {"scope":__doc__.strip(),"sampled_segments":samples,"blocked_segments":blocked,"mismatches":len(mismatch),"cost_increase_samples":cost_increases,"cells":list(cells.values()),"seed":seed,"budget_bound_violations":badbounds,"old_node_visits":oldnodes,"new_node_visits":newnodes,"old_triangle_tests":oldtri,"new_triangle_tests":newtri,"worst":mismatch[:10],"source_sha256":digest(source),"cache_sha256":digest(packed),"passed":not mismatch and not badbounds}
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("source");p.add_argument("packed");p.add_argument("--seed",type=int,default=20261203);p.add_argument("--output",type=Path,required=True);a=p.parse_args()
    r=verify(a.source,a.packed,a.seed)
    with a.output.open("x",encoding="utf-8") as file:json.dump(r,file,indent=2)
    print({k:v for k,v in r.items() if k!="cells"},flush=True);raise SystemExit(0 if r["passed"] else 1)
