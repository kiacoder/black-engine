"""Optional Numba transport invariants, no native GPU required."""
import unittest
import numpy as np
from bvg_oriented_gi import integrate_oriented
from bvg_bake_filtered_probes import integrate

class OrientedGiTests(unittest.TestCase):
    def test_empty_scene_constant_lobes(self):
        points=np.array([[.25,.25,.25],[.5,.5,.5]],dtype="f8")
        normal=np.array([[0.,1.,0.],[0.,.8,.6]],dtype="f8")
        lobes=np.tile(np.arange(1,7,dtype="f8")[None,:,None],(8,1,3))
        v=np.empty((0,3),"f8")
        args=(np.zeros(3),np.ones(3),np.full(3,2,"i8"),.002,lobes,np.empty((0,12),"i8"),np.empty((0,12),"f8"),v,v,v)
        result=integrate_oriented(points,normal,normal,16,.35,*args)
        np.testing.assert_allclose(result[0],3,atol=1e-6)
        np.testing.assert_allclose(result[1],3*.64+5*.36,atol=1e-6)
        axial=integrate(points[:1],np.array([2],"i8"),16,.35,*args)
        np.testing.assert_allclose(result[:1],axial,atol=1e-6)

if __name__=="__main__":unittest.main()
