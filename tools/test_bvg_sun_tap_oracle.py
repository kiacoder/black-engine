import unittest
from pathlib import Path
import numpy as np
from bvg_sun_tap_oracle import barycentric_depth,projected_nearest,tent_taps,classify,connected_patch,patch_depth,report_passed


class SyntheticScene:
    def __init__(self):
        p=np.array([[-.8,-.8,.6],[.8,-.8,.6],[0,.8,.6],[-.2,-.2,.3],[.2,-.2,.3],[0,.2,.3]])
        idx=np.array([[0,1,2],[3,4,5]])
        path=Path("fixture")
        self.items=[(1,"fixture",path,np.zeros(3),1,p.min(0),p.max(0))]
        self.cache={path:(p,idx,{},p.min(0),p.max(0))}


class SunTapTests(unittest.TestCase):
    def test_projected_nearest(self):
        z,h=projected_nearest(SyntheticScene(),np.eye(4),[[0,0],[.4,-.4],[.9,.9]])
        np.testing.assert_allclose(z,[.3,.6,1])
        self.assertEqual([x["triangle"] if x else None for x in h],[1,0,None])

    def test_receiver_classification(self):
        t=np.array([[0,0,.4],[1,0,.5],[0,1,.6]])
        r=barycentric_depth(t,[.2,.3])
        self.assertAlmostEqual(r[0],.48)
        self.assertEqual(classify(r,.48,10),"clear")
        self.assertEqual(classify(r,.4,10),"blocked")
        self.assertEqual(classify(r,.6,10),"inconsistent")
        self.assertEqual(classify(barycentric_depth(t,[.8,.8]),.4,10),"outside_or_edge")
        self.assertIsNone(barycentric_depth(t[[0,0,1]],[0,0]))

    def test_patch_connectivity_and_crease(self):
        pos=np.array([[0,0,0],[1,0,0],[0,1,0],[1,1,0],[2,1,.5],
                      [0,0,0],[1,0,0],[0,1,0]],dtype=float)
        idx=np.array([[0,1,2],[1,3,2],[1,4,3],[5,6,7]])
        self.assertEqual(connected_patch(pos,idx,0,np.arange(4)),[0,1])
        self.assertEqual(connected_patch(pos,idx,0,np.arange(4),max_hops=0),[0])
        k,r=patch_depth({0:pos[idx[0]],1:pos[idx[1]]},[.8,.8])
        self.assertEqual(r,1)
        self.assertIsNotNone(k)
        self.assertEqual(patch_depth({0:pos[idx[0]],3:pos[idx[3]]},[.2,.2]),(None,None))

    def test_fail_closed_gate(self):
        r={"atlas_comparisons":10,"atlas_errors_over_2cm":0,"sampled_pixels":1,
           "unclassified_pixels":0,"weight_by_class":{"inconsistent":0},
           "outside_interval_pixels":[1,0]}
        self.assertTrue(report_passed(r))
        for key,value in (("atlas_comparisons",0),("atlas_errors_over_2cm",1),
                          ("sampled_pixels",0),("unclassified_pixels",1),
                          ("outside_interval_pixels",[0,1]),
                          ("weight_by_class",{"inconsistent":.1})):
            self.assertFalse(report_passed(dict(r,**{key:value})))

    def test_tent_mass(self):
        for q in ([0,0,.5],[.123,-.456,.8],[-.999,.999,.1]):
            self.assertAlmostEqual(sum(w for _,w in tent_taps(q)),1)


if __name__=="__main__":unittest.main()
