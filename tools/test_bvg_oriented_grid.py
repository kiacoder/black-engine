import unittest
import numpy as np
from bvg_oriented_grid_audit import grid
from bvg_dark_ridge_witness import witness

class GridTests(unittest.TestCase):
    def test_mask_order_and_padding(self):
        n=34;t=np.zeros(16+16*n,"<u4");t[2]=n
        t[8:14]=np.array([-1,0,0,1,1,1],"<f4").view("<u4")
        for i in range(n):
            q=16+i*16
            t[q:q+12]=np.array([-.25,0,.25,.5,0,0,0,0,.25,0,1,0],"<f4").view("<u4")
        o,d,m=grid(t)
        for p in ([-.2501,-.00015,.25],[0,0,.5],[.2501,0,.5]):
            x,y,z=np.floor(np.array(p)*4).astype(int)-o
            self.assertEqual(int(m[z,y,x,0]),0xffffffff)
            self.assertEqual(int(m[z,y,x,1]),3)
        x,y,z=np.floor(np.array([.9,.9,.9])*4).astype(int)-o
        self.assertEqual(int(m[z,y,x,0]|m[z,y,x,1]),0)
    def test_domain_rejected(self):
        t=np.zeros(32,"<u4");t[8:14]=np.array([0,0,0,2000,1,1],"<f4").view("<u4")
        with self.assertRaises(ValueError):grid(t)
    def test_ridge_witness(self):
        h=w=64;proxy=np.ones((h,w),"f4");proxy[32,32]=.5
        b=np.ones((h,w,4),"f4")*.5
        n=np.zeros_like(b);n[...,1]=1;n[...,3]=.8
        d=np.full((h,w),.5,"f4");s=np.ones_like(d);v=np.ones_like(d,dtype=bool)
        q=witness(proxy,b,n,d,s,v,32,32)
        self.assertIsNotNone(q);self.assertEqual(q[1][1],(32,32))
        proxy[32,32]=1;self.assertIsNone(witness(proxy,b,n,d,s,v,32,32))
if __name__=="__main__":unittest.main()
