"""Hermetic Black-Lab tests. No GPU, CMake or golden images required."""
import importlib.util
import io
from contextlib import redirect_stdout, redirect_stderr
import subprocess
import sys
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

class NativeEvidenceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name).resolve()

    def records(self):
        return [{"frame":i,"mode":"showcase","backend":"d3d12",
                 "image":f"capture-{i}.bmp","renderer_frame_serial":i+1}
                for i in range(2)]

    def fake_run(self, records, *, code=0, capture_count=2, truncate=False, extra=""):
        def child(cmd, **kwargs):
            prefix = Path(cmd[3])
            for i in range(capture_count):
                capture = prefix.with_name(f"{prefix.name}-{i}.bmp")
                Image.new("RGB",(2,2),(10,20,30)).save(capture)
                if truncate and i == 1:
                    capture.write_bytes(capture.read_bytes()[:-1])
            text = "\n".join(json.dumps(record,separators=(",",":")) for record in records)
            return subprocess.CompletedProcess(cmd,code,text+"\n"+extra)
        return child

    def execute(self, name, child):
        destination=self.folder/name
        with patch.object(lab.subprocess,"run",side_effect=child) as fake:
            try:
                result=lab.native_run(Path("mock.exe"),destination,frames=2)
            except lab.NativeRunError as exc:
                result=json.loads(exc.manifest.read_text())
                self.assertEqual(exc.failure_kind,result["failure_kind"])
            fake.assert_called_once()
        return result,destination

    def test_complete_ordered_capture(self):
        result,_=self.execute("complete",self.fake_run(self.records()))
        self.assertTrue(result["ok"])
        self.assertTrue(result["frame_serials_checked"])
        self.assertIsNone(result["failure_kind"])
        self.assertEqual(len(result["sha256"]),2)

    def test_native_error_cannot_pass_with_complete_captures(self):
        result,_=self.execute("exit",self.fake_run(self.records(),code=1))
        self.assertFalse(result["ok"])
        self.assertEqual(result["failure_kind"],"native_exit")

    def test_zero_exit_with_false_or_duplicate_telemetry(self):
        for name,edit,issue in (
            ("duplicate",lambda r:r[1].update(frame=0),"frame_sequence"),
            ("backend",lambda r:r[1].update(backend="vulkan"),"frame_identity"),
            ("image",lambda r:r[1].update(image="capture-0.bmp"),"frame_identity"),
            ("serial",lambda r:r[1].update(renderer_frame_serial=1),"frame_serial_sequence"),
        ):
            with self.subTest(name=name):
                records=self.records()
                edit(records)
                result,_=self.execute(name,self.fake_run(records))
                self.assertFalse(result["ok"])
                self.assertIn(issue,result["protocol_issues"])

    def test_malformed_record_and_explicit_failure_marker(self):
        result,_=self.execute("malformed",self.fake_run(
            self.records(),extra='{"frame":bad json}\nBLACK_LAB_FAIL simulated failure\n'))
        self.assertFalse(result["ok"])
        self.assertIn("malformed_frame_record",result["protocol_issues"])
        self.assertIn("native_failure_marker",result["protocol_issues"])

    def test_duplicate_json_key_and_nonfinite_record(self):
        for name,extra in (("duplicate-key",'{"frame":1,"frame":1}'),
                           ("nonfinite",'{"frame":1,"metric":1e309}')):
            result,_=self.execute(name,self.fake_run(self.records(),extra=extra))
            self.assertFalse(result["ok"])
            self.assertIn("malformed_frame_record",result["protocol_issues"])

    def test_missing_and_truncated_bmp(self):
        for name,kw in (("missing",{"capture_count":1}),("truncated",{"truncate":True})):
            with self.subTest(name=name):
                result,_=self.execute(name,self.fake_run(self.records(),**kw))
                self.assertFalse(result["ok"])
                self.assertIn("capture_incomplete_1",result["protocol_issues"])
                self.assertEqual(len(result["sha256"]),1)

    def test_timeout_keeps_partial_log_and_never_accepts_capture(self):
        partial=json.dumps(self.records()[0],separators=(",",":")).encode()
        result,dest=self.execute("timeout",subprocess.TimeoutExpired("mock",1,output=partial))
        self.assertEqual(result["returncode"],124)
        self.assertEqual(result["failure_kind"],"timeout")
        self.assertFalse(result["ok"])
        log=(dest/"native.log").read_text()
        self.assertIn(partial.decode(),log)
        self.assertIn("\nTimed out",log)

    def test_launch_failure_and_stale_capture_refusal(self):
        result,_=self.execute("launch",FileNotFoundError("mock"))
        self.assertIsNone(result["returncode"])
        self.assertEqual(result["failure_kind"],"launch_failed")
        stale=self.folder/"stale"
        stale.mkdir()
        original=stale/"capture-0.bmp"
        original.write_bytes(b"old evidence")
        with patch.object(lab.subprocess,"run") as child:
            with self.assertRaisesRegex(lab.LabError,"already contains"):
                lab.native_run(Path("mock.exe"),stale)
            child.assert_not_called()
        self.assertEqual(original.read_bytes(),b"old evidence")


