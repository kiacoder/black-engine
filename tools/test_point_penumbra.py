"""Numerical contracts for the optional point-shadow penumbra approximation."""
import unittest
import numpy as np
class PenumbraTests(unittest.TestCase):
    def test_depth_roundtrip(self):
        for near,far in ((.05,10.),(.1,50.),(.5,100.)):
            z=np.geomspace(near,far,1000);a=far/(far-near)
            depth=a*(1-near/z)
            np.testing.assert_allclose(near/(1-depth/a),z,rtol=1e-10)
    def test_contact_hardening_and_bound(self):
        z=np.linspace(.5,20,1000);blocker=.5
        p=np.clip(.03*(z-blocker)/blocker*512/(2*z),0,3)
        self.assertEqual(p[0],0);self.assertTrue(np.all(np.diff(p)>=-1e-12));self.assertLessEqual(p.max(),3)
    def test_filter_atlas_bounds(self):
        rng=np.random.default_rng(42)
        for tile in (32,64,256,512,1024):
            center=rng.uniform(4,tile-5,(1000,2));radius=rng.uniform(.75,3,(1000,1))
            for x in (-1,0,1):
                for y in (-1,0,1):
                    lo=np.floor(center+np.array([x,y])*radius)
                    self.assertTrue(np.all(lo>=0) and np.all(lo+1<tile))
    def test_normalized_constant_visibility(self):
        for f in (0.,.1,.5,.9,1.):
            for value in (0.,1.):
                total=0.;summed=0.
                for j in (-1,0,1):
                    for i in (-1,0,1):
                        kernel=(2-abs(i))*(2-abs(j))
                        for y in (0,1):
                            for x in (0,1):
                                w=(f if x else 1-f)*(f if y else 1-f)*kernel
                                total+=w;summed+=w*value
                self.assertAlmostEqual(summed/total,value)
if __name__=="__main__":unittest.main()
