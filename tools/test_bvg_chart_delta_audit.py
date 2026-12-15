import tempfile,unittest
from pathlib import Path
import numpy as np
from bvg_chart_delta_audit import changed_charts
from test_bvg_chart_refinement import table

class DeltaAuditTests(unittest.TestCase):
    def test_energy_change_and_provenance(self):
        a=table()
        with tempfile.TemporaryDirectory() as d:
            p,q=Path(d)/"old",Path(d)/"new"
            a.tofile(p)
            b=a.copy();b[4+10*6+4*4]=np.float32(.5).view(np.uint32);b.tofile(q)
            self.assertEqual(changed_charts(p,q),[1])
            b[-1]=1;b.tofile(q)
            with self.assertRaises(ValueError):changed_charts(p,q)
    def test_geometry_change_rejected(self):
        a=table()
        with tempfile.TemporaryDirectory() as d:
            p,q=Path(d)/"old",Path(d)/"new";a.tofile(p)
            b=a.copy();b[8]=np.float32(.1).view(np.uint32);b.tofile(q)
            with self.assertRaises(ValueError):changed_charts(p,q)

if __name__=="__main__":unittest.main()
