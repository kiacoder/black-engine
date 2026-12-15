import unittest
import numpy as np
from bvg_queue_classify import features,order

class QueueClassifyTests(unittest.TestCase):
    def field(self):
        f=np.zeros(16+96*8+512,"<u4");f[4]=16;f[5]=8
        dims=np.array([2,2,2]);sub=np.array([8,8,8])
        tab=np.zeros((4096,2),"<u4");tab[:,1]=2
        tab[0,1]=0xffffffff;f[16+96*8]=2<<2
        return f,dims,sub,tab,None,None,None,np.zeros(3),np.ones(3),.002
    def test_sentinel_and_cert(self):
        r=features(np.array([[.01,.01,.01]]),self.field())
        self.assertEqual(r["full"][0],1)
        self.assertEqual(r["unknown"][0],7)
        self.assertEqual(r["bounded"][0],12)
    def test_edge(self):
        r=features(np.array([[-.001,.01,.01],[.01,.01,.01]]),self.field())
        self.assertEqual(r["edge"].tolist(),[True,False])
        self.assertEqual(r["unknown"].tolist(),[4,7])
    def test_stable_and_permutation(self):
        r=dict(full=np.array([2,0,1,0]),bounded=np.array([0,8,7,8]),cell=np.array([2,0,1,0]),edge=np.zeros(4,dtype=bool))
        for p in ("row","cell","cost","hybrid"):
            q=order(r,p)
            np.testing.assert_array_equal(np.sort(q),np.arange(4))
            np.testing.assert_array_equal(q,order(r,p))
        np.testing.assert_array_equal(order(r,"hybrid"),[1,3,2,0])
    def test_refined_child(self):
        f=self.field()
        ref=np.zeros(8+4096+16,"<u4");ref[2]=4096;ref[3]=1
        ref[8+2]=1;ref[8+4096+1]=1
        r=features(np.array([[.01,.01,.01]]),f,ref)
        self.assertEqual(r["bounded"][0],11)
if __name__=="__main__":unittest.main()
