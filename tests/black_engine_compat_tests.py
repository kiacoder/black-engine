#!/usr/bin/env python3
"""Offline compatibility lock and package-integrity contracts."""
from pathlib import Path
import copy
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import black_engine_compat as compat


class CompatibilityTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)
        self.source=self.root/"source"
        self.source.mkdir()
        self.baseline={"schema":1,"kind":"source","channel":"development-preview",
                       "source":{"revision":"1"*40,"tree":"2"*40,"product_version":"0.1.0",
                                 "observed_checkout_clean":True,"header_fingerprint":"3"*64,
                                 "preview_entrypoints":["engine/rhi/rhi_device.h"]},"capabilities":{}}
        self.artifacts=self.root/"artifacts"
        self.artifacts.mkdir()
        (self.artifacts/"black_engine.lib").write_bytes(b"engine-v1")
        (self.artifacts/"black_rhi.lib").write_bytes(b"rhi-v1")
        self.build={"platform":"Windows","architecture":"x64","compiler":"MSVC 18 test fixture",
                    "configuration":"Release","runtime":"static"}
        self.capabilities={"material_ranges":{"status":"verified","evidence":"fixture proof"},
                           "native_linux":{"status":"unknown"}}
        self.package=compat.package_manifest(self.baseline,self.artifacts,["black_*.lib"],self.build,self.capabilities)
        self.lock=compat.lock_manifest(self.package)

    def test_exact_source_and_dirty_refusal(self):
        with patch.object(compat,"source_manifest",return_value=self.baseline):
            result=compat.verify_lock(compat.lock_manifest(self.baseline),self.baseline,source_root=self.source)
        self.assertEqual(result["result"],"match")
        dirty=copy.deepcopy(self.baseline)
        dirty["source"]["observed_checkout_clean"]=False
        with patch.object(compat,"source_manifest",return_value=dirty):
            self.assertEqual(compat.verify_lock(compat.lock_manifest(self.baseline),self.baseline,source_root=self.source)["result"],"refused")
        with self.assertRaises(ValueError):
            compat.lock_manifest(dirty)

    def test_metadata_then_header_change(self):
        docs=copy.deepcopy(self.baseline);docs["source"]["revision"]="4"*40;docs["source"]["tree"]="5"*40
        with patch.object(compat,"source_manifest",side_effect=[self.baseline,docs]),patch.object(compat,"git",return_value=b"docs/version.md\0"):
            self.assertEqual(compat.classify(self.source,"old","new")["change"],"docs-or-storage-metadata")
        staged=copy.deepcopy(docs);staged["source"]["revision"]="6"*40;staged["source"]["header_fingerprint"]="7"*64
        with patch.object(compat,"source_manifest",side_effect=[docs,staged]),patch.object(compat,"git",return_value=b"engine/rhi/rhi_device.h\0"):
            result=compat.classify(self.source,"old","new")
        self.assertEqual(result["abi"],"coherent-rebuild-required-preview")
        self.assertEqual(result["source_api"],"unknown-additive-or-breaking")
        with patch.object(compat,"source_manifest",return_value=staged):
            self.assertEqual(compat.verify_lock(compat.lock_manifest(docs),staged,source_root=self.source)["result"],"refused")

    def test_clean_checkout_content_staged_and_untracked(self):
        for staged,untracked,working in ((False,b"",False),(True,b"",False),(False,b"a\\0",False),(False,b"",True)):
            with patch.object(compat,"git",return_value=untracked),patch.object(compat,"git_diff_dirty",side_effect=[staged,working]):
                self.assertEqual(compat.checkout_clean(self.source),not(staged or untracked or working))
        completed=subprocess.CompletedProcess([],0,b"",b"")
        with patch.object(compat.subprocess,"run",return_value=completed) as mocked:
            self.assertFalse(compat.git_diff_dirty(self.source,staged=True))
            self.assertIn("--cached",mocked.call_args.args[0])
            self.assertIn("--no-ext-diff",mocked.call_args.args[0])
            self.assertEqual(mocked.call_args.kwargs["timeout"],120)
            self.assertEqual(mocked.call_args.kwargs["env"]["GIT_OPTIONAL_LOCKS"],"0")

    def test_real_repository_readonly_metadata(self):
        current=compat.source_manifest(ROOT)
        self.assertEqual(current["channel"],"development-preview")
        self.assertTrue(current["source"]["preview_entrypoints"])
        self.assertEqual(len(current["source"]["header_fingerprint"]),64)

    def test_offline_package_and_unknown_not_abi_certified(self):
        with patch.object(compat.subprocess,"check_output",side_effect=AssertionError("package check must not run git/network")):
            result=compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts,required=["material_ranges"])
        self.assertEqual(result["result"],"match")
        self.assertEqual(result["binary_abi_compatibility"],"unknown-not-abi-tested")
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts,required=["native_linux"])["result"],"refused")
        self.assertEqual(compat.verify_lock(self.lock,self.package)["result"],"refused")

    def test_wrong_build_identity_and_mixed_libraries(self):
        candidate=copy.deepcopy(self.package)
        candidate["build"]["runtime"]="dynamic"
        self.assertEqual(compat.verify_lock(self.lock,candidate,artifact_root=self.artifacts)["result"],"refused")
        (self.artifacts/"black_rhi.lib").write_bytes(b"wrong-rhi")
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts)["result"],"refused")
        (self.artifacts/"black_rhi.lib").write_bytes(b"rhi-v1")
        (self.artifacts/"black_extra.lib").write_bytes(b"unexpected")
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts)["result"],"refused")
        (self.artifacts/"black_extra.lib").unlink()
        (self.artifacts/"black_rhi.lib").unlink()
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts)["result"],"refused")

    def test_side_by_side_rollback_without_mutation(self):
        new=self.root/"candidate"
        shutil.copytree(self.artifacts,new)
        (new/"black_rhi.lib").write_bytes(b"candidate")
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=new)["result"],"refused")
        self.assertEqual(compat.verify_lock(self.lock,self.package,artifact_root=self.artifacts)["result"],"match")
        self.assertEqual((new/"black_rhi.lib").read_bytes(),b"candidate")
        self.assertEqual((self.artifacts/"black_rhi.lib").read_bytes(),b"rhi-v1")

    def test_lock_exclusive_and_duplicate_metadata(self):
        lock_file=self.root/"lock.json"
        compat.write_new(lock_file,self.lock)
        with self.assertRaises(FileExistsError):
            compat.write_new(lock_file,self.lock)
        duplicate=self.root/"duplicate.json"
        duplicate.write_text('{"schema":1,"schema":1}',encoding="utf-8")
        with self.assertRaises(ValueError):
            compat.load(duplicate)
        malformed=copy.deepcopy(self.lock);malformed["manifest"]["source"]["revision"]="0"*40
        with self.assertRaises(ValueError):
            compat.verify_lock(malformed,self.package,artifact_root=self.artifacts)

    def test_public_cli_output_and_no_overwrite(self):
        output=self.root/"source.json"
        args=[sys.executable,"-B",str(ROOT/"tools"/"black_engine_compat.py"),"source","--repo",str(ROOT),"--output",str(output)]
        result=subprocess.run(args,capture_output=True,timeout=180)
        self.assertEqual(result.returncode,0,result.stderr.decode(errors="replace"))
        self.assertEqual(compat.load(output)["channel"],"development-preview")
        prior=output.read_bytes()
        denied=subprocess.run(args,capture_output=True,timeout=180)
        self.assertEqual(denied.returncode,2)
        self.assertEqual(output.read_bytes(),prior)

    def test_platform_patterns_and_absent_inventory(self):
        linux=self.root/"linux"
        linux.mkdir()
        (linux/"libblack_engine.a").write_bytes(b"archive")
        build={**self.build,"platform":"Linux","compiler":"GCC fixture"}
        p=compat.package_manifest(self.baseline,linux,["libblack_*.a"],build,{})
        self.assertEqual(compat.verify_lock(compat.lock_manifest(p),p,artifact_root=linux)["result"],"match")
        with self.assertRaises(ValueError):
            compat.inventory(linux,["../*.a"])
        with self.assertRaises(ValueError):
            compat.inventory(linux,["libblack_*.a","*.so"])

    def test_source_archive_offline_without_git(self):
        archive=self.root/"archive"
        archive.mkdir()
        (archive/"CMakeLists.txt").write_text("project(BlackEngine VERSION 0.1.0 LANGUAGES CXX)\n",encoding="utf-8")
        (archive/"engine").mkdir()
        (archive/"engine"/"renderer.h").write_text("preview header",encoding="utf-8")
        manifest=compat.archive_manifest(self.baseline,archive)
        lock=compat.lock_manifest(manifest)
        with patch.object(compat.subprocess,"check_output",side_effect=AssertionError("archive verification must not run git")):
            self.assertEqual(compat.verify_lock(lock,manifest,source_root=archive)["result"],"match")
        (archive/"engine"/"renderer.h").write_text("modified",encoding="utf-8")
        self.assertEqual(compat.verify_lock(lock,manifest,source_root=archive)["result"],"refused")
        (archive/"engine"/"renderer.h").write_text("preview header",encoding="utf-8")
        (archive/"extra.txt").write_text("extra",encoding="utf-8")
        self.assertEqual(compat.verify_lock(lock,manifest,source_root=archive)["result"],"refused")
        (archive/"extra.txt").unlink()
        (archive/"engine"/"renderer.h").unlink()
        self.assertEqual(compat.verify_lock(lock,manifest,source_root=archive)["result"],"refused")

    def test_archive_path_and_link_contract(self):
        for invalid in ("../outside", "/absolute", "a\\\\b", "C:drive", "nul.txt", "a?.txt", "foo/..", "foo//bar", "ends."):
            self.assertFalse(compat.safe_archive_path(invalid), invalid)
        self.assertTrue(compat.safe_archive_path("engine/rhi/device.h"))
        archive=self.root/"archive";archive.mkdir()
        (archive/"CMakeLists.txt").write_text("fixture",encoding="utf-8")
        (archive/".git").mkdir()
        with self.assertRaises(ValueError):
            compat.archive_inventory(archive)

    def test_reviewed_change_requires_evidence_migration_and_exact_revisions(self):
        after=copy.deepcopy(self.baseline);after["source"]["revision"]="8"*40;after["source"]["tree"]="9"*40
        classes={k:"unknown" for k in compat.CHANGE_VALUES}
        classes["source_api"]="additive";classes["binary_abi"]="rebuild-required";classes["serialized_format"]="breaking"
        with self.assertRaises(ValueError):
            compat.validated_review(self.baseline,after,classes,"","migration")
        with self.assertRaises(ValueError):
            compat.validated_review(self.baseline,after,classes,"review receipt","")
        review=compat.validated_review(self.baseline,after,classes,"review receipt","rebuild and migrate files")
        with patch.object(compat,"source_manifest",side_effect=[self.baseline,after]),patch.object(compat,"git",return_value=b"engine/rhi/rhi_device.h\0"):
            result=compat.classify(self.source,"old","new",review)
        self.assertEqual(result["review"]["authority"],"reviewer-declared-not-independent-certification")
        bad=copy.deepcopy(review);bad["after"]="0"*40
        with patch.object(compat,"source_manifest",side_effect=[self.baseline,after]),patch.object(compat,"git",return_value=b"engine/rhi/rhi_device.h\0"):
            with self.assertRaises(ValueError):
                compat.classify(self.source,"old","new",bad)

    def test_upstream_only_explicit_metadata_and_no_engine_replacement(self):
        from unittest.mock import MagicMock
        with patch.object(compat.urllib.request,"build_opener") as build:
            with self.assertRaises(ValueError):
                compat.upstream_status("1"*40,False)
            build.assert_not_called()
            response=MagicMock()
            response.geturl.return_value=compat.UPSTREAM
            response.read.return_value=b'{"sha":"'+b'2'*40+b'"}'
            build.return_value.open.return_value.__enter__.return_value=response
            result=compat.upstream_status("1"*40,True)
            self.assertEqual(result["result"],"different-revision-review-required")
            self.assertFalse(result["engine_downloaded"])
            self.assertFalse(result["replaced"])
            self.assertEqual(result["compatibility"],"unknown-until-qualified")
            request=build.return_value.open.call_args.args[0]
            self.assertEqual(request.full_url,compat.UPSTREAM)

    def test_additive_source_fixture_qualifies_compile_not_binary(self):
        cmake=shutil.which("cmake")
        self.assertIsNotNone(cmake)
        project=self.root/"compile-consumer";project.mkdir()
        (project/"consumer.cpp").write_text(
            '#include "preview.h"\nstruct Actor : Preview { int run() override {return 1;} };\n'
            'int consume(){Actor a;return a.run();}\n',encoding="utf-8")
        (project/"CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.24)\nproject(Consumer CXX)\n'
            'add_library(consumer STATIC consumer.cpp)\n'
            'target_include_directories(consumer PRIVATE "${HEADER_DIR}")\n',encoding="utf-8")
        for label,suffix in (("old",""),("candidate","virtual int optional() {return 0;}")):
            headers=self.root/label;headers.mkdir()
            (headers/"preview.h").write_text("struct Preview {virtual ~Preview()=default;virtual int run()=0;"+suffix+"};\n",encoding="utf-8")
            build=self.root/(label+"-build")
            cfg=subprocess.run([cmake,"-S",str(project),"-B",str(build),"-DHEADER_DIR="+str(headers)],capture_output=True,timeout=120)
            self.assertEqual(cfg.returncode,0,cfg.stderr.decode(errors="replace"))
            compilation=subprocess.run([cmake,"--build",str(build),"--config","Release"],capture_output=True,timeout=120)
            self.assertEqual(compilation.returncode,0,compilation.stderr.decode(errors="replace"))
        # This fixture demonstrated source compatibility for one consumer;
        # exact mismatched package locking still refuses a different binary.
        candidate=copy.deepcopy(self.package);candidate["build"]["compiler"]="new-toolchain"
        self.assertEqual(compat.verify_lock(self.lock,candidate,artifact_root=self.artifacts)["result"],"refused")

    def test_cmake_configure_style_guard(self):
        cmake=shutil.which("cmake")
        self.assertIsNotNone(cmake,"CMake required by CI")
        local_lock=self.root/"lock.json";candidate=self.root/"candidate.json"
        compat.write_new(local_lock,self.lock);compat.write_new(candidate,self.package)
        wrapper=self.root/"verify.cmake"
        def q(p):
            return str(p).replace("\\","/")
        wrapper.write_text(f'include("{q(ROOT/"cmake"/"BlackEngineCompatibility.cmake")}")\n'
                           f'black_engine_verify_consumer_lock(LOCK "{q(local_lock)}" CANDIDATE "{q(candidate)}" '
                           f'ARTIFACT_ROOT "{q(self.artifacts)}" PYTHON "{q(Path(sys.executable))}" REQUIRE material_ranges)\n',encoding="utf-8")
        args=[cmake,"-P",str(wrapper)]
        self.assertEqual(subprocess.run(args,capture_output=True,timeout=30).returncode,0)
        (self.artifacts/"black_rhi.lib").write_bytes(b"wrong")
        self.assertNotEqual(subprocess.run(args,capture_output=True,timeout=30).returncode,0)

    def test_cmake_build_time_guard(self):
        cmake=shutil.which("cmake")
        self.assertIsNotNone(cmake)
        local_lock=self.root/"lock.json";candidate=self.root/"candidate.json"
        compat.write_new(local_lock,self.lock);compat.write_new(candidate,self.package)
        project=self.root/"consumer";project.mkdir()
        build=self.root/"build"
        def q(p):
            return str(p).replace("\\","/")
        (project/"CMakeLists.txt").write_text(
            'cmake_minimum_required(VERSION 3.24)\nproject(Consumer NONE)\nadd_custom_target(consumer ALL)\n'
            f'include("{q(ROOT/"cmake"/"BlackEngineCompatibility.cmake")}")\n'
            f'black_engine_verify_consumer_lock(LOCK "{q(local_lock)}" CANDIDATE "{q(candidate)}" '
            f'ARTIFACT_ROOT "{q(self.artifacts)}" PYTHON "{q(Path(sys.executable))}" TARGET consumer)\n',
            encoding="utf-8")
        configured=subprocess.run([cmake,"-S",str(project),"-B",str(build)],capture_output=True,timeout=60)
        self.assertEqual(configured.returncode,0,configured.stderr.decode(errors="replace"))
        self.assertEqual(subprocess.run([cmake,"--build",str(build)],capture_output=True,timeout=60).returncode,0)
        (self.artifacts/"black_engine.lib").write_bytes(b"wrong-engine")
        self.assertNotEqual(subprocess.run([cmake,"--build",str(build)],capture_output=True,timeout=60).returncode,0)


if __name__=="__main__":
    unittest.main()