class SuiteEvidenceTests(unittest.TestCase):
    def test_suite_retains_native_failure_receipt(self):
        from types import SimpleNamespace
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/"suite"
            manifest=out/"pixel"/"manifest.json"
            args=SimpleNamespace(output=str(out),modules="pixel",backend="d3d12",
                                 seed=1,exe="mock.exe",physics_exe=None,json=True)
            with patch.object(lab,"native_path",return_value=Path("mock.exe")),patch.object(
                    lab,"module_run",side_effect=lab.NativeRunError("showcase","d3d12","timeout",124,manifest)):
                with redirect_stdout(io.StringIO()) as stdout,redirect_stderr(io.StringIO()):
                    self.assertEqual(lab.run_suite(args),1)
                result=json.loads(stdout.getvalue())
                self.assertEqual(result["modules"]["pixel"]["failure_kind"],"timeout")
                self.assertEqual(result["modules"]["pixel"]["manifest"],str(manifest))
                self.assertEqual(result["modules"]["pixel"]["status"],"ERROR")
                self.assertEqual(json.loads((out/"summary.json").read_text())["modules"],result["modules"])
                with self.assertRaisesRegex(lab.LabError,"already contains"):
                    lab.run_suite(args)


class RhiReceiptTests(unittest.TestCase):
    def setUp(self):
        self.markers=list(lab.RHI_RECOVERY_MARKERS)

    def review(self, lines, code=0):
        return lab.review_rhi_log_text("\n".join(lines),code)

    def test_exact_wait_recovery_and_teardown_receipt(self):
        result=self.review(self.markers)
        self.assertEqual(result["status"],"PASS")
        self.assertTrue(result["ordered"])

    def test_skip_timeout_failure_and_incomplete_retirement(self):
        for lines,code,status in (
            (["note: D3D12 backend unavailable in this environment (fixture); backend suite skipped"],0,"INCOMPLETE"),
            (self.markers,124,"INCOMPLETE"),
            (self.markers,77,"INCOMPLETE"),
            (self.markers,1,"FAIL"),
            (self.markers+["FAIL: teardown fixture"],0,"FAIL"),
            (self.markers[:-1],0,"INCOMPLETE"),
            (self.markers[::-1],0,"INCOMPLETE"),
            (self.markers+self.markers[:1],0,"INCOMPLETE"),
        ):
            with self.subTest(code=code,status=status,lines=len(lines)):
                self.assertEqual(self.review(lines,code)["status"],status)

    def test_cli_is_read_only_json_without_native_execution(self):
        with tempfile.TemporaryDirectory() as tmp:
            log=Path(tmp)/"receipt.log"
            log.write_text("\n".join(self.markers+["private unrelated diagnostic"]),encoding="utf-8")
            with patch.object(sys,"argv",["black_lab.py","--verbose","review-rhi-log",
                                         str(log),"--return-code","0"]):
                with patch.object(lab.subprocess,"run") as child,redirect_stdout(io.StringIO()) as out,redirect_stderr(io.StringIO()) as err:
                    self.assertEqual(lab.main(),0)
                child.assert_not_called()
            self.assertEqual(json.loads(out.getvalue())["status"],"PASS")
            self.assertNotIn("private unrelated diagnostic",out.getvalue())
            self.assertIn("DEBUG black-lab",err.getvalue())


