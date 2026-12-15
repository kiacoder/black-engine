"""Reconstruct the validated oriented-instance inventory from the retained expanded field manifest."""
import argparse,json
from collections import defaultdict
from pathlib import Path
from visual_guardian_report import digest
def build(source,output):
    source=Path(source);r=json.loads(source.read_text());groups=defaultdict(list)
    for x in r["sources"]:groups[int(x["instance"])].append(x)
    rows=[]
    for instance,items in sorted(groups.items()):
        assets={x["asset"] for x in items}
        if len(assets)!=1:raise ValueError("instance asset ambiguity")
        rows.append({"instance":instance,"asset":next(iter(assets)),"patches":len(items),
                     "texels":sum(int(x["width"])*int(x["height"]) for x in items)})
    if len(rows)!=5 or sum(x["patches"] for x in rows)!=r["patches"] or sum(x["texels"] for x in rows)!=r["texels"]:
        raise ValueError("inventory totals")
    out={"manifest_sha256":r["manifest_sha256"],"rows":rows,
         "source_report_sha256":digest(source),"scope":"Reconstructed from the exact retained expanded-oriented source records; all instance, asset, patch and texel totals are cross-checked."}
    with Path(output).open("x",encoding="utf-8") as f:json.dump(out,f,indent=2)
    print("instances",len(rows),"patches",sum(x["patches"] for x in rows),"texels",sum(x["texels"] for x in rows))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("source");p.add_argument("output");a=p.parse_args();build(a.source,a.output)
