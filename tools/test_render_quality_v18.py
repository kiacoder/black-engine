"""Numerical regression for proof-only GI accumulation and filmic output."""
import unittest
import numpy as np


def resolve(weights, irradiance, states):
    visible=weights*(states==0)
    unresolved=weights*(states==2)
    return visible @ irradiance / max(float(visible.sum()+unresolved.sum()),0.25)


def filmic(x):
    return np.clip(x*(2.51*x+0.03)/(x*(2.43*x+0.59)+0.14),0,1)


class RenderQualityTests(unittest.TestCase):
    def test_budget_exhaustion_preserves_known_light(self):
        w=np.array([.5,.5]);e=np.array([[2.,1.,.5],[100.,100.,100.]])
        np.testing.assert_allclose(resolve(w,e,np.array([0,2])),[1.,.5,.25])
    def test_unresolved_and_blocked_never_emit(self):
        np.testing.assert_array_equal(resolve(np.array([.5,.5]),np.ones((2,3))*100,np.array([1,2])),np.zeros(3))
    def test_no_unresolved_weight_amplification(self):
        rng=np.random.default_rng(42)
        for _ in range(10000):
            w=rng.dirichlet(np.ones(8));states=rng.integers(0,3,8);e=rng.random((8,3));v=w*(states==0)
            result=resolve(w,e,states)
            self.assertTrue(np.all(result>=0) and np.all(result<=v@e/max(v.sum(),.25)+1e-12))
    def test_filmic_black_range_and_monotonicity(self):
        y=filmic(np.linspace(0,100,100001));z=np.where(y<=.0031308,12.92*y,1.055*y**(1/2.4)-.055)
        self.assertEqual(z[0],0);self.assertTrue(np.all(np.diff(z)>=-1e-14));self.assertLessEqual(z.max(),1.000001)

if __name__=='__main__':unittest.main()