class GBufferPixelTests(unittest.TestCase):
    def setUp(self):
        import struct
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        # 2x2 rows aligned to 256 bytes; pixel (1,1) uses second row,
        # not contiguous offsets. Known material/resolve from the native fixture.
        values = [("<4B",(194,196,176,0)),("<4e",(-.99951171875,0,0,.90966796875)),
                  ("<f",(.978902280330658,)),("<4B",(79,80,71,255)),
                  ("<4B",(79,80,71,255))]
        for i,(fmt,pixel) in enumerate(values):
            raw = bytearray(512)
            struct.pack_into(fmt,raw,256+struct.calcsize(fmt),*pixel)
            if i==2:
                struct.pack_into("<f",raw,0,1.0)
            (self.folder/f"plane{i}.raw").write_bytes(raw)

    def test_exact_row_pitch_and_cpu_oracle(self):
        result=lab.inspect_gbuffer_pixel(self.folder,2,2,1,1)
        self.assertEqual(result["status"],"PASS")
        self.assertEqual(result["cpu_resolve_rgb"],[79,80,71])
        self.assertEqual(result["cpu_max_error"],0)
        self.assertEqual(result["forward_max_error"],0)
        self.assertTrue(result["covered"])
        self.assertEqual(result["plane_identities"]["material"]["row_pitch"],256)
        self.assertEqual(len(result["plane_identities"]["normal_roughness"]["sha256"]),64)
        self.assertIn("object_id",result["unavailable"])

    def test_background_and_forward_divergence(self):
        self.assertFalse(lab.inspect_gbuffer_pixel(self.folder,2,2,0,0)["covered"])
        p=self.folder/"plane4.raw"
        raw=bytearray(p.read_bytes())
        raw[260]=0
        p.write_bytes(raw)
        self.assertEqual(lab.inspect_gbuffer_pixel(self.folder,2,2,1,1)["status"],"FAIL")

    def test_invalid_dimension_incomplete_and_nonfinite(self):
        import struct
        with self.assertRaisesRegex(lab.LabError,"coordinate"):
            lab.inspect_gbuffer_pixel(self.folder,2,2,2,0)
        p=self.folder/"plane2.raw"
        old=p.read_bytes()
        p.write_bytes(old[:-1])
        with self.assertRaisesRegex(lab.LabError,"incomplete"):
            lab.inspect_gbuffer_pixel(self.folder,2,2,1,1)
        raw=bytearray(old)
        struct.pack_into("<f",raw,260,float("nan"))
        p.write_bytes(raw)
        with self.assertRaisesRegex(lab.LabError,"Nonfinite"):
            lab.inspect_gbuffer_pixel(self.folder,2,2,1,1)

    def test_cli_is_read_only(self):
        with patch.object(sys,"argv",["black_lab.py","gbuffer-pixel",str(self.folder),
            "--width","2","--height","2","--x","1","--y","1"]),patch.object(
                lab.subprocess,"run") as child,redirect_stdout(io.StringIO()) as out:
            self.assertEqual(lab.main(),0)
        child.assert_not_called()
        self.assertEqual(json.loads(out.getvalue())["status"],"PASS")


