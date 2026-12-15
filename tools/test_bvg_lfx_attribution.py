import unittest,tempfile
from pathlib import Path
import numpy as np
from bvg_lfx_attribution import classify
from bvg_direct_queue_audit import capacity,queue

class Tests(unittest.TestCase):
    def test_signed_contribution(self):
        self.assertEqual(classify(np.array([1.,-.1,.5]),np.array([-.1,1.,.5])).tolist(),[0,1,2])
    def test_invalid_contrast(self):
        for d,g in ((1,-1),(np.nan,1),(-1,-1)):
            with self.assertRaises(ValueError):classify(np.array([d]),np.array([g]))
    def test_direct_resource_accounting(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t);n=256;c=64;bytes_=8*n+36*c+2304*4+20
            f=p/"queue_capacity.csv"
            f.write_text(f"capacity,requested,published,device_buffer_bytes,direct_input\n{c},12,12,{bytes_},1\n")
            self.assertEqual(capacity(p,n,True)["copy_bytes_per_frame"],0)
            with self.assertRaises(ValueError):capacity(p,n,False)
            f.write_text(f"capacity,requested,published,device_buffer_bytes,direct_input\n{c},65,65,{bytes_},1\n")
            with self.assertRaises(ValueError):capacity(p,n,True)
    def test_queue_publication(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t);a=np.zeros((4,8),"<u4");a[1,3]=0x42510000;a[1,7]=1
            a.tofile(p/"queue_result.raw");np.array([1,1],"<u4").tofile(p/"queue_ids.raw")
            self.assertEqual(queue(p,4)[1].tolist(),[False,True,False,False])
            np.array([2,1,1],"<u4").tofile(p/"queue_ids.raw")
            with self.assertRaises(ValueError):queue(p,4)
if __name__=="__main__":unittest.main()
