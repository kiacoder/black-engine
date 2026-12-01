"""Numerical regression for trilinear world-probe reconstruction."""
import itertools
import unittest
import numpy as np


def weights(f):
    return np.array([np.prod([f[a] if k & (1 << a) else 1-f[a] for a in range(3)]) for k in range(8)])


def reconstruct(f, energy, visible):
    w=weights(f)*visible
    return w @ energy / max(float(w.sum()), 0.25)


class ProbeContinuityTests(unittest.TestCase):
    def test_partition_of_unity(self):
        rng=np.random.default_rng(42)
        for f in rng.random((3000,3)):
            w=weights(f)
            self.assertTrue(np.all(w>=0))
            self.assertAlmostEqual(float(w.sum()),1.0,places=12)

    def test_shared_faces(self):
        rng=np.random.default_rng(43)
        field=rng.random((3,3,3,3))
        for axis in range(3):
            for _ in range(100):
                f=rng.random(3);g=f.copy();f[axis]=1;g[axis]=0
                cell=np.zeros(3,dtype=int);other=cell.copy();other[axis]=1
                def corners(c):
                    return np.array([field[tuple(c+[(k>>a)&1 for a in range(3)])] for k in range(8)])
                np.testing.assert_allclose(reconstruct(f,corners(cell),np.ones(8)),reconstruct(g,corners(other),np.ones(8)),atol=1e-12)

    def test_no_brightness_amplification_at_zero_support(self):
        energy=np.ones((8,3));visible=np.zeros(8);visible[7]=1
        for f in np.linspace(0,0.2,101):
            np.testing.assert_allclose(reconstruct([f]*3,energy,visible),[4*f**3]*3,atol=1e-12)

    def test_all_blocked_returns_zero(self):
        np.testing.assert_array_equal(reconstruct([.4,.5,.6],np.ones((8,3)),np.zeros(8)),np.zeros(3))

    def test_constant_field_preserved(self):
        np.testing.assert_allclose(reconstruct([.123,.456,.789],np.tile([1.,2.,3.],(8,1)),np.ones(8)),[1.,2.,3.],atol=1e-12)


if __name__ == "__main__":
    unittest.main()
