"""Float32 vector slab vs scalar division reference, including axis-parallel rays."""
import unittest
import numpy as np
class SlabTests(unittest.TestCase):
    def test_random_and_parallel(self):
        rng=np.random.default_rng(42)
        count=200000
        lo=rng.uniform(-20,20,(count,3)).astype(np.float32)
        hi=lo+rng.uniform(0,6,(count,3)).astype(np.float32)
        o=rng.uniform(-25,25,(count,3)).astype(np.float32)
        d=rng.normal(size=(count,3)).astype(np.float32)
        d[rng.random(d.shape)<.2]=0
        # Boundary and degenerate-box cases.
        o[:1000,0]=lo[:1000,0];d[:1000,0]=0
        hi[1000:2000,1]=lo[1000:2000,1]
        o[1000:2000,1]=lo[1000:2000,1];d[1000:2000,1]=0
        parallel=d==0;safe=np.where(parallel,np.float32(1),d)
        outside=np.any(parallel&((o<lo)|(o>hi)),axis=1)
        def solve(t0,t1):
            near=np.where(parallel,-1e30,np.minimum(t0,t1))
            far=np.where(parallel,1e30,np.maximum(t0,t1))
            return ~outside&(np.maximum(.002,near.max(1))<=np.minimum(20,far.min(1)))
        a=solve((lo-o)/safe,(hi-o)/safe)
        inv=np.float32(1)/safe
        b=solve((lo-o)*inv,(hi-o)*inv)
        np.testing.assert_array_equal(a,b)
        print("PASS",count,"float32 slab cases;",int(a.sum()),"hits")
if __name__=="__main__":unittest.main()
