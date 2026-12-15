import unittest
import numpy as np
from bvg_raster_plane_audit import reconstruct_normal

class RasterPlaneTests(unittest.TestCase):
    def camera(self):
        return np.array([[0,0,0,0],[1,0,0,0],[0,1,0,0],[0,0,1,0],[1,-.1,.01,.01]],dtype=float)

    def test_constant_depth(self):
        n=reconstruct_normal(self.camera(),49,49,.99,[0,0])
        np.testing.assert_allclose(n,[0,0,1])

    def test_projective_plane(self):
        c=self.camera()
        # Plane z=5+.5*x-.25*y; projected depth is affine in screen.
        x,y=49,49;ray=np.array([(x+.5)*.02-1,(y+.5)*.02-1,1])
        z=5/(1-.5*ray[0]+.25*ray[1])
        d=1-.1/z
        slopes=np.array([.1*.5*.02/5,-.1*.25*.02/5])
        expected=np.array([-.5,.25,1]);expected/=np.linalg.norm(expected)
        np.testing.assert_allclose(reconstruct_normal(c,x,y,d,slopes),expected,atol=1e-12)

    def test_nonfinite_rejected(self):
        self.assertIsNone(reconstruct_normal(self.camera(),49,49,.99,[np.nan,0]))

if __name__=="__main__":unittest.main()
