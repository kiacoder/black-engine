import unittest
from bvg_contact_attribution import classify_delta
class ContactTests(unittest.TestCase):
    def test_attribution(self):
        self.assertEqual(classify_delta(.9,.1),"direct_dominated")
        self.assertEqual(classify_delta(.1,.9),"gi_dominated")
        self.assertEqual(classify_delta(.5,.5),"mixed")
        self.assertEqual(classify_delta(2,-1),"direct_dominated")
    def test_invalid(self):
        for a,b in [(0,0),(-1,0),(float("nan"),1)]:
            with self.assertRaises(ValueError):classify_delta(a,b)
if __name__=="__main__":unittest.main()
