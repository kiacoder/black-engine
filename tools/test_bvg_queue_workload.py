import unittest
import numpy as np
from bvg_queue_workload import slots,raster_slots,model

class QueueWorkloadTests(unittest.TestCase):
    def test_padding_and_empty(self):
        self.assertEqual(slots([]),0)
        self.assertEqual(slots([1]*33),64)
        self.assertEqual(raster_slots(np.ones((5,9),dtype="u4")),128)
    def test_sparse_tile_compaction(self):
        a=np.zeros((4,256),dtype="u4")
        a[0,::8]=5
        self.assertEqual(raster_slots(a),5120)
        self.assertEqual(slots(a[a>0]),160)
    def test_model_conserves_work(self):
        a=np.zeros((4,8),dtype="u4");a[0,0]=1;a[1,2]=3
        t=dict(path=np.where(a>0,4,0),calls=(a>0).astype("u4"),
               full=a,cached=a*2,triangles=a)
        r=model(t)
        self.assertEqual(r["traced_pixels"],2)
        self.assertEqual(r["queue_index_bytes"],8)
        self.assertEqual(r["metrics"]["nodes"]["work"],12)
        self.assertLessEqual(r["metrics"]["nodes"]["ideal_sorted_32_slots"],
                             r["metrics"]["nodes"]["compact_row_major_32_slots"])
    def test_invalid_work(self):
        a=np.ones((4,8),dtype="u4");z=np.zeros_like(a)
        with self.assertRaises(ValueError):
            model(dict(path=z,calls=z,full=a,cached=z,triangles=z))
if __name__=="__main__":unittest.main()
