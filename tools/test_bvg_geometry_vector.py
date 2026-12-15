import unittest
import numpy as np
from bvg_geometry_vector_audit import validate
from bvg_queue_order_audit import keys,POLICIES
def fixture():
    # one leaf, one triangle, geometry begins at word 16
    f=np.zeros(44,dtype="<u4");f[2]=16;f[3]=28
    f[16:19]=[1,1,16];f[27]=1;f[28]=1
    return f
class Layout(unittest.TestCase):
    def test_exact(self):
        r=validate(fixture());self.assertEqual(r["geometry_prefix_bytes"],176);self.assertEqual(r["node_count"],1);self.assertEqual(r["triangle_count"],1)
    def test_truncation(self):
        with self.assertRaises(ValueError):validate(fixture()[:-1])
    def test_bad_geometry_base(self):
        f=fixture();f[2]=17
        with self.assertRaises(ValueError):validate(f)
    def test_unaligned_triangle_offset(self):
        f=fixture();f[18]+=1
        with self.assertRaises(ValueError):validate(f)
    def test_bad_escape(self):
        f=fixture();f[28]=0
        with self.assertRaises(ValueError):validate(f)
    def test_leaf_range(self):
        f=fixture();f[23]=1
        with self.assertRaises(ValueError):validate(f)
    def test_nonfinite(self):
        f=fixture();f[20]=0x7f800000
        with self.assertRaises(ValueError):validate(f)
    def test_weighted_key_bounds(self):
        full=np.repeat(np.arange(9),8);bounded=np.tile([0,31,32,63,255,256,1024,8192],9)
        f={"full":full,"bounded":bounded,"unknown":np.full(len(full),8),"cell":np.arange(len(full)),"edge":np.zeros(len(full),dtype=bool)}
        for p in POLICIES:
            k=keys(f,p);self.assertTrue(np.all((k>=0)&(k<2304)),p)
        self.assertEqual(keys(f,"weighted")[-1],2272+(len(full)-1)%32)
if __name__=="__main__":unittest.main()
