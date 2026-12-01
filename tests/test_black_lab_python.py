"""Hermetic Black-Lab tests. No GPU, CMake or golden images required."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

SCRIPT = Path(__file__).resolve().parents[1] / "tools" / "black_lab.py"
spec = importlib.util.spec_from_file_location("black_lab", SCRIPT)
lab = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lab)

class ImageAnalysisTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        self.baseline = self.folder / "baseline.bmp"
        Image.new("RGB",(8,8),(10,20,30)).save(self.baseline)

    def test_identical_images(self):
        duplicate=self.folder/"same.bmp"
        Image.open(self.baseline).save(duplicate)
        score=lab.image_metrics(self.baseline,duplicate)
        self.assertTrue(score["exact_match"])
        self.assertEqual(0,score["mean_abs_channel"])

    def test_detects_single_pixel_mutation(self):
        target=self.folder/"broken.bmp"
        img=Image.open(self.baseline)
        img.putpixel((3,4),(240,20,30))
        img.save(target)
        diff=self.folder/"difference.png"
        score=lab.image_metrics(self.baseline,target,diff)
        self.assertFalse(score["exact_match"])
        self.assertEqual(1/64,score["changed_pixel_fraction"])
        self.assertEqual(230,score["max_channel_diff"])
        self.assertTrue(diff.is_file())

    def test_dimension_mismatch_is_error(self):
        other=self.folder/"other.bmp"
        Image.new("RGB",(4,4),(10,20,30)).save(other)
        with self.assertRaisesRegex(lab.LabError,"dimensions differ"):
            lab.image_metrics(self.baseline,other)

    def test_pixel_probes_and_bounds(self):
        probe=lab.inspect_pixel(self.baseline,2,3)
        self.assertEqual([10,20,30],probe["rgb"])
        with self.assertRaisesRegex(lab.LabError,"outside"):
            lab.inspect_pixel(self.baseline,88,0)

    def test_manifest_hash_is_stable(self):
        before=lab.sha256(self.baseline)
        after=lab.sha256(self.baseline)
        self.assertEqual(before,after)
        self.assertEqual(64,len(before))

    def test_json_report_written(self):
        report=self.folder/"nested"/"report.json"
        lab.save_json(report,{"status":"PASS","images":2})
        self.assertEqual("PASS",json.loads(report.read_text())["status"])

    def test_subprocess_timeout_produces_failure_artifact(self):
        # This deliberately exercises the real native-run failure classification.
        # The mocked process simulates a GPU probe hang, with no GPU dependency.
        with patch.object(lab.subprocess,"run",side_effect=lab.subprocess.TimeoutExpired("probe",1)):
            with self.assertRaisesRegex(lab.LabError,"Native"):
                lab.native_run(Path("fake.exe"),self.folder/"timeout",timeout=1)
        report=json.loads((self.folder/"timeout"/"manifest.json").read_text())
        self.assertFalse(report["ok"])
        self.assertEqual(124,report["returncode"])

    def test_twin_detects_vertical_backend_inversion(self):
        # The engine shader should not silently pass a vertically reversed frame.
        from PIL import ImageOps
        a=self.folder/"upright.bmp"
        b=self.folder/"inverted.bmp"
        img=Image.new("RGB",(8,8))
        for y in range(8):
            for x in range(8):
                img.putpixel((x,y),(20*y,10*x,5*y))
        img.save(a)
        ImageOps.flip(img).save(b)
        with patch.object(lab,"native_run",side_effect=[
            {"captures":[str(a)]},{"captures":[str(b)]}]):
            result=lab.module_run("twin",Path("ignored.exe"),self.folder/"twin",
                                  backend="d3d12",seed=12345)
        self.assertEqual("FAIL",result["status"])
        self.assertTrue(result["suspected_vertical_orientation_mismatch"])
        self.assertTrue(result["vertical_flip_diagnostic"]["exact_match"])

if __name__=="__main__":
    unittest.main()
