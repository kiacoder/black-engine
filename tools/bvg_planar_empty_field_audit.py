"""V52: validate empty cached-list opportunity, not observed reflection ray frequency."""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_pack_fallback_refinement import unpack
from visual_guardian_report import digest
SENTINEL=0xffffffff
def dispatch(count,narrow_count,dist,bias):
    # Old caller rejects short or unordered distances before any traversal.
    if not dist>bias:return "clear"
    if count==SENTINEL:return "full"
    if narrow_count is not None and narrow_count!=SENTINEL:count=narrow_count
    return "clear" if count==0 else "cached"
def empty_dispatch(count,narrow_count,dist,bias):
    # New code resolves metadata first but preserves full sentinel precedence.
    if count==SENTINEL:return "full" if dist>bias else "clear"
    if narrow_count is not None and narrow_count!=SENTINEL:count=narrow_count
    if count==0 or not dist>bias:return "clear"
    return "cached"
def evaluate(field):
    field=Path(field);f,dims,sub,tab,idx,nodes,tri,origin,spacing,bias=unpack(field)
    cells=int(np.prod(sub));start=int(f[4])+96*int(f[5])
    if len(tab)!=cells*8 or start+17*cells>len(f):raise ValueError("table range")
    cert=((f[start:start+cells,None]>>np.arange(0,16,2,dtype="u4"))&3).ravel()
    if np.any(cert==3):raise ValueError("reserved certificate")
    count=tab[:,1];off=tab[:,0].astype("u8")
    bounded=count!=SENTINEL
    if np.any(off[bounded]+count[bounded].astype("u8")>len(idx)):raise ValueError("cached list range")
    unknown=cert==0
    return {"field_sha256":digest(field),"cells":cells,"entries":len(tab),"empty_entries":int((count==0).sum()),"unknown_entries":int(unknown.sum()),"unknown_empty_entries":int((unknown&(count==0)).sum()),"unknown_nonempty_bounded":int((unknown&bounded&(count>0)).sum()),"unknown_sentinel":int((unknown&~bounded).sum()),"unknown_empty_fraction":float((unknown&(count==0)).sum()/unknown.sum()),"limitations":"Counts over validated field table, not a histogram of executed reflection rays. Edge narrow-list override and full sentinel precedence retained; no geometry, certificates, or traversal budgets changed."}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("field");p.add_argument("output");a=p.parse_args();r=evaluate(a.field)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(r)
