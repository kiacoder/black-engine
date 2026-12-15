"""Independent seeded lighting defect injections and negative controls."""
import unittest
from pathlib import Path
import numpy as np
from bvg_lighting import analyze,components

def fixture():
    h,w=144,256
    y,x=np.mgrid[:h,:w]
    base=np.ones((h,w,4),np.float32)*.5;base[:,:,3]=0
    n=np.zeros_like(base);n[:,:,1]=1;n[:,:,3]=.7
    depth=(.8+x*.0001+y*.0002).astype("f4")
    sun=np.ones((h,w),"f4")
    emission=np.zeros((h,w,3),"f4")
    hdr=base[:,:,:3]*(.4+.0002*x[:,:,None])
    return hdr.astype("f4"),base,n,depth,sun,emission

def masks(args,**kw):
    scores,coverage=analyze(*args,**kw)
    return {k:components(v,6)[0] for k,v in scores.items()},coverage

class Lighting(unittest.TestCase):
    def test_smooth_negative_control(self):
        m,c=masks(fixture())
        self.assertGreater(c["tested_pixels"],30000)
        self.assertFalse(any(v.any() for v in m.values()))
    def test_material_and_silhouette_controls(self):
        a,b,n,d,s,e=fixture()
        b[:,100:,:3]=.8;a[:,100:]=b[:,100:,:3]*.5
        a[:,:100]=b[:,:100,:3]*.5
        d[:,180:]+=.08;n[:,180:,1]=0;n[:,180:,2]=1
        a[:,180:]*=.2
        m,_=masks((a,b,n,d,s,e))
        self.assertFalse(m["BVG-LFX-003"].any())
    def test_expected_sun_boundary(self):
        a,b,n,d,s,e=fixture();s[:,128:]=0;a[:,128:]*=.25
        m,_=masks((a,b,n,d,s,e))
        self.assertFalse(m["BVG-LFX-003"].any())
        self.assertFalse(m["BVG-LFX-001"].any())
    def test_bright_wedge_and_dark_stripe(self):
        a,b,n,d,s,e=fixture();y,x=np.mgrid[:144,:256]
        wedge=(y>40)&(y<120)&(abs(x-80)<(y-40)*.07+1)
        a[wedge]*=2.2;a[40:120,160:163]*=.25
        m,_=masks((a,b,n,d,s,e))
        self.assertGreater(np.count_nonzero(m["BVG-LFX-001"]&wedge),40)
        self.assertGreater(m["BVG-LFX-002"][40:120,160:163].sum(),40)
        self.assertTrue(m["BVG-LFX-003"].any())
    def test_chromatic_discontinuity(self):
        a,b,n,d,s,e=fixture();a[30:100,100:160]*=[2.5,.9,.4]
        m,_=masks((a,b,n,d,s,e))
        self.assertGreater(m["BVG-LFX-004"][25:105,95:165].sum(),10)
    def test_periodic_acne(self):
        a,b,n,d,s,e=fixture();a[30:100,60:140:2]*=.5
        m,_=masks((a,b,n,d,s,e))
        self.assertGreater(m["BVG-LFX-005"][35:95,65:135].sum(),100)
    def test_contact_inversion(self):
        a,b,n,d,s,e=fixture()
        d[20:70,80:140]-=.09;n[20:70,80:140,1]=0;n[20:70,80:140,2]=1
        a[70:71,80:140]*=2
        m,_=masks((a,b,n,d,s,e))
        self.assertGreater(m["BVG-LFX-006"][70:71,80:140].sum(),20)
    def test_spike_and_underlighting(self):
        a,b,n,d,s,e=fixture()
        a[25:100,80]*=5;a[25:100,150]*=.01
        m,_=masks((a,b,n,d,s,e))
        self.assertGreater(m["BVG-LFX-007"][25:100,80].sum(),50)
        self.assertGreater(m["BVG-LFX-008"][25:100,150].sum(),50)
    def test_control_attribution_and_negative_energy(self):
        a,b,n,d,s,e=fixture()
        direct=a*.4;a[:,120:]*=2
        direct[10,10]=a[10,10]*2
        scores,_=analyze(a,b,n,d,s,e,direct=direct)
        self.assertTrue(scores["BVG-LFX-009"][10,10]>0)
        self.assertGreater(scores["BVG-LFX-010"][:,118:122].sum(),10)
        self.assertEqual(scores["BVG-LFX-011"][:,118:122].sum(),0)
        self.assertTrue(components(scores["BVG-LFX-009"],1)[0][10,10])
        leaf=np.zeros(d.shape,bool);leaf[10,10]=True
        scores,_=analyze(a,b,n,d,s,e,direct=direct,leaf=leaf)
        self.assertEqual(scores["BVG-LFX-009"][10,10],0)
    def test_point_texel_geometry(self):
        from bvg_shadow_geometry import texel_ray,taps,triangle_hit,box_hits,classify_depth
        for face in range(6):
            for xy in ((12,13),(130,130),(240,230)):
                q=texel_ray(face,xy)
                f,ts=taps(q*3)
                self.assertEqual(f,face)
                self.assertAlmostEqual(sum(weight for p,weight in ts if p==xy),1.,places=10)
        tri=np.array([[[-1,-1,2],[1,-1,2],[0,1,2]]],dtype="f8")
        o=np.zeros(3);d=np.array([0.,0.,1.])
        self.assertTrue(box_hits(tri.min((0,1)),tri.max((0,1)),o,d,.1,4))
        hit=triangle_hit(tri,o,d,.1,4)
        self.assertAlmostEqual(hit[0],2);self.assertGreater(hit[2],.1)
        hit_record={"barycentric_margin":hit[2]}
        self.assertEqual(classify_depth(2,2,hit_record),"match")
        self.assertEqual(classify_depth(3,2,hit_record),"potential_missing_caster")
        self.assertEqual(classify_depth(1,2,hit_record),"potential_unexpected_depth")
        self.assertEqual(classify_depth(3,2,{"barycentric_margin":0}),"edge_ambiguous")
        self.assertIsNone(triangle_hit(tri,o,d,.1,1.9))
        self.assertFalse(box_hits(tri.min((0,1)),tri.max((0,1)),np.array([2.,0,0]),d,.1,4))

    def test_invalid_input_and_components(self):
        a,b,n,d,s,e=fixture();a[0,0]=np.nan
        with self.assertRaises(ValueError):analyze(a,b,n,d,s,e)
        x=np.zeros((32,32),"f4");x[10:12,10:14]=1;x[28,28]=10
        m,r,count=components(x,6)
        self.assertEqual((m.sum(),count,r[0]["bbox_xyxy"]),(8,1,[10,10,14,12]))
