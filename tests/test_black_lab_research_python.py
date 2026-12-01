"""Pure/negative Black-Lab research assertions; no GPU is required."""
from pathlib import Path
import json
import sys
import tempfile
import unittest
from types import SimpleNamespace
from unittest.mock import patch
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import black_lab as lab
import black_lab_research as research

class ResearchOracleTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.dest=Path(self.temp.name)

    def test_ab_is_seeded_and_pair_balanced(self):
        for count in (4,8,12,20):
            schedule=research.balanced_ab_order(1234,count)
            self.assertEqual(count,len(schedule))
            self.assertEqual(count//2,schedule.count("A"))
            self.assertEqual(count//2,schedule.count("B"))
            self.assertEqual(schedule,research.balanced_ab_order(1234,count))
            for i in range(0,count,2):
                self.assertEqual({"A","B"},set(schedule[i:i+2]))

    def test_bootstrap_ci_constant_and_min_samples(self):
        self.assertEqual([2.0,2.0],research.confidence_interval([2.0]*6,seed=7))
        with self.assertRaises(ValueError):
            research.confidence_interval([1,2,3],seed=7)

    def test_research_binary_exit_nonzero_must_fail(self):
        with patch.object(research,"research_executable",return_value=Path("fake.exe")), \
             patch.object(research.subprocess,"run",return_value=SimpleNamespace(
               returncode=9,stdout="failing real engine invariant")):
            with self.assertRaisesRegex(lab.LabError,"production native policy failed"):
                research.native_policy(lab,"framegraph",self.dest,Path("unused.exe"),42,20)
        self.assertIn("failing real engine invariant",
                      (self.dest/"framegraph.log").read_text())

    def test_pixel_family_rejects_invisible_ablation(self):
        a=self.dest/"before.bmp";b=self.dest/"after.bmp"
        Image.new("RGB",(16,16),(10,20,30)).save(a)
        Image.new("RGB",(16,16),(10,20,30)).save(b)
        with patch.object(research,"capture",return_value={"captures":[str(a),str(b)]}):
            report=research.run("pixel_family",lab,Path("fake.exe"),
                       self.dest/"pixel_family",backend="d3d12",seed=5)
        self.assertEqual("FAIL",report["status"])
        self.assertTrue(report["metric"]["exact_match"])

    def test_buffer_duel_detects_vertical_flip(self):
        a=self.dest/"a.bmp";b=self.dest/"b.bmp"
        image=Image.new("RGB",(32,32))
        for y in range(32):
            for x in range(32):
                image.putpixel((x,y),(min(255,y*8),20,x*8))
        image.save(a)
        from PIL import ImageOps
        ImageOps.flip(image).save(b)
        outcomes=iter([{"captures":[str(a)]},{"captures":[str(b)]}])
        with patch.object(research,"capture",side_effect=lambda *args,**kw:next(outcomes)):
            report=research.run("buffer_duel",lab,Path("fake.exe"),
                         self.dest/"duel",backend="d3d12",seed=5)
        self.assertEqual("FAIL",report["status"])
        self.assertGreater(report["rgb"]["mean_abs_channel"],2)

    def test_atmosphere_explorer_detects_missing_lut_invalidation(self):
        frames=[{"atmosphere_transmittance_builds":0,
                 "atmosphere_multiple_builds":0,
                 "atmosphere_sky_builds":0} for _ in range(6)]
        with patch.object(research,"capture",return_value={"records":frames}):
            report=research.run("atmosphere_explorer",lab,Path("fake.exe"),
                         self.dest/"atmosphere",backend="d3d12",seed=5)
        self.assertEqual("FAIL",report["status"])

    def test_benchmark_confidence_interval_uses_real_samples(self):
        def sample(*args,**kwargs):
            objects=kwargs["count"]
            ns=3_000_000 if objects==96 else 1_000_000
            return {"records":[{"cpu_renderer_ns":1},*(
                {"cpu_renderer_ns":ns} for _ in range(5))]}
        with patch.object(research,"capture",side_effect=sample):
            report=research.run("benchmark_scientist",lab,Path("fake.exe"),
                        self.dest/"bench",backend="d3d12",seed=77)
        self.assertEqual("PASS",report["status"])
        self.assertTrue(report["significant_slowdown"])
        self.assertGreater(report["difference_B_minus_A_ci95_ms"][0],0)
        self.assertEqual(12,len(report["schedule"]))

if __name__=="__main__":
    unittest.main()
