"""V37 separate subpixel uncertainty audit; never suppresses original BVG masks.

Probe only the recorded hardware subpixel grid scale, retaining the exact
center ray and source/atlas provenance. A matching nearby intersection
demonstrates coverage sensitivity, not proof of a particular raster rule.
"""
import argparse,json
from pathlib import Path
import numpy as np
from bvg_shadow_geometry import Scene,texel_ray,BASIS,GUARD,NEAR
from visual_guardian_report import digest

def offsets(bits):
    if not 4<=bits<=12:raise ValueError("subpixel precision")
    step=2.**-bits
    return [(0.,0.)]+[(x*step,y*step) for y in (-1,0,1) for x in (-1,0,1) if x or y]

def classify(center,samples,actual,tolerance):
    if abs(center-actual)<=tolerance:return "center_match"
    if any(abs(x-actual)<=tolerance for x in samples):return "subpixel_coverage_sensitive"
    return "unexplained"

def projected_triangle(tri,eye,face,tile=130):
    q=np.asarray(tri)-eye
    z=q[:,face//2]*(-1 if face%2 else 1)
    if np.any(z<=NEAR):return None
    xy=(.5+(q@BASIS[face].T)*[1,-1]/(2*z[:,None]*GUARD))*tile
    return xy

def signed_edge_distances(tri,p):
    edges=np.roll(tri,-1,axis=0)-tri
    q=np.asarray(p)-tri
    cross=edges[:,0]*q[:,1]-edges[:,1]*q[:,0]
    area=edges[0,0]*edges[1,1]-edges[0,1]*edges[1,0]
    if abs(area)<1e-14:return None
    return (np.sign(area)*cross/np.linalg.norm(edges,axis=1)).tolist()

def evaluate(cap,proof,root,manifest,bits):
    cap,proof,root,manifest=map(Path,(cap,proof,root,manifest))
    r=json.loads(proof.read_text())
    if r["manifest_sha256"]!=digest(manifest):raise ValueError("manifest mismatch")
    for f,h in r["input_sha256"].items():
        if digest(cap/f)!=h:raise ValueError("input mismatch "+f)
    sc=Scene(root,manifest)
    if r["asset_sha256"]!=sc.assets:raise ValueError("source geometry mismatch")
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    lights=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    atlas=np.fromfile(cap/"point_depth.raw","<f4").reshape(2080,3120)
    items={i:(p,o,s) for i,_,p,o,s,_,_ in sc.items}
    rows=[];seen=set()
    for row in r["rows"]:
        for t in row["taps"]:
            if t["class"]!="atlas_mismatch":continue
            i,k,f=int(row["light"]),int(t["light_sample"]),int(t["face"])
            x,y=t["texel"];key=(i,k,f,x,y)
            if key in seen:continue
            seen.add(key)
            pr=lights[i,0];far=pr[3]+.65
            eye=pr[:3]+np.array([(1 if k&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if k&2 else -1)*c[47,2]/np.sqrt(3)])
            slot=i*6+f;stored=float(atlas[slot//12*260+(k>>1)*130+y,slot%12*260+(k&1)*130+x])
            actual=NEAR*far/((1-stored)*far+stored*NEAR)
            if abs(actual-t["atlas_z"])>1e-8:raise ValueError("recorded atlas mismatch")
            samples=[]
            for dx,dy in offsets(bits):
                z,hit=sc.nearest(eye,texel_ray(f,[x+dx,y+dy],130),far)
                samples.append({"offset":[dx,dy],"depth":z,"source":hit})
            center=samples[0]["depth"]
            if abs(center-t["mesh_z"])>1e-8:raise ValueError("center mismatch")
            tol=max(.02,.002*actual)
            cl=classify(center,[s["depth"] for s in samples[1:]],actual,tol)
            candidates={}
            for s in samples:
                hit=s["source"]
                if not hit or abs(s["depth"]-actual)>tol:continue
                key2=(hit["instance"],hit["triangle"])
                if key2 in candidates:continue
                p,o,scale=items[key2[0]];v,idx,*_=sc.cache[p];tri=v[idx[key2[1]]]*scale+o
                proj=projected_triangle(tri,eye,f)
                if proj is not None:
                    rounded=np.rint(proj*2**bits)/2**bits
                    candidates[key2]={"source":hit,"projected_xy":proj.tolist(),"center_signed_edge_distances_texels":signed_edge_distances(proj,[x+.5,y+.5]),"rounded_vertex_center_signed_edge_distances_texels":signed_edge_distances(rounded,[x+.5,y+.5])}
            rows.append({"pixel":row["pixel"],"light":i,"sample":k,"face":f,"texel":[x,y],"atlas_z":actual,"center_z":center,"classification":cl,"original_class":t["class"],"samples":samples,"candidate_projected_triangles":list(candidates.values())})
    if not rows:raise ValueError("no recorded atlas mismatch")
    return {"scope":__doc__,"subpixel_bits":bits,"step_texels":2.**-bits,"proof_sha256":digest(proof),"manifest_sha256":digest(manifest),"rows":rows}
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("proof");p.add_argument("root");p.add_argument("manifest");p.add_argument("output");p.add_argument("--bits",type=int,required=True);a=p.parse_args()
    r=evaluate(a.capture,a.proof,a.root,a.manifest,a.bits)
    with Path(a.output).open("x",encoding="utf-8") as f:json.dump(r,f,indent=2,allow_nan=False)
    print(json.dumps(r["rows"],indent=2))
