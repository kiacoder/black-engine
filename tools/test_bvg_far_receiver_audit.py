import unittest
import numpy as np
from bvg_far_receiver_audit import plane_gradient, tent_replay


class FarReceiverTests(unittest.TestCase):
    def test_plane_gradient(self):
        np.testing.assert_allclose(plane_gradient(np.eye(4),[1,2,4],8),[-.0625,.125])
        self.assertIsNone(plane_gradient(np.eye(4),[1,0,0],8))

    def test_sloped_plane(self):
        size=16
        y,x=np.mgrid[:size,:size]
        g=np.array([.02,-.01])
        atlas=.5+(x+.5-8)*g[0]+(y+.5-8)*g[1]
        q=np.array([0.,0.,.5])
        self.assertEqual(tent_replay(atlas,q,g,1e-8),1.)
        self.assertLess(tent_replay(atlas,q,np.zeros(2),1e-8),1.)
        self.assertLess(tent_replay(atlas,q,g,1e-8,.001),1.)
        self.assertEqual(tent_replay(atlas-.1,q,g,1e-8),0.)

    def test_border_does_not_wrap(self):
        atlas=np.zeros((8,8))
        self.assertGreater(tent_replay(atlas,[-.999,0,.5],np.zeros(2),0),0)
        self.assertEqual(tent_replay(atlas,[0,0,.5],np.zeros(2),0),0)


if __name__=="__main__":
    unittest.main()
