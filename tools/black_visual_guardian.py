"""Black Visual Guardian: deterministic native render-buffer validation.

Exit 0: all required checks pass; 1: detected failures; 2: invalid invocation.
No AI, network, automatic baseline acceptance, or renderer modification.
"""
import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import csv
import json
import statistics
import sys
from pathlib import Path
import numpy as np
from PIL import Image
from bvg_native_motion import motion_group
from visual_guardian_report import digest, ledger, write_report
from visual_guardian_advanced import temporal_group, scale_group, pacing_metrics, periodic_residual, pacing_forensics

LUMA = np.array([.2126, .7152, .0722], dtype=np.float32)
PROFILE = Path(__file__).with_name("visual_guardian_station04.json")


class Guardian:
    def __init__(self, root, profile, width, height, output=None):
        self.root, self.p = Path(root), profile
        self.w, self.h, self.output = width, height, output
        self.results = []
        self.cache = {}

    def array(self, name, dtype, channels, width=None, height=None, packed=False):
        w, h = width or self.w, height or self.h
        key = (name, dtype, channels, w, h, packed)
        if key not in self.cache:
            dt = np.dtype(dtype)
            stride = w*channels*dt.itemsize if packed else (w * channels * dt.itemsize + 255) // 256 * 256
            path = self.root / name
            if path.stat().st_size != h * stride:
                raise ValueError(f"{name}: expected {h*stride} bytes, got {path.stat().st_size}")
            self.cache[key] = np.memmap(path, dtype=dt, mode="r", shape=(h, stride//dt.itemsize))[:, :w*channels].reshape(h,w,channels)
        return self.cache[key]

    def camera(self):
        c = np.fromfile(self.root/"camera.raw", "<f4").reshape(-1,4)
        if c.shape != (48,4) or not np.isfinite(c).all() or c[4,1] >= 0 or not np.allclose(c[4,2:], [1/self.w,1/self.h], rtol=1e-5):
            raise ValueError("invalid camera ABI or resolution")
        if not np.allclose(c[0,:3],self.p["camera_eye"],atol=.001,rtol=0) or not np.allclose(c[3,:3],self.p["camera_forward"],atol=.001,rtol=0):
            raise ValueError("capture is not the selected fixture camera")
        return c

    def add(self, code, stage, passed, measured, limit, mask=None, kind="invariant"):
        row = dict(id=code, stage=stage, kind=kind, status="PASS" if passed else "FAIL",
                   measured=measured, requirement=limit)
        if mask is not None:
            mask = np.asarray(mask,dtype=bool)
            yy,xx=np.nonzero(mask)
            row["affected_pixels"]=int(len(xx))
            if len(xx):
                row["bbox_xyxy"]=[int(xx.min()),int(yy.min()),int(xx.max()+1),int(yy.max()+1)]
                if not passed and self.output:
                    path=self.output/(code+".png")
                    Image.fromarray(mask.astype("u1")*255).save(path)
                    row["diagnostic_mask"]=path.name
        self.results.append(row)

    def require(self, code, stage, mask, allowed=0, kind="invariant"):
        count=int(np.count_nonzero(mask))
        self.add(code,stage,count<=allowed,count,{"max_bad_pixels":allowed},mask,kind)

    def metric(self, code, stage, value, low=None, high=None, kind="fixture", mask=None):
        value=float(value)
        self.add(code,stage,np.isfinite(value) and (low is None or value>=low) and (high is None or value<=high),
                 value if np.isfinite(value) else None,{"min":low,"max":high},mask,kind)

    def region(self, name):
        x0,y0,x1,y1=self.p["regions"][name]
        return np.s_[int(y0*self.h):int(y1*self.h),int(x0*self.w):int(x1*self.w)]

    def region_mask(self,name,local=None):
        mask=np.zeros((self.h,self.w),bool)
        mask[self.region(name)]=True if local is None else local
        return mask

    def geometry(self):
        d=self.array("plane2.raw","<f4",1)[:,:,0]
        n=self.array("plane1.raw","<f2",4).astype("f4")
        a=self.array("plane0.raw","u1",4)
        h=self.array("plane3.raw","<f4",4)
        c=self.camera()
        covered=d<1
        self.require("BVG-GEO-001","depth",~np.isfinite(d)|(d<0)|(d>1))
        self.metric("BVG-GEO-002","geometry",covered.mean(),low=self.p["min_geometry_fraction"])
        self.require("BVG-GEO-003","normal",covered & (~np.isfinite(n).all(2)|(abs(np.linalg.norm(n[:,:,:3],axis=2)-1)>.002)))
        self.require("BVG-MAT-001","material",covered & ((n[:,:,3]<.044)|(n[:,:,3]>1)))
        with np.errstate(divide="ignore",invalid="ignore"):
            z=c[4,1]/(d-c[4,0])
        self.require("BVG-GEO-004","depth reconstruction",covered & (abs(z-h[:,:,3])>2e-5*np.maximum(1,abs(z))))
        y,x=np.ogrid[:self.h,:self.w]
        ray=c[3,:3]+((x+.5)*c[4,2]*2-1)[...,None]*c[1,:3]+((y+.5)*c[4,3]*2-1)[...,None]*c[2,:3]
        back=covered & (np.sum(-ray*n[:,:,:3],axis=2)<=0)
        self.metric("BVG-GEO-005","normal orientation",back.sum()/max(1,covered.sum()),high=self.p["max_backface_fraction"],mask=back)
        self.require("BVG-HDR-001","opaque HDR",~np.isfinite(h).all(2)|(h[:,:,:3]<0).any(2))
        self.require("BVG-HDR-002","background depth",~covered & (h[:,:,3]!=0))

    def shadows(self):
        v=self.array("visibility.raw","u1",4)
        bad=(v[:,:,0]!=v[:,:,1])|(v[:,:,0]!=v[:,:,2])|(v[:,:,3]!=255)
        self.require("BVG-SHD-001","sun visibility",bad)
        q=v[self.region("floor")][:,:,0]
        self.metric("BVG-SHD-002","sun shadow acne",np.std(q,dtype=np.float64),high=self.p["max_floor_shadow_std"],mask=self.region_mask("floor",q<254))
        self.metric("BVG-SHD-003","sun shadow bias",np.percentile(q,5),low=self.p["min_floor_shadow_p05"],mask=self.region_mask("floor",q<254))
        self.metric("BVG-SHD-007","coherent shadow stripe residual",periodic_residual(q),high=2,mask=self.region_mask("floor",q<254))
        self.metric("BVG-SHD-004","sun shadow coverage",(v[:,:,0]<250).mean(),low=.01)
        su=np.fromfile(self.root/"shadow_uniform.raw","<f4")
        if len(su)!=64 or not np.isfinite(su).all() or su[57] not in (0.,1.):raise ValueError("invalid sun atlas metadata")
        sun_width=4096 if su[57]==1 else 2048
        # Explicit capture layout metadata; legacy evidence retains its original fixed extent.
        point_w,point_h=3120,2080
        with (self.root/"point_raster.csv").open(newline="",encoding="utf-8") as f:
            point_rows=list(csv.DictReader(f))
        if len(point_rows)!=1:raise ValueError("invalid point atlas metadata")
        point_meta=point_rows[0]
        if "area_samples" in point_meta:
            samples=int(point_meta["area_samples"]);tile=int(point_meta["sample_tile_extent"])
            if (samples,tile) not in ((1,260),(4,130),(16,130)):raise ValueError("unsupported point atlas layout")
            if int(point_meta["faces"])!=int(point_meta["lights"])*6*samples:raise ValueError("point atlas sample inventory")
            slot=tile*{1:1,4:2,16:4}[samples];point_w,point_h=slot*12,slot*8
        if int(point_meta["atlas_bytes"])!=point_w*point_h*4:raise ValueError("point atlas byte count")
        for code,name,w,h in [("BVG-SHD-005","shadow_depth.raw",sun_width,2048),("BVG-SHD-006","point_depth.raw",point_w,point_h)]:
            z=self.array(name,"<f4",1,w,h,packed=True)[:,:,0]
            self.require(code,"shadow atlas",~np.isfinite(z)|(z<0)|(z>1))
            self.metric(code+"A","shadow atlas coverage",(z<1).mean(),low=.0001)
            if name=="shadow_depth.raw" and su[57]==1:
                self.metric("BVG-SHD-009","secondary sun page raster coverage",(z[:,2048:]<1).mean(),low=.0001)
        if su[57]==1:
            from verify_bvg_sun_atlas import receiver_positions,inside
            d=self.array("plane2.raw","<f4",1)[:,:,0]
            world=receiver_positions(su[:20].reshape(5,4).astype("f8"),d)
            near=inside(world@su[20:36].reshape(4,4).astype("f8"))
            far=inside(world@su[40:56].reshape(4,4).astype("f8"))
            uncovered=(d<1)&~near&~far
            self.require("BVG-SHD-008","two-page sun receiver coverage",uncovered)
            self.results[-1]["detail"]={"near_pixels":int(((d<1)&near).sum()),"secondary_pixels":int(((d<1)&~near&far).sum()),"scope":"current static fixture final camera; not universal shadow coverage"}


    def illumination(self):
        h=self.array("plane3.raw","<f4",4)
        d=self.array("plane2.raw","<f4",1)[:,:,0]
        l=h[:,:,:3]@LUMA
        dark=(l<.001)&(d<1)
        self.metric("BVG-GI-001","indirect illumination",dark.sum()/max(1,(d<1).sum()),high=self.p["max_dark_fraction"],mask=dark)
        for name in ("left_window","right_window","corner"):
            q=dark[self.region(name)]
            self.metric("BVG-GI-002-"+name,"indirect illumination",q.mean(),high=self.p["max_region_dark_fraction"],mask=self.region_mask(name,q))
        e=self.array("emission.raw","<f2",4).astype("f4")
        self.require("BVG-EMI-001","emission",~np.isfinite(e).all(2)|(e<0).any(2))
        self.require("BVG-EMI-002","emission coverage",(e[:,:,3]>0)!=(d<1))
        visible=np.any(e[:,:,:3]>0,axis=2)
        self.metric("BVG-EMI-003","emission",visible.mean(),low=self.p["min_emission_fraction"],mask=visible)
        leaf=e[:,:,3]>1
        self.metric("BVG-FOL-001","foliage material",leaf.mean(),low=self.p["min_leaf_fraction"],mask=leaf)
        self.metric("BVG-FOL-002","foliage illumination",np.median(l[leaf]) if leaf.any() else 0,low=self.p["min_leaf_luminance"],mask=leaf & (l<self.p["min_leaf_luminance"]))
        g=self.array("glass_hdr.raw","<f4",4)
        for name in ("left_window","right_window"):
            rgb=g[self.region(name)][:,:,:3]
            chroma=(rgb.max(2)-rgb.min(2))/np.maximum(rgb.max(2),.001)
            self.metric("BVG-ATM-001-"+name,"atmospheric color",np.median(chroma),low=self.p["min_window_chroma"],mask=self.region_mask(name,chroma<self.p["min_window_chroma"]))
        # Author-selected visual targets, not universal physical laws.
        for code,bright,dark_name,limit in [("BVG-LIT-001","ceiling_hot","ceiling_dark","max_ceiling_ratio"),("BVG-LIT-002","wall_lit","corner","max_wall_ratio")]:
            ratio=np.median(l[self.region(bright)])/max(1e-6,np.median(l[self.region(dark_name)]))
            self.metric(code,"lighting balance",ratio,high=self.p[limit],kind="visual_target",mask=self.region_mask(bright)|self.region_mask(dark_name))

    def glass(self):
        a=self.array("plane3.raw","<f4",4)
        g=self.array("glass_hdr.raw","<f4",4)
        t=self.array("glass_tint.raw","<f2",4).astype("f4")
        n=self.array("glass_normal.raw","<f2",4).astype("f4")
        d=self.array("glass_depth.raw","<f4",1)[:,:,0]
        c=self.camera()
        self.require("BVG-GLS-001","glass HDR",~np.isfinite(g).all(2)|(g<0).any(2)|(g[:,:,3]!=a[:,:,3]))
        self.require("BVG-GLS-002","glass depth",~np.isfinite(d)|(d<0)|(d>1))
        coverage=d<1
        with np.errstate(divide="ignore",invalid="ignore"):
            z=c[4,1]/(d-c[4,0])
        visible=coverage&((a[:,:,3]<=0)|(z<a[:,:,3]-.0005))
        ambiguous=coverage&(np.abs(z-a[:,:,3]+.0005)<.0005)
        changed=(g[:,:,:3]!=a[:,:,:3]).any(2)
        self.require("BVG-GLS-003","glass depth rejection",changed&~visible&~ambiguous)
        self.require("BVG-GLS-004","glass normals",coverage & (~np.isfinite(n).all(2)|(abs(np.linalg.norm(n[:,:,:3],axis=2)-1)>.002)))
        self.require("BVG-GLS-005","glass optical parameters",coverage & (~np.isfinite(t).all(2)|(t<0).any(2)|(t>1).any(2)))
        self.metric("BVG-GLS-006","glass coverage",visible.mean(),low=self.p["min_glass_fraction"],mask=visible)
        self.metric("BVG-GLS-007","glass composite",(changed&visible).sum()/max(1,visible.sum()),low=.95,mask=visible&~changed)
        trans=a[:,:,:3]*(1-t[:,:,3:4]*(1-t[:,:,:3]))
        reflection=(abs(g[:,:,:3]-trans)>2e-6*np.maximum(.1,a[:,:,:3])).any(2)&visible
        self.metric("BVG-GLS-008","reflection contribution",reflection.sum()/max(1,visible.sum()),low=self.p["min_reflection_fraction"],mask=visible&~reflection)
        m=self.array("planar.raw","<f4",4,self.w//2,self.h//2)
        self.require("BVG-REF-001","planar reflection",~np.isfinite(m).all(2)|(m<0).any(2))
        bg=m[:,:,3]<=0
        black=bg&(m[:,:,:3]@LUMA<.001)
        self.metric("BVG-REF-002","missing reflected sky",black.sum()/max(1,bg.sum()),high=self.p["max_black_reflection_background"],kind="visual_target",mask=black)

    def planar_oracle(self):
        # Independent double-precision thin dielectric and bilinear sampler.
        # Only selected planar panes are certified; SSR is not covered.
        a=self.array("plane3.raw","<f4",4)
        g=self.array("glass_hdr.raw","<f4",4)
        t=self.array("glass_tint.raw","<f2",4).astype("f8")
        n=self.array("glass_normal.raw","<f2",4).astype("f8")
        d=self.array("glass_depth.raw","<f4",1)[:,:,0]
        m=self.array("planar.raw","<f4",4,self.w//2,self.h//2).astype("f8")
        c=self.camera().astype("f8")
        with np.errstate(divide="ignore",invalid="ignore"):
            z=c[4,1]/(d-c[4,0])
        yy,xx=np.nonzero((d<1)&((a[:,:,3]<=0)|(z<a[:,:,3]-.001)))
        ray=c[3,:3]+((xx+.5)*c[4,2]*2-1)[:,None]*c[1,:3]+((yy+.5)*c[4,3]*2-1)[:,None]*c[2,:3]
        pos=c[0,:3]+ray*z[yy,xx,None]
        normal=n[yy,xx,:3]
        norm=np.linalg.norm(normal,axis=1)
        normal=normal/np.maximum(norm[:,None],1e-20)
        select=(abs(pos[:,0]-c[39,0])<.014)&(abs(normal[:,0])>.991)&(norm>.9)
        yy,xx,ray,normal=yy[select],xx[select],ray[select],normal[select]
        self.metric("BVG-OPT-001","planar oracle coverage",len(xx)/(self.w*self.h),low=.015)
        if not len(xx): return
        v=-ray/np.linalg.norm(ray,axis=1,keepdims=True)
        cosine=np.clip(abs(np.sum(v*normal,axis=1)),0,1)
        ct=np.sqrt(1-(1-cosine*cosine)/2.25)
        f=.5*((cosine-1.5*ct)**2/(cosine+1.5*ct)**2+(1.5*cosine-ct)**2/(1.5*cosine+ct)**2)
        f=2*f/(1+f)
        uv=np.column_stack((1-(xx+.5)/self.w,(yy+.5)/self.h))
        mh,mw=m.shape[:2]
        size=np.array([mw,mh])
        def sample(uv):
            p=np.clip(uv*size-.5,0,size-1)
            lo=np.floor(p).astype(int); hi=np.minimum(lo+1,size-1); q=p-lo
            return ((m[lo[:,1],lo[:,0]]*(1-q[:,0,None])+m[lo[:,1],hi[:,0]]*q[:,0,None])*(1-q[:,1,None])+
                    (m[hi[:,1],lo[:,0]]*(1-q[:,0,None])+m[hi[:,1],hi[:,0]]*q[:,0,None])*q[:,1,None])
        # Fixed conservative subtexel uncertainty envelope (1/16 texel).
        # A depth-gated tap can change discontinuously at a comparison edge.
        # Evaluate bounds at the corners AND texel center breakpoints (the
        # bilinear function is piecewise affine in each axis).
        def depth_interval(coords):
            q=np.clip(coords*size-.5,0,size-1)
            lo=np.clip(q-1/16,0,size-1); hi=np.clip(q+1/16,0,size-1)
            mid=np.clip(np.rint(q),lo,hi)
            values=np.stack([sample((np.column_stack((x,y))+.5)/size)[:,3]
                             for x in (lo[:,0],mid[:,0],hi[:,0])
                             for y in (lo[:,1],mid[:,1],hi[:,1])],axis=1)
            return values.min(1),values.max(1)
        center=sample(uv)
        center_lo,center_hi=depth_interval(uv)
        accum=center[:,:3].copy(); weight=np.ones(len(xx))
        ambiguous=(center_lo<=0)&(center_hi>0)
        for direction in ((1,0),(-1,0),(0,1),(0,-1)):
            coords=uv+np.array(direction)*(0.5+3*n[yy,xx,3,None])/size
            tap=sample(coords)
            tap_lo,tap_hi=depth_interval(coords)
            limit=np.maximum(.12,center[:,3]*.04)
            delta=abs(tap[:,3]-center[:,3])
            use=(tap[:,3]>0)&(delta<limit)
            # Distance between two intervals, and maximum separation.
            delta_lo=np.maximum(0,np.maximum(tap_lo-center_hi,center_lo-tap_hi))
            delta_hi=np.maximum(abs(tap_lo-center_hi),abs(tap_hi-center_lo))
            uncertain=(delta_lo<=np.maximum(.12,center_hi*.04)+2e-4)&(delta_hi>=np.maximum(.12,center_lo*.04)-2e-4)
            ambiguous|=(center_hi>0)&(tap_hi>0)&(uncertain|((tap_lo<=0)&(tap_hi>0)))
            accum+=tap[:,:3]*use[:,None];weight+=use
        trans=a[yy,xx,:3]*(1-t[yy,xx,3,None]*(1-t[yy,xx,:3]))
        reflected=np.where(center[:,3,None]>0,accum/weight[:,None],center[:,:3] if c[46,3]>.5 else trans)
        expected=trans*(1-f[:,None])+reflected*f[:,None]
        err=np.max(abs(g[yy,xx,:3]-expected)/np.maximum(.1,abs(expected)),axis=1)
        good=~ambiguous
        self.metric("BVG-OPT-002","unambiguous planar fraction",good.mean(),low=.50)
        self.results[-1]["sample_count"]=int(good.sum())
        self.results[-1]["excluded_count"]=int(ambiguous.sum())
        if not good.any(): return
        bad=(err>.003)&good
        mask=np.zeros((self.h,self.w),bool);mask[yy[bad],xx[bad]]=True
        self.require("BVG-OPT-003","dielectric Fresnel and reflection sampling",mask)
        self.results[-1]["sample_count"]=int(good.sum())
        self.results[-1]["p999_scaled_error"]=float(np.percentile(err[good],99.9))
        self.results[-1]["max_scaled_error"]=float(np.max(err[good]))
        self.results[-1]["worst_samples"]=[{"x":int(xx[i]),"y":int(yy[i]),"relative":float(err[i]),"expected":expected[i].tolist(),"actual":g[yy[i],xx[i],:3].tolist()} for i in np.argsort(err*good)[-5:][::-1]]

    def display(self):
        d=self.array("display.raw","u1",4)
        self.require("BVG-DSP-001","display alpha",d[:,:,3]!=255)
        self.metric("BVG-DSP-002","display clipping",(d[:,:,:3].min(2)>=250).mean(),high=self.p["max_white_fraction"],kind="visual_target")
        self.metric("BVG-DSP-003","display dynamic range",np.percentile(d[:,:,:3],95)-np.percentile(d[:,:,:3],5),low=60)

    def timing(self):
        passes={"timing.csv":["geometry_ns","resolve_ns"],"glass.csv":["raster_ns","resolve_ns","planar_ns"],"display.csv":["filmic_ns"],"visibility.csv":["visibility_ns"],"emission.csv":["raster_ns"],"axis.csv":["assign_ns"]}
        if (self.root/"queue_timing.csv").is_file():passes["queue_timing.csv"]=["queue_ns"]
        total=0.
        frame_sums=None
        per_pass={}
        aligned={}
        for file,cols in passes.items():
            with (self.root/file).open(newline="") as f: rows=list(csv.DictReader(f))
            if len(rows)!=80 or [int(r["frame"]) for r in rows]!=list(range(80)):
                raise ValueError(file+": missing/nonsequential frames")
            if file=="emission.csv":
                modes={r.get("mode","separate") for r in rows}
                if modes=={"fused"}:
                    if any(int(r["raster_ns"])!=0 for r in rows):raise ValueError("fused emission must be included in geometry timing")
                    per_pass["emission.csv:raster_ns"]={"included_in":"timing.csv:geometry_ns"}
                    continue
                if modes!={"separate"}:raise ValueError("invalid emission timing mode")
            for col in cols:
                vals=[int(r[col])/1e6 for r in rows[24:-8]]
                if min(vals)<=0: raise ValueError(file+": missing/nonpositive required pass timing")
                total+=statistics.median(vals)
                v=np.asarray(vals)
                aligned[file+":"+col]=v
                frame_sums=v.copy() if frame_sums is None else frame_sums+v
                per_pass[file+":"+col]={"median_ms":float(np.median(v)),"p99_ms":float(np.percentile(v,99))}
        self.metric("BVG-PERF-001","sum of median GPU pass durations",total,high=self.p["frame_budget_ms"],kind="performance")

        m=pacing_metrics(frame_sums)
        self.metric("BVG-PERF-002","GPU summed-pass p99",m["p99_ms"],high=self.p["frame_budget_ms"]*1.25,kind="performance")
        self.results[-1]["detail"]=m
        self.results[-1]["per_pass"]=per_pass
        self.results[-1]["forensics"]=pacing_forensics(aligned)
        # Transfer overhead is evidence, not a way to filter bad rendering samples.
        if (self.root/"readback.csv").is_file():
            with (self.root/"readback.csv").open(newline="") as f: transfer=list(csv.DictReader(f))
            if len(transfer)!=80 or [int(r["frame"]) for r in transfer]!=list(range(80)):
                raise ValueError("incomplete readback telemetry")
            rows=[]
            for r in transfer:
                mode=r["mode"];size=int(r["copy_bytes"]);gpu=int(r["gpu_ns"]);wait=int(r["submit_wait_cpu_ns"])
                if mode not in ("none","full","motion","temporal") or min(size,gpu)<0 or wait<=0 or (mode=="none")!=(size==0) or (size==0)!=(gpu==0):
                    raise ValueError("invalid readback telemetry")
                rows.append({"frame":int(r["frame"]),"mode":mode,"bytes":size,"gpu_ms":gpu/1e6,"submit_wait_cpu_ms":wait/1e6})
            if rows[-1]["mode"]!="full":raise ValueError("missing final full readback")
            self.results[-1]["readback_diagnostics"]={"total_copy_bytes":sum(r["bytes"] for r in rows),"measured_copy_bytes":sum(r["bytes"] for r in rows[24:72]),"frames":rows,
                "scope":"texture copy pass and synchronous submit/wait; not end-to-end frame time"}

        if (self.root/"host_capture.csv").is_file():
            from visual_guardian_advanced import host_capture_diagnostics
            self.results[-1]["host_capture_diagnostics"]=host_capture_diagnostics(self.root)
        elif (self.root/"host_flush.csv").exists():
            raise ValueError("missing host capture telemetry")
        self.metric("BVG-PERF-003","GPU pacing p99/median",m["p99_over_median"],high=1.5,kind="performance")
        with (self.root/"resources.csv").open(newline="") as f: rows=list(csv.DictReader(f))
        alloc=[int(r["axis_allocations"]) for r in rows]
        if len(alloc)<80: raise ValueError("incomplete allocation counters")
        self.metric("BVG-RES-001","cluster allocation growth after warmup",max(alloc[24:])-alloc[24],high=0,kind="performance")

    def compare(self, reference):
        ref=Guardian(reference,self.p,self.w,self.h)
        if not np.array_equal(self.camera(),ref.camera()): raise ValueError("reference camera differs")
        for code,name,dt in [("BVG-REG-001","plane0.raw","u1"),("BVG-REG-002","plane1.raw","<f2"),("BVG-REG-003","plane2.raw","<f4")]:
            channels=1 if name=="plane2.raw" else 4
            x=self.array(name,dt,channels); y=ref.array(name,dt,channels)
            self.require(code,"matched fixture regression",(x!=y).any(2))
        x=self.array("display.raw","u1",4)[:,:,:3].astype("f4")
        y=ref.array("display.raw","u1",4)[:,:,:3].astype("f4")
        err=abs(x-y).max(2)
        self.metric("BVG-REG-004","matched display regression",(err>8).mean(),high=.001,mask=err>8)

    def run(self,reference=None,temporal=False,cross_resolution=None,motion=False,lighting_control=None):
        for name in ("geometry","shadows","illumination","glass","planar_oracle","display","timing") + (("compare",) if reference else ()):
            try:
                getattr(self,name)(reference) if name=="compare" else getattr(self,name)()
            except (OSError,ValueError,KeyError,IndexError,TypeError) as e:
                self.add("BVG-INPUT-"+name.upper(),name,False,str(e),"complete valid required buffers")
        try:
            from bvg_lighting import lighting_group
            lighting_group(self,lighting_control)
        except (OSError,ValueError,KeyError,IndexError,TypeError,ImportError) as e:
            self.add("BVG-INPUT-LIGHTING","lighting forensics",False,str(e),"complete valid required buffers")
        for name,fn,enabled in (("TEMPORAL",lambda:temporal_group(self),temporal),("SCALE",lambda:scale_group(self,cross_resolution),cross_resolution is not None),("MOTION",lambda:motion_group(self),motion)):
            if enabled:
                try: fn()
                except (OSError,ValueError,KeyError,IndexError,TypeError) as e:
                    self.add("BVG-INPUT-"+name,name,False,str(e),"complete valid required buffers")
        return self.results


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("capture",type=Path)
    p.add_argument("--resolution",choices=["720p","1080p"],required=True)
    p.add_argument("--profile",type=Path,default=PROFILE)
    p.add_argument("--reference",type=Path)
    p.add_argument("--temporal",action="store_true")
    p.add_argument("--motion",action="store_true")
    p.add_argument("--cross-resolution",type=Path)
    p.add_argument("--lighting-control",type=Path,help="matched GI-zero capture for lighting attribution")
    p.add_argument("--previous-report",type=Path)
    p.add_argument("--output",type=Path,required=True)
    args=parse_cli(p,"BVG-check")
    log=get_logger("BVG-check")
    args.output.mkdir(parents=True,exist_ok=False)
    profile=json.loads(args.profile.read_text(encoding="utf-8-sig"))
    w,h=(1280,720) if args.resolution=="720p" else (1920,1080)
    guardian=Guardian(args.capture,profile,w,h,args.output)
    results=guardian.run(args.reference,args.temporal,args.cross_resolution,args.motion,args.lighting_control)
    failures=[x for x in results if x["status"]=="FAIL"]
    report=dict(schema=2,profile=profile["id"],capture=str(args.capture),resolution=args.resolution,
                reference=str(args.reference) if args.reference else None,passed=len(results)-len(failures),failed=len(failures),
                status="FAIL" if failures else "PASS",checks=results)
    report["coverage"]={"temporal_requested":args.temporal,"motion_requested":args.motion,"cross_resolution_requested":args.cross_resolution is not None,"reference_requested":args.reference is not None,"lighting_forensics":True,"lighting_control":str(args.lighting_control) if args.lighting_control else None}
    report["evidence_sha256"]={"profile":digest(args.profile),"checker":digest(Path(__file__)),
        "advanced":digest(Path(__file__).with_name("visual_guardian_advanced.py")),
        "lighting":digest(Path(__file__).with_name("bvg_lighting.py")),
        "motion":digest(Path(__file__).with_name("bvg_native_motion.py")),
        "buffers":{name:digest(args.capture/name) for name in sorted({k[0] for k in guardian.cache})}}
    for name in ("camera.raw","light_records.raw","shadow_uniform.raw"):
        if (args.capture/name).is_file():report["evidence_sha256"]["buffers"][name]=digest(args.capture/name)
    report["evidence_sha256"]["diagnostic_masks"]={row["diagnostic_mask"]:digest(args.output/row["diagnostic_mask"]) for row in results if "diagnostic_mask" in row}
    report["evidence_sha256"]["shadow_geometry_checker"]=digest(Path(__file__).with_name("bvg_shadow_geometry.py"))
    if args.lighting_control:
        control_files=("camera.raw","plane0.raw","plane1.raw","plane2.raw","plane3.raw","visibility.raw","emission.raw","light_records.raw","shadow_depth.raw","point_depth.raw","shadow_uniform.raw")
        report["evidence_sha256"]["lighting_control_buffers"]={name:digest(args.lighting_control/name) for name in control_files if (args.lighting_control/name).is_file()}
    if args.previous_report:
        report["ledger"]=ledger(report,json.loads(args.previous_report.read_text(encoding="utf-8")))
    (args.output/"report.json").write_text(json.dumps(report,indent=2,allow_nan=False),encoding="utf-8")
    write_report(args.output,report)
    for x in failures:
        log.error("%s %s %s required %s",x["id"],x["stage"],x["measured"],x["requirement"])
    print(f"BVG {report['status']}: {report['passed']} passed, {report['failed']} failed")
    return int(bool(failures))

if __name__=="__main__":
    try:
        sys.exit(main())
    except (OSError,ValueError,TypeError,KeyError) as exc:
        report_error("BVG-check","incomplete",exc)
        sys.exit(2)
