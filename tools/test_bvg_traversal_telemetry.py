import unittest
import numpy as np
from bvg_traversal_telemetry import decode,imbalance
from bvg_pack_sentinel_cache import domain

class TraversalTests(unittest.TestCase):
    def test_exact_counter_decode(self):
        a=np.zeros((4,8,4),"f4");a[0,0]=[120,42,18,5+(2<<4)+(1<<8)+(2<<12)+(2<<16)+(4<<20)]
        t=decode(a)
        self.assertEqual(t["full"][0,0],120);self.assertEqual(t["exhausted"][0,0],1);self.assertEqual(t["path"][0,0],4)
        for k,value in ((0,8193),(1,-1),(2,.5),(3,2**24)):
            b=a.copy();b[0,0,k]=value
            with self.assertRaises(ValueError):decode(b)
    def test_inconsistent_counts(self):
        a=np.zeros((2,2,4),"f4");a[0,0]=[1,0,0,4<<20]
        with self.assertRaises(ValueError):decode(a)
    def test_spatial_imbalance(self):
        a=np.ones((4,8),"u4")
        self.assertEqual(imbalance(a)["8x4"]["proxy_utilization"],1)
        a[:]=0;a[0,0]=10
        self.assertEqual(imbalance(a)["8x4"]["proxy_utilization"],1/32)
    def test_sentinel_domain_edges(self):
        lo,hi,q=domain(0,np.array([8,8,8]),np.array([1.,2.,3.]),np.ones(3),.002)
        self.assertTrue(np.all(lo<np.array([.968,1.968,2.968])))
        self.assertTrue(np.all(hi>np.array([1.127,2.127,3.127])))
        np.testing.assert_array_equal(q,[1,2,3])
if __name__=="__main__":unittest.main()
