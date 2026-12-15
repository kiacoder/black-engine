"""Adapt matched LFX attribution witnesses to the chart-contact replay schema."""
import argparse,json
from pathlib import Path
from visual_guardian_report import digest
FILES=("plane0.raw","plane1.raw","plane2.raw","point_depth.raw","light_records.raw","emission.raw","shadow_depth.raw","visibility.raw")
def build(capture,control,attribution,resolution,output):
    cap,zero=Path(capture),Path(control);a=json.loads(Path(attribution).read_text())
    rc=json.loads((cap.parent/"run.json").read_text());rz=json.loads((zero.parent/"run.json").read_text())
    if rc.get("input_sha256")!=rz.get("input_sha256"):raise ValueError("unmatched executable/fixture")
    rows=[]
    for code,mask in a["masks"].items():
        for w in mask.get("witnesses",[]):
            kind={0:"direct_dominated",1:"gi_dominated",2:"mixed"}.get(w.get("class"))
            if kind in ("gi_dominated","mixed"):
                rows.append({"mask":code,"pixel":w["pixel"],"outward_pixel":w["comparison"],"class":kind})
    if not rows:raise ValueError("no GI contact witnesses")
    report={"resolution":resolution,"target_hdr_sha256":digest(cap/"plane3.raw"),
            "control_hdr_sha256":digest(zero/"plane3.raw"),
            "source_sha256":{f:digest(cap/f) for f in FILES},"rows":rows,
            "source_attribution_sha256":digest(attribution),"witness_count":len(rows)}
    with Path(output).open("x",encoding="utf-8") as f:json.dump(report,f,indent=2)
    print("GI contact witness pairs",len(rows),"source buffers",len(FILES))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("control");p.add_argument("attribution");p.add_argument("--resolution",choices=("720p","1080p"),required=True);p.add_argument("--output",required=True);a=p.parse_args()
    build(a.capture,a.control,a.attribution,a.resolution,a.output)