def verify_known_report(path):
    # These are retrospective positive-control ROIs ONLY; the detector
    # never reads them. They prevent losing the user-reported artifacts.
    import json
    from PIL import Image
    from visual_guardian_report import digest
    path=Path(path);r=json.loads(path.read_text(encoding="utf-8"))
    if r["profile"]!="station04-v63-main-room-v1":raise ValueError("wrong fixture for known-artifact replay")
    w,h=(1280,720) if r["resolution"]=="720p" else (1920,1080)
    boxes={"vent_ceiling":(.18,0,.60,.23),"cart_wheel_streak":(.397,.662,.435,.80),
           "left_wheel":(.33,.66,.385,.74),"orange_case":(.32,.54,.36,.62)}
    result={}
    for name,b in boxes.items():
        x0,y0,x1,y1=b;sl=np.s_[int(y0*h):int(y1*h),int(x0*w):int(x1*w)]
        result[name]={}
        for code in ("BVG-LFX-001","BVG-LFX-002","BVG-LFX-003"):
            f=path.parent/(code+".png")
            expected=r["evidence_sha256"].get("diagnostic_masks",{}).get(f.name)
            if expected and digest(f)!=expected:raise ValueError("changed mask "+f.name)
            with Image.open(f) as im:mask=np.asarray(im.convert("L"))>0
            if mask.shape!=(h,w):raise ValueError("unexpected mask shape")
            result[name][code]=int(mask[sl].sum())
        if not result[name]["BVG-LFX-003"]:raise AssertionError("missed lighting boundary: "+name)
    if not result["vent_ceiling"]["BVG-LFX-001"] or not result["cart_wheel_streak"]["BVG-LFX-001"]:
        raise AssertionError("missed bright wedge")
    return result

if __name__=="__main__":
    import argparse,json
    from pathlib import Path
    p=argparse.ArgumentParser();p.add_argument("--known-report",type=Path,action="append",default=[])
    args=p.parse_args()
    for path in args.known_report:print("Known-artifact replay",path,json.dumps(verify_known_report(path)))
    unittest.main(argv=[__file__])