class HdrPixelTests(unittest.TestCase):
    def setUp(self):
        import struct
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder=Path(self.tmp.name)
        self.hdr=self.folder/"frame.hdr"
        self.rgba=self.folder/"frame.rgba"
        self.hdr.write_bytes(struct.pack("<16e",0,0,0,0,.25,.5,1,1,
                                         3,2,1,1,4,8,2,1))
        self.rgba.write_bytes(bytes(range(16)))

    def test_paired_native_layout_and_whole_frame_range(self):
        result=lab.inspect_hdr_pixel(self.hdr,self.rgba,2,2,1,1)
        self.assertEqual(result["samples"]["linear_hdr"],[4,8,2,1])
        self.assertEqual(result["samples"]["display_rgba"],[12,13,14,15])
        self.assertEqual(result["hdr_bounds"]["max"],[4,8,2,1])
        self.assertEqual(result["hdr_bounds"]["finite_pixels"],4)
        self.assertEqual(result["frame_identities"]["linear_hdr"]["sha256"],lab.sha256(self.hdr))

    def test_invalid_nonfinite_outside_selected_pixel(self):
        import struct
        raw=bytearray(self.hdr.read_bytes())
        struct.pack_into("<e",raw,0,float("inf"))
        self.hdr.write_bytes(raw)
        with self.assertRaisesRegex(lab.LabError,"Nonfinite"):
            lab.inspect_hdr_pixel(self.hdr,self.rgba,2,2,1,1)

    def test_mismatched_size_and_bounds(self):
        with self.assertRaisesRegex(lab.LabError,"coordinate"):
            lab.inspect_hdr_pixel(self.hdr,self.rgba,2,2,3,0)
        self.rgba.write_bytes(self.rgba.read_bytes()+b"0")
        with self.assertRaisesRegex(lab.LabError,"incomplete"):
            lab.inspect_hdr_pixel(self.hdr,self.rgba,2,2,1,1)

    def test_cli_no_native_execution(self):
        with patch.object(sys,"argv",["black_lab.py","hdr-pixel",str(self.hdr),str(self.rgba),
            "--width","2","--height","2","--x","1","--y","1"]),patch.object(
                lab.subprocess,"run") as child,redirect_stdout(io.StringIO()) as out:
            self.assertEqual(lab.main(),0)
        child.assert_not_called()
        self.assertEqual(json.loads(out.getvalue())["status"],"PASS")


class ArchivedReplayTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder=Path(self.tmp.name)

    def archive(self,name,mode="race",seed=12345,changed=False):
        folder=self.folder/name
        folder.mkdir()
        images=[]
        for i in range(2):
            path=folder/f"capture-{i}.bmp"
            Image.new("RGB",(4,4),(30,70,120) if not changed or i==0 else (6,9,14)).save(path)
            images.append(lab.sha256(path))
        data={"ok":True,"returncode":0,"frames":2,"backend":"d3d12","mode":mode,
              "seed":seed,"count":12,"reverse":False,"sha256":images,
              "records":[{"frame":i,"renderer_frame_serial":i+1,"image":f"capture-{i}.bmp",
                          "backend":"d3d12","mode":mode,"scene_entities":14-i} for i in range(2)]}
        manifest=folder/"manifest.json"
        manifest.write_text(json.dumps(data),encoding="utf-8")
        return manifest

    def test_exact_and_divergent_replay(self):
        a,b=self.archive("a"),self.archive("b")
        self.assertEqual(lab.review_replay_archives(a,b)["frames_verified"],4)
        self.assertEqual(lab.review_replay_archives(a,b)["status"],"PASS")
        c=self.archive("c",changed=True)
        result=lab.review_replay_archives(a,c)
        self.assertEqual(result["status"],"FAIL")
        self.assertEqual(result["different_frames"],[1])

    def test_archive_membership_hash_serial_and_parameter_guard(self):
        a,b=self.archive("a"),self.archive("b",seed=1)
        with self.assertRaisesRegex(lab.LabError,"parameters"):
            lab.review_replay_archives(a,b)
        data=json.loads(a.read_text(encoding="utf-8"))
        data["records"][1]["renderer_frame_serial"]=1
        a.write_text(json.dumps(data),encoding="utf-8")
        with self.assertRaisesRegex(lab.LabError,"serial"):
            lab.review_capture_archive(a)
        a=self.archive("tampered")
        Image.new("RGB",(4,4),(0,0,0)).save(a.parent/"capture-1.bmp")
        with self.assertRaisesRegex(lab.LabError,"hash"):
            lab.review_capture_archive(a)
        a=self.archive("extra")
        Image.new("RGB",(4,4)).save(a.parent/"capture-2.bmp")
        with self.assertRaisesRegex(lab.LabError,"membership"):
            lab.review_capture_archive(a)

    def test_causal_fixture_pixel(self):
        a=self.archive("ablation",mode="pixel_family",changed=True)
        result=lab.review_ablation_pixel(a,1,1)
        self.assertEqual(result["status"],"PASS")
        self.assertTrue(result["selected_pixel_changed"])
        self.assertEqual(result["scene_entities"],[14,13])
        self.assertEqual(result["before"],[30,70,120])
        self.assertEqual(result["after"],[6,9,14])

    def test_cli_no_native_execution(self):
        a,b=self.archive("a"),self.archive("b")
        with patch.object(sys,"argv",["black_lab.py","review-replay",str(a),str(b)]),patch.object(
                lab.subprocess,"run") as child,redirect_stdout(io.StringIO()) as out:
            self.assertEqual(lab.main(),0)
        child.assert_not_called()
        self.assertEqual(json.loads(out.getvalue())["status"],"PASS")


class LossRecoveryProtocolTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder=Path(self.tmp.name)

    def simulate(self,name,markers=True,changed=False,serial=3):
        def child(cmd,**kwargs):
            prefix=Path(cmd[3])
            for i in range(2):
                Image.new("RGB",(2,2),(10,20,30) if not changed or i==0 else (1,2,3)).save(
                    prefix.with_name(f"{prefix.name}-{i}.bmp"))
            records=[{"frame":i,"mode":"loss_recovery","backend":"vulkan","image":f"capture-{i}.bmp",
                      "renderer_frame_serial":1 if i==0 else serial} for i in range(2)]
            log=json.dumps(records[0],separators=(",",":"))+"\n"
            if markers:
                log+="BLACK_LAB_LOSS completed_fence_failure_observed\nBLACK_LAB_LOSS recovered_same_renderer\n"
            log+=json.dumps(records[1],separators=(",",":"))+"\n"
            return subprocess.CompletedProcess(cmd,0,log)
        dest=self.folder/name
        with patch.object(lab.subprocess,"run",side_effect=child):
            try:
                return lab.native_run(Path("fake.exe"),dest,mode="loss_recovery",backend="vulkan",frames=2)
            except lab.NativeRunError as exc:
                return json.loads(exc.manifest.read_text(encoding="utf-8"))

    def test_completed_fence_loss_and_exact_recovery(self):
        self.assertTrue(self.simulate("pass")["ok"])

    def test_missing_markers_mismatch_and_stale_serial_fail(self):
        for name,options,issue in (
                ("missing",{"markers":False},"loss_recovery_protocol"),
                ("changed",{"changed":True},"loss_recovery_visual_mismatch"),
                ("stale",{"serial":1},"loss_recovery_protocol")):
            with self.subTest(name=name):
                result=self.simulate(name,**options)
                self.assertFalse(result["ok"])
                self.assertIn(issue,result["protocol_issues"])


