"""Deterministic analytic metamorphic/fuzz laboratory.
Exercises an independent reference model, NOT the production renderer.
Optional mutation proves the tests reject an intentionally defective model.
"""
import copy
import json
from pathlib import Path
import numpy as np
from bvg_oracle import scene,render,intersect,direct

def transform(s,delta):
    s=copy.deepcopy(s)
    for k in ("eye","target"):s[k]=(np.array(s[k])+delta).tolist()
    for o in s["spheres"]:o["center"]=(np.array(o["center"])+delta).tolist()
    for l in s["lights"]:l["position"]=(np.array(l["position"])+delta).tolist()
    return s

def scale_light(s,factor):
    s=copy.deepcopy(s);s["sky"]=(np.asarray(s["sky"])*factor).tolist()
    for l in s["lights"]:l["intensity"]=(np.asarray(l["intensity"])*factor).tolist()
    for o in s["spheres"]:
        if "emission" in o:o["emission"]=(np.asarray(o["emission"])*factor).tolist()
    return s

def experiment(s,seed=1,mutation=None):
    def run(x):
        a=render(x,32,24,8,2,seed)
        if mutation=="nonlinear":a["hdr"]=a["hdr"]**2
        if mutation=="translation":a["hdr"]+=abs(x["eye"][0])*.01
        if mutation=="order":a["hdr"]+=x["spheres"][0]["id"]*.01
        return a
    base=run(s);scaled=run(scale_light(s,2));zero=run(scale_light(s,0))
    translated=run(transform(s,np.array([4.25,-2,7.])))
    reverse=copy.deepcopy(s);reverse["spheres"].reverse();reordered=run(reverse)
    result=[]
    def add(id,a,b,tol=1e-8):
        err=float(np.max(abs(a-b)));result.append({"id":id,"error":err,"tolerance":tol,"pass":err<=tol})
    add("LAB-LINEAR",scaled["hdr"],2*base["hdr"])
    add("LAB-ZERO",zero["hdr"],np.zeros_like(base["hdr"]))
    add("LAB-TRANSLATE",translated["hdr"],base["hdr"])
    add("LAB-ORDER",reordered["hdr"],base["hdr"])
    add("LAB-ID-ORDER",reordered["object_id"],base["object_id"],0)
    # Independent analytic point test: blocker reduces direct illumination.
    a={"spheres":[{"id":1,"center":[0,0,2],"radius":.4,"albedo":[.5,.5,.5]}],"lights":[{"position":[0,0,4],"intensity":[4,4,4]}]}
    p=np.array([[0.,0.,0.]]);n=np.array([[0.,0.,1.]]);albedo=np.ones((1,3))
    blocked=direct(a,p,n,albedo)
    a["spheres"]=[]
    unblocked=direct(a,p,n,albedo)
    add("LAB-BLOCKER",blocked,np.zeros_like(blocked))
    add("LAB-LAMBERT",unblocked,np.full((1,3),4/(16*np.pi)))
    return result

def random_scene(seed):
    rng=np.random.default_rng(seed);s=scene()
    s["spheres"]=s["spheres"][-1:]
    # Nonoverlapping grid avoids undefined exactly coincident hit ties.
    for j in range(int(rng.integers(1,7))):
        radius=float(rng.uniform(.025,.43))
        s["spheres"].append({"id":j+10,"center":[(j%3-1)*1.15,radius,1+j//3*1.25],
                             "radius":radius,"albedo":rng.uniform(.02,.95,3).tolist()})
    s["lights"]=[{"position":rng.uniform([-3,2,-3],[3,5,4]).tolist(),"intensity":rng.uniform(.01,75,3).tolist()}]
    s["sky"]=rng.uniform(0,.3,3).tolist()
    return s

def minimize(s,failed,seed,mutation):
    s=copy.deepcopy(s)
    changed=True
    while changed and len(s["spheres"])>1:
        changed=False
        for i in range(len(s["spheres"])):
            candidate=copy.deepcopy(s);del candidate["spheres"][i]
            if any(not x["pass"] and x["id"]==failed for x in experiment(candidate,seed,mutation)):
                s=candidate;changed=True;break
    return s

def fuzz(out,count=16,seed=100,mutation=None):
    if not 1<=count<=256:raise ValueError("count must be 1..256")
    out=Path(out);out.mkdir(parents=True,exist_ok=False)
    cases=[];failures=0
    for i in range(count):
        k=seed+i;s=random_scene(k);r=experiment(s,k,mutation)
        failed=[x["id"] for x in r if not x["pass"]]
        cases.append({"seed":k,"checks":r,"failed":failed})
        if failed:
            failures+=1
            if failures==1:
                (out/"first_failure.json").write_text(json.dumps(s,indent=2))
                (out/"minimized.json").write_text(json.dumps(minimize(s,failed[0],k,mutation),indent=2))
    report={"scope":"analytic CPU model","seed":seed,"mutation":mutation,"cases":cases,"failed_cases":failures,"checks":sum(len(c["checks"]) for c in cases)}
    (out/"fuzz.json").write_text(json.dumps(report,indent=2,allow_nan=False))
    return report
