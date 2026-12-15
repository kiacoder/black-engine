import unittest
import numpy as np
from bvg_pack_fallback_refinement import child_bounds
from bvg_fallback_refinement_oracle import ray_hits

class FallbackTests(unittest.TestCase):
    def test_child_bounds_cover_biased_domain(self):
        sub=np.array([8,8,8]);o=np.array([1.,2.,3.]);s=np.array([2.,1.,.5])
        for ray in (0,7,8*511+7,8*73+3):
            cell=ray//8;xyz=np.array([cell%8,(cell//8)%8,cell//64])
            for child in range(8):
                lo,hi,q=child_bounds(ray,child,sub,o,s,.002)
                fine=xyz*2+((child>>np.arange(3))&1)
                raw_lo=o+s*fine/16;raw_hi=o+s*(fine+1)/16
                np.testing.assert_array_less(lo,raw_lo-.002)
                np.testing.assert_array_less(raw_hi+.002,hi)
                np.testing.assert_allclose(q,o+s*(xyz//8+((ray%8>>np.arange(3))&1)))
    def test_visibility_oracle(self):
        t=np.array([[[0.,0.,0.],[1,0,0],[0,1,0]]])
        a=np.array([[.2,.2,-1],[1,1,-1],[.2,.2,2]])
        q=np.array([.2,.2,1.])
        # First segment hits; second intersects outside; third ends above.
        np.testing.assert_array_equal(ray_hits(t,a,q),[True,False,False])
        np.testing.assert_array_equal(ray_hits(t[:0],a,q),[False,False,False])
if __name__=="__main__":unittest.main()
