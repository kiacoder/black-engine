import sys
import unittest
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from bvg_volume_probe_audit import VolumeField,outdoor_sky

class VolumeProbeTraversalTests(unittest.TestCase):
    def make_tree(self):
        q=VolumeField.__new__(VolumeField)
        q.node_budget=16;q.tri_budget=16;q.node_count=3
        q.stats={"full_bvh_rays":0,"node_visits":0,"triangle_tests":0,"budget_exhaustions":0}
        lo=np.array([-2.,-2.,-2.]);hi=np.array([2.,2.,2.])
        child_lo=np.array([-2.,-2.,-.1]);child_hi=np.array([2.,2.,.1])
        nodes=[(lo,hi,0,0,3),(child_lo,child_hi,0,1,2),(lo,hi,0,0,3)]
        q.node=lambda i:nodes[i]
        a=np.array([-1.,-1.,0.]);e1=np.array([2.,0.,0.]);e2=np.array([1.,2.,0.])
        q.triangle=lambda i:(a,e1,e2)
        return q

    def test_full_bvh_visits_children_of_internal_node(self):
        q=self.make_tree()
        state,nodes,triangles=q.trace(np.array([0.,0.,-1.]),np.array([0.,0.,1.]),2.,0,0)
        self.assertEqual(state,1)
        self.assertEqual(nodes,2)
        self.assertEqual(triangles,1)
        self.assertEqual(q.stats["full_bvh_rays"],1)

    def test_full_bvh_escape_skips_non_intersecting_subtree(self):
        q=self.make_tree()
        state,nodes,triangles=q.trace(np.array([3.,3.,-1.]),np.array([0.,0.,1.]),2.,0,0)
        self.assertEqual(state,0)
        self.assertEqual(nodes,1)
        self.assertEqual(triangles,0)

class OutdoorSkyTests(unittest.TestCase):
    def test_direction_and_smooth_transition(self):
        c=np.zeros((48,4));c[46,1]=10.;c[40:46,:3]=np.arange(1,7)[:,None]
        n=np.array([0.,-1.,0.]);base=np.array([.5,.25,1.])
        for x,t in ((9.9,0.),(10.,0.),(10.1,.5),(10.2,1.),(11.,1.)):
            np.testing.assert_allclose(outdoor_sky(np.array([x,0.,0.]),n,base,.25,c),t*4*base*.75,atol=1e-12)
    def test_weighted_lobes_and_metal(self):
        c=np.zeros((48,4));c[40:46,:3]=np.arange(1,7)[:,None]
        n=np.array([.6,0.,-.8]);base=np.ones(3);world=np.array([1.,0.,0.])
        np.testing.assert_allclose(outdoor_sky(world,n,base,0.,c),(.36+6*.64)*base)
        np.testing.assert_array_equal(outdoor_sky(world,n,base,1.,c),np.zeros(3))

if __name__=="__main__":unittest.main()
