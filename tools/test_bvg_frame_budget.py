import csv,json,tempfile,unittest
from pathlib import Path
from bvg_frame_budget_audit import COLS,account
class BudgetTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.cap=Path(self.tmp.name)/"capture";self.cap.mkdir()
    def tearDown(self):self.tmp.cleanup()
    def write(self,name,rows):
        with (self.cap/name).open("w",newline="") as f:
            w=csv.DictWriter(f,fieldnames=list(rows[0]));w.writeheader();w.writerows(rows)
    def fixture(self,final=True):
        (self.cap.parent/"run.json").write_text(json.dumps({"status":"CAPTURED_UNGATED","command":["exe"]+(["--bvg-diagnostic-forward-final"] if final else [])}))
        files={}
        for k,(f,c) in COLS.items():
            rows=files.setdefault(f,[{"frame":i} for i in range(80)])
            for i,r in enumerate(rows):
                r[c]=0 if k=="emission" or (k=="forward_diagnostic" and final and i!=79) else 1000000
                if k=="emission":r["mode"]="fused"
        for f,r in files.items():self.write(f,r)
        self.write("readback.csv",[{"frame":i,"mode":"none" if i<79 else "full"} for i in range(80)])
        self.write("frame_timing.csv",[{"frame":i,"gpu_ns":10000000+(1000000 if not final or i==79 else 0)} for i in range(80)])
    def test_final_schedule(self):
        self.fixture();r=account(self.cap,True)
        self.assertEqual(r["forward_frames"],[79]);self.assertEqual(r["whole"]["n"],56)
        self.assertAlmostEqual(r["whole"]["median_ms"],10)
    def test_full_schedule(self):
        self.fixture(False);r=account(self.cap,False)
        self.assertEqual(len(r["forward_frames"]),80)
        self.assertAlmostEqual(r["whole_minus_forward_estimate"]["median_ms"],10)
    def test_reject_policy(self):
        self.fixture()
        with self.assertRaises(ValueError):account(self.cap)
    def test_reject_extra_forward(self):
        self.fixture();p=self.cap/"timing.csv"
        with p.open() as f:rows=list(csv.DictReader(f))
        rows[9]["forward_ns"]=1;self.write("timing.csv",rows)
        with self.assertRaises(ValueError):account(self.cap,True)
    def test_reject_missing_final(self):
        self.fixture();p=self.cap/"timing.csv"
        with p.open() as f:rows=list(csv.DictReader(f))
        rows[-1]["forward_ns"]=0;self.write("timing.csv",rows)
        with self.assertRaises(ValueError):account(self.cap,True)
    def test_reject_readback(self):
        self.fixture();p=self.cap/"readback.csv"
        with p.open() as f:rows=list(csv.DictReader(f))
        rows[9]["mode"]="full";self.write("readback.csv",rows)
        with self.assertRaises(ValueError):account(self.cap,True)
    def test_reject_emission_double_count(self):
        self.fixture();p=self.cap/"emission.csv"
        with p.open() as f:rows=list(csv.DictReader(f))
        rows[9]["raster_ns"]=1;self.write("emission.csv",rows)
        with self.assertRaises(ValueError):account(self.cap,True)
if __name__=="__main__":unittest.main()
