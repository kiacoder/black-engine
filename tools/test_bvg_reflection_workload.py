import unittest
import numpy as np
from bvg_reflection_workload import decode,summarize

def pixel(full_nodes=0,cached_nodes=0,triangles=0,empty=0,bounded=0,full=0,narrow=0,exhausted=0,blocked=0,chart=0):
    flags=empty|(bounded<<4)|(full<<8)|(narrow<<12)|(exhausted<<16)|(blocked<<20)
    return [full_nodes+(chart<<14)+(1<<15),cached_nodes,triangles,flags]

class ReflectionWorkloadTests(unittest.TestCase):
    def test_exact_dispatch_decode(self):
        a=np.zeros((1,2,4),"<f4")
        a[0,0]=pixel(10,12,8,empty=2,bounded=3,full=1,narrow=2,exhausted=1,blocked=1,chart=1)
        t=decode(a)
        self.assertEqual(int(t["calls"][0,0]),6)
        self.assertEqual(int(t["chart_pixels"][0,0]),1)
        self.assertEqual(int(t["full_nodes"][0,0]),10)
        self.assertEqual(int(t["cached_nodes"][0,0]),12)
        self.assertEqual(int(t["triangle_tests"][0,0]),8)
        self.assertEqual(int(t["narrow_overrides"][0,0]),2)
        self.assertEqual(int(summarize(t)["query_calls"]["total"]),6)
    def test_empty_and_full_fallback_are_distinct(self):
        a=np.zeros((1,2,4),"<f4");a[0,0]=pixel(empty=2);a[0,1]=pixel(4,0,2,full=1)
        t=decode(a)
        self.assertEqual(int(t["empty_hits"].sum()),2)
        self.assertEqual(int(t["full_fallbacks"].sum()),1)
        self.assertEqual(int(t["calls"].sum()),3)
    def test_rejects_reserved_bits(self):
        for channel,value in ((0,(1<<15)|(1<<16)),(3,1<<24)):
            a=np.zeros((1,1,4),"<f4");a[0,0]=pixel();a[0,0,channel]=value
            with self.assertRaises(ValueError):decode(a)
    def test_rejects_inconsistent_accounting(self):
        for q in (pixel(empty=9),pixel(narrow=2),pixel(exhausted=1),pixel(cached_nodes=1),pixel(triangles=1)):
            a=np.array([[q]],dtype="<f4")
            with self.assertRaises(ValueError):decode(a)
    def test_sky_rgb_is_excluded(self):
        a=np.array([[[.2,.3,.4,0.0],pixel(chart=1)],[[0,0,0,0],pixel(empty=1)]],dtype="<f4")
        t=decode(a);self.assertEqual(int(t["fragment_pixels"].sum()),2);self.assertEqual(int(t["calls"].sum()),1)
    def test_chart_path_does_not_invent_queries(self):
        a=np.array([[pixel(chart=1)]],dtype="<f4");t=decode(a);s=summarize(t)
        self.assertEqual(s["surface_chart_pixels"],1)
        self.assertEqual(s["query_calls"]["total"],0)
if __name__=="__main__":unittest.main()
