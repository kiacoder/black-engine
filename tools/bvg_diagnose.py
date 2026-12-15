"""Automatically sample failure masks and correlate them with native buffers
and CPU-picked asset/triangle candidates. No visual or AI decision required.
"""
import json
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_xray import inspect
from visual_guardian_report import digest

def diagnose(report_path,root=None,manifest=None,max_checks=8):
    path=Path(report_path)
    r=json.loads(path.read_text(encoding="utf-8"))
    cap=Path(r["capture"])
    w,h=(1280,720) if r["resolution"]=="720p" else (1920,1080)
    if not 1<=max_checks<=32:raise ValueError("max checks must be 1..32")
    evidence=r.get("evidence_sha256",{}).get("buffers",{})
    for name in ("plane0.raw","plane1.raw","plane2.raw","plane3.raw"):
        if name in evidence and digest(cap/name)!=evidence[name]:raise ValueError("capture differs from report: "+name)
    cache={};rows=[];sampled=0
    for c in r["checks"]:
        if c["status"]!="FAIL":continue
        row={"id":c["id"],"stage":c["stage"],"measurement":c["measured"],"requirement":c["requirement"],"sample":None}
        mask=c.get("diagnostic_mask")
        if mask and Path(mask).name==mask and sampled<max_checks:
            with Image.open(path.parent/mask) as im:
                m=np.asarray(im.convert("L"))>0
            if m.shape==(h,w):
                yy,xx=np.nonzero(m)
                if len(xx):
                    # Pick a real affected pixel nearest the median coordinates.
                    k=np.argmin((xx-np.median(xx))**2+(yy-np.median(yy))**2)
                    row["sample"]=inspect(cap,r["resolution"],int(xx[k]),int(yy[k]),root,manifest,cache)
                    sampled+=1
            else:row["sample_note"]="mask has non-main-camera coordinate space"
        rows.append(row)
    return {"scope":"representative failing pixels and candidate assets; not proof of causal shader defect","report":str(path),"failed_checks":rows,"sampled_checks":sampled}
