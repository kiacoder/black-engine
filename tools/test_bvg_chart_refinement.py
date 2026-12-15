import unittest
import numpy as np
from bvg_refine_surface_charts import plan
from bvg_gi_contact_chart_audit import fnv

def table(w=2,h=2):
    n=6;head=4+10*n;texels=w*h*n
    a=np.zeros(head+4*texels+141,dtype="<u4")
    a[:4]=[0x42534733,len(a),n,texels]
    for i in range(n):
        q=4+10*i;a[q:q+4]=[i,w,h,head+4*w*h*i]
        a[q+4:q+9]=np.array([i,0,0,1,1],"<f4").view("<u4")
    a[head:head+4*texels].view("<f4").reshape(-1,4)[:,3]=1
    return a

class ChartRefinementTests(unittest.TestCase):
    def test_refine_preserves_other_grid_dimensions(self):
        a=table();rows,head,meta,total=plan(a,{2:2})
        self.assertEqual(total,29);self.assertEqual(rows[2][-2:],(3,3))
        self.assertTrue(all(r[-2:]==(2,2) for r in rows if r[0]!=2))
        self.assertEqual(meta,head+4*24)
    def test_invalid_budget(self):
        with self.assertRaises(ValueError):plan(table(208,208),{2:2})
    def test_invalid_selection(self):
        for scales in ({},{6:1},{2:0},{2:float("nan")},{2:9}):
            with self.assertRaises(ValueError):plan(table(),scales)
    def test_bad_offset(self):
        a=table();a[7]+=1
        with self.assertRaises(ValueError):plan(a,{0:2})
    def test_fnv_empty(self):
        self.assertEqual(fnv([]),[0x84222325,0xcbf29ce4])

if __name__=="__main__":unittest.main()
