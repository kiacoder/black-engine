import tempfile,unittest
from pathlib import Path
import numpy as np
from bvg_expanded_oriented_audit import preserved
from bvg_pack_oriented_charts import MAGIC

def make(n):
    head=16+16*n
    a=np.zeros(head+72*n,"<u4");a[:4]=[MAGIC,len(a),n,4*n]
    a[4:8]=[1,2,3,4]
    for i in range(n):
        q=16+16*i
        a[q:q+12]=np.array([i,0,0,1,0,0,0,0,1,0,1,0],"<f4").view("<u4")
        a[q+12:q+15]=[2,2,head+72*i]
        a[head+72*i:head+72*(i+1)].view("<f4")[:]=i+.25
    return a
class ExpandedTests(unittest.TestCase):
    def test_exact_prior_preservation(self):
        with tempfile.TemporaryDirectory() as d:
            a,b=Path(d)/"old",Path(d)/"new";make(1).tofile(a);t=make(2);t.tofile(b)
            self.assertEqual(preserved(a,b),1)
            t[48]=0;t.tofile(b)
            with self.assertRaises(ValueError):preserved(a,b)
    def test_geometry_and_fingerprint(self):
        with tempfile.TemporaryDirectory() as d:
            a,b=Path(d)/"old",Path(d)/"new";make(1).tofile(a)
            for k in (4,16,28):
                t=make(2);t[k]+=1;t.tofile(b)
                with self.assertRaises(ValueError):preserved(a,b)
if __name__=="__main__":unittest.main()
