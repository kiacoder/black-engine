import itertools,unittest
from bvg_planar_empty_field_audit import dispatch,empty_dispatch,SENTINEL
class EmptyListTests(unittest.TestCase):
    def test_equivalent_dispatch(self):
        for count,narrow,dist,bias in itertools.product((0,1,256,SENTINEL),(None,0,1,256,SENTINEL),(0.,.005,.006,.007,1.,float("nan"),float("inf")),(.006,0.)):
            self.assertEqual(dispatch(count,narrow,dist,bias),empty_dispatch(count,narrow,dist,bias),(count,narrow,dist,bias))
    def test_sentinel_priority(self):
        self.assertEqual(empty_dispatch(SENTINEL,0,1.,.006),"full")
    def test_nonempty_narrow_overrides_empty(self):
        self.assertEqual(empty_dispatch(0,1,1.,.006),"cached")
    def test_empty_narrow_overrides_nonempty(self):
        self.assertEqual(empty_dispatch(256,0,1.,.006),"clear")
    def test_unavailable_narrow_retains_original(self):
        self.assertEqual(empty_dispatch(256,SENTINEL,1.,.006),"cached")
    def test_short_or_unordered(self):
        for d in (0.,.006,float("nan")):self.assertEqual(empty_dispatch(SENTINEL,None,d,.006),"clear")
if __name__=="__main__":unittest.main()
