"""V35 validate guarded bias candidate against physically classified tap witnesses."""
import json,argparse
from pathlib import Path
import numpy as np
from visual_guardian_report import digest
from bvg_chart_delta_audit import FILES
from bvg_lighting import LUMA
def evaluate(root):
    root=Path(root);a=root/"v35_bias_reference/capture";b=root/"v35_bias_candidate/capture"
    rr,cr=[json.loads((x.parent/"run.json").read_text()) for x in (a,b)]
    if rr["status"]!="CAPTURED_UNGATED" or cr["status"]!="CAPTURED_UNGATED" or rr["input_sha256"]!=cr["input_sha256"]:raise ValueError("same build")
    if rr["command"][4:]!=[x for x in cr["command"][4:] if x!="--bvg-local-bias-cap"] or "--bvg-local-bias-cap" not in cr["command"]:raise ValueError("policy")
    old=root/"v34_main_reference/capture";proof=json.loads((root/"v35_guarded_cap_target_taps.json").read_text())
    for f in (*FILES,"cluster_words.raw"):
        if len({digest(x/f) for x in (old,a,b)})!=1:raise ValueError("input mismatch "+f)
    for f,h in proof["input_sha256"].items():
        if digest(a/f)!=h:raise ValueError("tap proof mismatch "+f)
    x,y=[np.fromfile(p/"plane3.raw","<f4").reshape(1080,1920,4) for p in (a,b)]
    if not np.isfinite(x).all() or not np.isfinite(y).all() or not np.array_equal(x[:,:,3],y[:,:,3]):raise ValueError("invalid HDR")
    delta=(x[:,:,:3].astype("f8")-y[:,:,:3])@LUMA
    expected={};seen=set()
    for row in proof["rows"]:
        p=tuple(row["pixel"])
        for t in row["taps"]:
            k=(p,row["light"],t["light_sample"],t["face"],*t["texel"])
            if k in seen:continue
            seen.add(k)
            if t["class"]=="blocked" and t["lit"]["existing"] and not t["lit"]["guarded_metric_cap"]:
                expected[p]=expected.get(p,0)+t["radiance_weight"]
    if not expected:raise ValueError("no repaired witness")
    rows=[{"pixel":list(p),"certified_minimum_luma_reduction":v,"native_luma_reduction":float(delta[p[1],p[0]]),"passed":bool(delta[p[1],p[0]]>=v-2e-6)} for p,v in expected.items()]
    return {"scope":"sampled tap correctness, not a full scene repair","matched_inputs":{f:digest(a/f) for f in (*FILES,"cluster_words.raw")},"baseline_matches_v34":digest(old/"plane3.raw")==digest(a/"plane3.raw"),"pixels_changed":int(np.any(x[:,:,:3].view("u4")!=y[:,:,:3].view("u4"),2).sum()),"darkened_gt_1e5":int((delta>1e-5).sum()),"brightened_gt_1e5":int((delta< -1e-5).sum()),"max_luma_reduction":float(delta.max()),"max_luma_increase":float(-delta.min()),"witnesses":rows,"passed":all(q["passed"] for q in rows)}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root");p.add_argument("output");a=p.parse_args()
    r=evaluate(a.root)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps({k:v for k,v in r.items() if k!="matched_inputs"},indent=2))
    raise SystemExit(0 if r["passed"] else 1)
