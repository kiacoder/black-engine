"""Select entire BFS1 cells using independent sampled node-work measurements."""
import argparse,json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_pack_sentinel_cache import MAGIC

def select(source,audit,target):
    r=json.loads(Path(audit).read_text());t=np.fromfile(source,"<u4")
    if t[0]!=MAGIC or t[1]!=len(t) or digest(source)!=r["cache_sha256"] or not r["passed"]:raise ValueError("selection provenance")
    chosen={q["cell"] for q in r["cells"] if q["new_nodes"]<=.9*q["old_nodes"]}
    m=t[8:8+int(t[2])];e=t[8+int(t[2]):8+int(t[2])+4*int(t[3])].reshape(-1,4);data=t[8+int(t[2])+4*int(t[3]):]
    newmap=np.zeros_like(m);rows=[];payload=[];cursor=0
    for ray in np.flatnonzero(m):
        if ray//8 not in chosen:continue
        off,n,nb,tb=map(int,e[m[ray]-1]);newmap[ray]=len(rows)+1;rows.append((cursor,n,nb,tb));payload.append(data[off:off+n]);cursor+=n
    if not rows:raise ValueError("no improving cells")
    header=t[:8].copy();header[3]=len(rows);header[1]=8+len(m)+4*len(rows)+cursor
    out=np.concatenate((header,newmap,np.array(rows,"<u4").ravel(),*payload))
    with Path(target).open("xb") as file:out.tofile(file)
    report={"cells":len(chosen),"rays":len(rows),"bytes":out.nbytes,"selection_seed":r["seed"],"old_node_visits":sum(q["old_nodes"] for q in r["cells"] if q["cell"] in chosen),"new_node_visits":sum(q["new_nodes"] for q in r["cells"] if q["cell"] in chosen),"output_sha256":digest(target)}
    Path(target).with_suffix(".json").write_text(json.dumps(report,indent=2));return report
if __name__=="__main__":
    with cli_failures("bvg_select_sentinel_cache"):
        p=argparse.ArgumentParser(description=__doc__);p.add_argument("source");p.add_argument("audit");p.add_argument("target");a=parse_cli(p,"bvg_select_sentinel_cache")
        print(select(a.source,a.audit,a.target))
