import unittest
import numpy as np
from bvg_pack_triangle_gi import lattice,basis
from bvg_triangle_gi_audit import lattice_index,interpolate

class TriangleGiTests(unittest.TestCase):
    def test_lattice_indices(self):
        for n in (1,2,7,128):
            uv=lattice(n);p=np.rint(uv*n).astype(int)
            np.testing.assert_array_equal(lattice_index(n,p),np.arange(len(p)))
    def test_affine_exact_including_boundaries(self):
        for n in (1,2,7,69):
            uv=lattice(n);e=np.broadcast_to((1+2*uv[:,0]+3*uv[:,1])[:,None,None],(len(uv),6,3))
            rng=np.random.default_rng(42);q=rng.random((2000,2));q[q.sum(1)>1]=1-q[q.sum(1)>1]
            q=np.vstack((q,uv,[[0,0],[1,0],[0,1],[.5,.5],[.2,.8]]))
            result=interpolate(e,n,q)
            expected=np.broadcast_to((1+2*q[:,0]+3*q[:,1])[:,None,None],result.shape)
            np.testing.assert_allclose(result,expected,atol=1e-12)
    def test_skew_basis(self):
        t=np.array([[0,0,0],[1,0,0],[.8,0,.03]])
        o,u,v,n=basis(t)
        self.assertAlmostEqual(np.linalg.norm(n),1)
        self.assertGreater(np.cross(u,v)@n,0)
        self.assertAlmostEqual(u@n,0)
        with self.assertRaises(ValueError):basis(np.array([[0,0,0],[1,0,0],[2,0,0]]))
if __name__=="__main__":unittest.main()
