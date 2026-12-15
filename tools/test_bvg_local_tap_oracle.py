import unittest
import numpy as np
from bvg_local_tap_oracle import tap_replay,local_class,select_pairs
from bvg_shadow_geometry import taps,texel_ray

class LocalTapTests(unittest.TestCase):
    def test_constant_plane_clear(self):
        q=np.array([0.,-4.,0.]);n=np.array([0.,1.,0.])
        face,coords=taps(q,130);A=6/5.9
        stored=A*(1-.1/4)
        for xy,w in coords:
            self.assertTrue(tap_replay(q,n,6,face,xy,stored))
            self.assertTrue(tap_replay(q,n,6,face,xy,stored,True))
            self.assertTrue(tap_replay(q,n,6,face,xy,stored,'cap'))

    def test_legacy_bias_masks_close_blocker(self):
        q=np.array([0.,-4.,0.]);n=np.array([0.,1.,0.])
        face,coords=taps(q,130);A=6/5.9
        stored=A*(1-.1/3.96)
        for xy,w in coords:
            self.assertTrue(tap_replay(q,n,6,face,xy,stored))
            self.assertFalse(tap_replay(q,n,6,face,xy,stored,True))
            self.assertFalse(tap_replay(q,n,6,face,xy,stored,'cap'))
            self.assertTrue(tap_replay(q,np.zeros(3),6,face,xy,stored,'cap'))

    def test_source_geometry_classification(self):
        hit={"instance":2,"triangle":8,"barycentric_margin":.1}
        self.assertEqual(local_class(4,4,hit,2,8,4),"clear")
        self.assertEqual(local_class(4,3.96,hit,2,9,3.96),"blocked")
        self.assertEqual(local_class(4,4,hit,3,8,4),"unresolved")
        self.assertEqual(local_class(4,4,hit,2,8,3.9),"atlas_mismatch")
        self.assertEqual(local_class(None,4,hit,2,8,4),"unresolved")

    def test_deterministic_selection(self):
        r={"rows":[{"pixel":[1,1],"class":"direct_dominated","delta_proxy":1},
                   {"pixel":[2,1],"class":"direct_dominated","delta_proxy":2},
                   {"pixel":[500,500],"class":"gi_dominated","delta_proxy":9}]}
        self.assertEqual(select_pairs(r,2)[0]["pixel"],[2,1])
        self.assertEqual(len(select_pairs(r,2)),1)

if __name__=="__main__":unittest.main()