class LineageFixtureTests(unittest.TestCase):
    def setUp(self):
        import struct
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.prefix=Path(self.tmp.name)/"lineage"
        # Independent horizontal triangle span oracle for the same two known
        # vertices. Stored data uses the native 256-byte pitch contract.
        w,h=257,145
        formats=("<4B","<4e","<f","<4B","<4B","<4e","<f")
        pitches=[(w*struct.calcsize(fmt)+255)&~255 for fmt in formats]
        planes=[bytearray(p*h) for p in pitches]
        for y in range(h):
            ny=(y+.5)*2/h-1
            for x in range(w):
                nx=(x+.5)*2/w-1
                t=(ny+.8)/1.6
                red=0<=t<=1 and -.8*(1-t)<=nx<=.8*(1-t)
                green=0<=t<=1 and -.1+t<=nx<=.95-.05*t
                obj=1 if red else 2 if green else 0
                rgb=(255,0,0) if obj==1 else (0,255,0) if obj==2 else (0,0,0)
                z=(1.,.25,.5)[obj]
                values=(rgb+(255,),(.5,.5,1.,.25) if obj else (0,0,0,0),(z,),
                        tuple(round(v*(1-z)) for v in rgb)+(255,),rgb+(255 if obj else 0,),
                        (4,1,.25,1) if obj else (0,0,0,0),(z,))
                for i,(fmt,pitch,vals) in enumerate(zip(formats,pitches,values)):
                    struct.pack_into(fmt,planes[i],y*pitch+x*struct.calcsize(fmt),*vals)
        for i,raw in enumerate(planes):
            self.prefix.with_name(f"lineage_{i}.raw").write_bytes(raw)

    def test_full_fixture_and_corrupt_nonselected_pixel(self):
        result=lab.review_lineage_fixture(self.prefix,128,72)
        self.assertEqual(result["pixels_verified"],257*145)
        self.assertEqual(result["pixel"]["object_id"],1)
        self.assertEqual(result["pixel"]["linear_hdr"],[4,1,.25,1])
        self.assertGreater(result["cpu_spatial_pixels"],34000)
        p=self.prefix.with_name("lineage_4.raw")
        raw=bytearray(p.read_bytes());raw[0]=1;p.write_bytes(raw)
        with self.assertRaisesRegex(lab.LabError,"object ID"):
            lab.review_lineage_fixture(self.prefix,128,72)

    def test_missing_plane_and_outside_coordinate(self):
        with self.assertRaisesRegex(lab.LabError,"coordinate"):
            lab.review_lineage_fixture(self.prefix,257,0)
        p=self.prefix.with_name("lineage_5.raw")
        p.write_bytes(p.read_bytes()[:-1])
        with self.assertRaisesRegex(lab.LabError,"incomplete"):
            lab.review_lineage_fixture(self.prefix,0,0)


class QueueHazardReceiptTests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder=Path(self.tmp.name)

    def check_probe(self,name,code,log):
        with patch.object(lab.subprocess,"run",return_value=subprocess.CompletedProcess([],code,log)) as run:
            result=lab.queue_hazard_probe("abort",Path("fake.exe"),self.folder/name)
            self.assertEqual(run.call_args.args[0][-1],"--abort-recovery-only")
        self.assertEqual(json.loads((self.folder/name/"manifest.json").read_text()),result)
        return result

    def test_native_marker_and_failure_classification(self):
        marker=lab.QUEUE_HAZARD_CASES["abort"][1]
        cases=(("pass",0,marker,"PASS"),("skip",77,marker,"INCOMPLETE"),("error",1,marker,"FAIL"),
               ("no-marker",0,"","FAIL"),("duplicate",0,marker+"\n"+marker,"FAIL"),
               ("assert",0,marker+"\nFAIL: stale slot","FAIL"))
        for name,code,log,expected in cases:
            with self.subTest(name=name):
                self.assertEqual(self.check_probe(name,code,log)["status"],expected)


if __name__=="__main__":
    unittest.main()
