import unittest
import numpy as np
from bvg_pack_oriented_charts import rectangles,MAGIC
from bvg_oriented_chart_audit import lookup

class OrientedChartTests(unittest.TestCase):
    def test_rectangle_and_nonrectangle(self):
        v=np.array([[0,0,0],[1,0,0],[0,-.002,.01],[1,-.002,.01]],"f8")
        idx=np.array([[0,2,1],[1,2,3]])
        r=rectangles(v,idx)
        self.assertEqual(len(r),1)
        self.assertEqual(r[0][4],101)
        self.assertGreater(r[0][5],2)
        v[3,0]=.8
        self.assertEqual(rectangles(v,idx),[])
    def test_lookup_and_rejection(self):
        t=np.zeros(32+18*4,"<u4");t[:4]=[MAGIC,len(t),1,4]
        t[8:14]=np.array([0,0,0,1,0,1],"<f4").view("<u4")
        t[16:28]=np.array([0,0,0,1,0,0,0,0,1,0,1,0],"<f4").view("<u4")
        t[28:31]=[2,2,32]
        t[32:].view("<f4").reshape(4,6,3)[:]=np.arange(1,7)[None,:,None]
        p=np.array([[.25,0,.25],[.25,.001,.25],[1.01,0,.25],[.25,0,.25]])
        g=np.array([[0,1,0],[0,1,0],[0,1,0],[0,0,1.]])
        n=np.tile([0.,1.,0.],(4,1))
        m,e=lookup(t,p,g,n)
        np.testing.assert_array_equal(m,[0,-1,-1,-1]);np.testing.assert_allclose(e[0],3.)
        t[-1]=np.float32(-1).view("<u4")
        with self.assertRaises(ValueError):lookup(t,p,g,n)

if __name__=="__main__":unittest.main()
