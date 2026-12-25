"""Trace changed shadow decisions to receiver plane, raster depth and source mesh."""
import argparse,json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_shadow_geometry import Scene,taps,texel_ray,BASIS
from bvg_xray import pick
from bvg_oracle import unit

def audit(capture,mask,root,manifest):
    cap=Path(capture);m=np.asarray(Image.open(mask).convert("L"))>0;h,w=m.shape
    c=np.fromfile(cap/"camera.raw","<f4").astype("f8").reshape(48,4)
    d=np.fromfile(cap/"plane2.raw","<f4").astype("f8").reshape(h,w)
    normals=np.fromfile(cap/"plane1.raw","<f2").reshape(h,w,4).astype("f8")
    atlas=np.fromfile(cap/"point_depth.raw","<f4").reshape(2080,3120)
    records=np.fromfile(cap/"light_records.raw","<f4").astype("f8").reshape(-1,2,4)
    scene=Scene(root,manifest);cache={};rays={}
    def reconstruct(y,x):
        z=c[4,1]/(min(d[y,x],.999999)-c[4,0])
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)*c[1,:3]+((y+.5)*c[4,3]*2-1)*c[2,:3]
        return c[0,:3]+ray*z,z,ray
    rows=[];receivers=[]
    for y,x in np.argwhere(m):
        pos,z,ray=reconstruct(y,x)
        hits=pick(root,manifest,c[0,:3],ray,z,cache)
        hits=[v for v in hits if v["alpha_mode"]=="OPAQUE" and v["depth_error"]<.002]
        if not hits:continue
        hit=hits[0];true=np.asarray(hit["geometric_normal"])
        p0,z0,_=reconstruct(y,x&~1);p1,z1,_=reconstruct(y,(x&~1)+1)
        p2,z2,_=reconstruct(y&~1,x);p3,z3,_=reconstruct((y&~1)+1,x)
        gn=np.cross(p1-p0,p3-p2);gn=gn/max(np.linalg.norm(gn),1e-30)
        if max(abs(z1-z0),abs(z3-z2))>max(.04,z*.025):gn[:]=0
        n=unit(normals[y,x,:3][None])[0]
        if gn@true<0:gn=-gn
        receivers.append({"pixel":[int(x),int(y)],"hit":hit,"normal":gn.tolist(),"normal_dot":float(gn@true)})
        for i,(pr,ci) in enumerate(records):
            delta=pr[:3]-pos
            if delta@delta>=pr[3]**2:continue
            for k in range(4):
                light=pr[:3]+np.array([(1 if k&1 else -1)*c[47,1]/np.sqrt(3),c[47,3],(1 if k&2 else -1)*c[47,2]/np.sqrt(3)])
                q=pos-light
                if q[1]>=0 or n@q>=0:continue
                radius=pr[3]+.65;A=radius/(radius-.1)
                face,ts=taps(q,130);slot=i*6+face
                zz=abs(q[face//2]);center=(.5+(BASIS[face]@q)*[1,-1]/(2*zz*1.015625))*130-.5
                pd=gn@q;threshold=.001*max(np.linalg.norm(q),.0001)
                f=np.clip(abs(pd)/threshold,0,1);fade=f*f*(3-2*f)
                grad=-A*.1*2*1.015625*(BASIS[face]@gn)*[1,-1]/(np.sign(pd)*max(abs(pd),threshold)*130) if pd else np.zeros(2)
                for xy,weight in ts:
                    if weight<.01:continue
                    corrected=A*(1-.1/zz)+np.clip(grad@(np.array(xy)-center),-.002,.002)*fade
                    stored=float(atlas[slot//12*260+(k>>1)*130+xy[1],slot%12*260+(k&1)*130+xy[0]])
                    tapz=A*.1/max(A-corrected,1e-6);storedz=A*.1/max(A-stored,1e-6)
                    if not (corrected-.00035<=stored and tapz-.005>storedz):continue
                    raytap=texel_ray(face,xy,130)
                    exact=(true@q)/(true@raytap) if abs(true@raytap)>1e-10 else None
                    key=(i,k,face,*xy)
                    if key not in rays:rays[key]=scene.nearest(light,raytap,radius)
                    sourcez,source=rays[key]
                    rows.append({"pixel":[int(x),int(y)],"light":i,"sample":k,"face":face,"texel":list(xy),"weight":weight,
                                 "estimated_receiver_z":tapz,"exact_plane_z":exact,"atlas_z":storedz,"source_z":sourcez,"source":source,
                                 "same_instance":bool(source and source["instance"]==hit["instance_id"]),
                                 "plane_error_m":None if exact is None else tapz-exact,
                                 "exact_gap_m":None if exact is None else exact-storedz})
    return {"scope":"changed V9-lit V10-shadowed taps on flagged pixels; CPU mesh candidates, not raster IDs","receivers":receivers,"changed_taps":rows}
if __name__=="__main__":
    with cli_failures("bvg_shadow_bias_audit"):
        p=argparse.ArgumentParser();p.add_argument("capture");p.add_argument("mask");p.add_argument("root");p.add_argument("manifest");p.add_argument("output",type=Path);a=parse_cli(p,"bvg_shadow_bias_audit")
        r=audit(a.capture,a.mask,a.root,a.manifest);a.output.write_text(json.dumps(r,indent=2,default=lambda v:v.item()));print("receivers",len(r["receivers"]),"changed taps",len(r["changed_taps"]))
        for v in r["receivers"]:get_logger("bvg_shadow_bias_audit").debug("%s %s %s",v["pixel"],v["hit"]["asset"],v["normal_dot"])
        for v in r["changed_taps"][:20]:get_logger("bvg_shadow_bias_audit").debug("%s %s %s same %s plane error %s gap %s",v["pixel"],v["light"],v["sample"],v["same_instance"],v["plane_error_m"],v["exact_gap_m"])
