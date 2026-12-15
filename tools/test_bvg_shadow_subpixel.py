import unittest
import numpy as np
from bvg_shadow_subpixel_audit import offsets,classify,signed_edge_distances,projected_triangle
class Tests(unittest.TestCase):
    def test_grid(self):
        a=offsets(8);self.assertEqual(len(set(a)),9);self.assertEqual(a[0],(0,0));self.assertEqual(max(max(abs(x),abs(y)) for x,y in a),1/256)
        with self.assertRaises(ValueError):offsets(0)
    def test_original_class_retained(self):
        self.assertEqual(classify(3,[3,2],2,.02),"subpixel_coverage_sensitive")
        self.assertEqual(classify(3,[3,2.1],2,.02),"unexplained")
        self.assertEqual(classify(2.01,[3],2,.02),"center_match")
    def test_signed_edges(self):
        a=np.array([[0.,0.],[1,0],[0,1]])
        for t in (a,a[::-1]):
            self.assertTrue(all(x>0 for x in signed_edge_distances(t,[.25,.25])))
            self.assertTrue(any(x<0 for x in signed_edge_distances(t,[.6,.6])))
        self.assertIsNone(signed_edge_distances(np.array([[0,0],[1,0],[2,0]]),[.25,0]))
    def test_projection(self):
        self.assertIsNone(projected_triangle([[0,0,0],[1,0,0],[0,1,0]],np.zeros(3),4))
        a=projected_triangle([[0,0,1],[1,0,1],[0,1,1]],np.zeros(3),4)
        self.assertEqual(a[0].tolist(),[65,65]);self.assertGreater(a[1,0],65);self.assertLess(a[2,1],65)
if __name__=="__main__":unittest.main()
