import unittest
import numpy as np
from bvg_pack_triangle_gi import lattice
from bvg_triangle_warp_experiment import warp
from bvg_adaptive_triangle_gi import select,probes
from bvg_sharp_boundary_witness import witness

class WarpTests(unittest.TestCase):
    def test_inverse_and_edge_symmetry(self):
        uv=lattice(31)
        for gamma in (1.5,2.):
            a=warp(uv,gamma)
            self.assertTrue(np.all(a>=0))
            np.testing.assert_allclose(warp(a,1/gamma),uv,atol=1e-12)
            np.testing.assert_allclose(warp(uv[:,::-1],gamma),a[:,::-1],atol=1e-12)
    def test_adaptive_flat_and_discontinuity(self):
        uv=lattice(8);q=probes()
        e=np.ones((len(uv),6,3))
        self.assertEqual(select(e,8,np.ones((len(q),6,3)),q)[0],2)
        e[uv[:,0]>.41]=0
        ref=np.ones((len(q),6,3));ref[q[:,0]>.41]=0
        self.assertEqual(select(e,8,ref,q)[0],8)
    def test_sharp_witness(self):
        proxy=np.ones((64,64),"f4");proxy[:,33:]=2
        b=np.ones((64,64,4),"f4")*.5
        n=np.zeros_like(b);n[...,1]=1;n[...,3]=.8
        d=np.full((64,64),.5,"f4");s=np.ones_like(d);v=np.ones_like(d,dtype=bool)
        self.assertIsNotNone(witness(proxy,b,n,d,s,v,32,32))
        proxy[:]=1
        self.assertIsNone(witness(proxy,b,n,d,s,v,32,32))
if __name__=="__main__":unittest.main()
