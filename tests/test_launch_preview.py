"""Verify central preview registry against the retained legacy profiles."""
import importlib.util
import os
from pathlib import Path
import re
import sys
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"tools"))
import launch_preview as launcher


def legacy_delta(path,seen=None):
    seen=set() if seen is None else seen
    if path in seen:raise AssertionError("recursive legacy launcher")
    seen.add(path)
    values={}
    for line in path.read_text(encoding="utf-8").splitlines():
        match=re.fullmatch(r'set "(BLACK_[A-Z0-9_]+)=([^"]*)"',line,re.I)
        if match:
            name,value=match.groups()
            values[name]=value or None
        call=re.match(r'call "%~dp0([^"]+)"',line,re.I)
        if call:values.update(legacy_delta(ROOT/call.group(1),seen))
    return values


class LaunchPreviewTests(unittest.TestCase):
    def test_all_legacy_native_profiles_retained(self):
        names=set()
        for path in ROOT.glob("run-black-horizon*.cmd"):
            name=path.stem.removeprefix("run-black-horizon").lstrip("-") or "horizon"
            names.add(name)
            self.assertEqual(legacy_delta(path),launcher.PROFILES[name],name)
        for path in ROOT.glob("run-project-horizon*.cmd"):
            name=path.stem.removeprefix("run-")
            names.add(name)
            self.assertEqual(legacy_delta(path),launcher.PROFILES[name],name)
        self.assertEqual(names,set(launcher.PROFILES)-{"foundation"})

    def test_overrides_are_specific_without_mutating_registry(self):
        delta=launcher.profile_delta("horizon","vulkan",aerial=True,nofog=True,noclouds=True)
        self.assertEqual(delta["BLACK_ENGINE_AERIAL_WORLD_SCALE"],"2500")
        self.assertEqual(delta["BLACK_ENGINE_HEIGHT_FOG"],"0")
        self.assertEqual(delta["BLACK_ENGINE_BACKEND"],"vulkan")
        self.assertIsNone(launcher.PROFILES["horizon"]["BLACK_ENGINE_AERIAL_WORLD_SCALE"])
        with self.assertRaises(ValueError):launcher.profile_delta("foundation",aerial=True)

    def test_no_implicit_adapter_or_parent_build_fallback(self):
        for name in ("project-horizon-play","project-horizon-remaster","project-horizon-cumulus"):
            self.assertNotIn("BLACK_ENGINE_GPU",launcher.profile_delta(name))
        with tempfile.TemporaryDirectory() as folder:
            parent=Path(folder)
            root=parent/"checkout"
            root.mkdir()
            sibling=parent/"black-engine-engine-only-build/native/Release/black_engine.exe"
            sibling.parent.mkdir(parents=True)
            sibling.touch()
            with patch.object(launcher,"ROOT",root):
                with self.assertRaisesRegex(ValueError,"pass --exe"):
                    launcher.find_exe()
                self.assertEqual(launcher.find_exe(str(sibling)),sibling.resolve())
                local=root/"build/Release/black_engine.exe"
                local.parent.mkdir(parents=True)
                local.touch()
                self.assertEqual(launcher.find_exe(),local.resolve())
        for path in ROOT.glob("run-*.cmd"):
            text=path.read_text(encoding="utf-8")
            self.assertNotRegex(text,r'(?im)^\s*pause\s*$')
            self.assertNotRegex(text,r'(?i)BLACK_ENGINE_GPU=nvidia')
        horizon=(ROOT/"run-project-horizon-cumulus.cmd").read_text(encoding="utf-8")
        self.assertNotRegex(horizon,r'(?i)%~dp0\.\.\\')
        self.assertNotRegex(horizon,r'(?im)^\s*start\s+')
        for name in ("run-black-horizon.cmd","run-black-horizon-h36b.cmd"):
            self.assertIn("endlocal & exit /b %rc%",(ROOT/name).read_text(encoding="utf-8"))

    def test_native_launch_preserves_adapter_and_child_exit(self):
        for profile in ("project-horizon-play","project-horizon-remaster"):
            with patch.object(sys,"argv",["launch_preview.py","--profile",profile]),patch.object(
                    launcher.sys,"platform","win32"),patch.dict(os.environ,{"BLACK_ENGINE_GPU":"intel"}),patch.object(
                    launcher,"find_exe",return_value=ROOT/"black_engine.exe"),patch.object(
                    launcher.subprocess,"run") as child:
                child.return_value.returncode=37
                self.assertEqual(launcher.main(),37)
                self.assertEqual(child.call_args.kwargs["env"]["BLACK_ENGINE_GPU"],"intel")
                self.assertEqual(child.call_args.kwargs["env"].get("BLACK_HORIZON_PLAYABLE_REMASTER"),
                                 "1" if profile.endswith("remaster") else os.environ.get("BLACK_HORIZON_PLAYABLE_REMASTER"))

    @unittest.skipUnless(os.name=="nt","Windows CMD contract")
    def test_project_cmd_propagates_real_child_exit(self):
        # Python itself is a harmless executable stub; its unknown option
        # exits 2 before running code or opening a graphics device.
        env=os.environ.copy()
        env["BLACK_ENGINE_HORIZON_EXE"]=sys.executable
        env["BLACK_ENGINE_GPU"]="intel"
        for name,args in (("run-project-horizon-cumulus.cmd","--editor"),
                          ("run-project-horizon-play.cmd","--verify"),
                          ("run-project-horizon-remaster.cmd","d3d12 --verify")):
            with self.subTest(name=name,args=args):
                cmd=f'cmd.exe /d /s /c ""{ROOT/name}" {args}"'
                result=subprocess.run(cmd,env=env,stdin=subprocess.DEVNULL,
                                      capture_output=True,timeout=15,check=False)
                self.assertEqual(result.returncode,2,result.stderr.decode(errors="replace"))

    @unittest.skipUnless(os.name=="nt","Windows CMD contract")
    def test_missing_build_fails_without_pause(self):
        with tempfile.TemporaryDirectory() as folder:
            for name in ("run-black-horizon.cmd","run-black-horizon-h36b.cmd"):
                script=Path(folder)/name
                script.write_bytes((ROOT/name).read_bytes())
                cmd=f'cmd.exe /d /s /c ""{script}""'
                result=subprocess.run(cmd,stdin=subprocess.DEVNULL,capture_output=True,
                                      timeout=15,check=False)
                self.assertEqual(result.returncode,1)

    def test_linux_native_refused_before_execution(self):
        with patch.object(sys,"argv",["launch_preview.py","--profile","horizon"]),patch.object(
                launcher.sys,"platform","linux"),patch.object(launcher.subprocess,"run") as child:
            with self.assertRaisesRegex(ValueError,"Windows only"):launcher.main()
            child.assert_not_called()

    def test_browser_dry_run_never_executes(self):
        with patch.object(sys,"argv",["launch_preview.py","--profile","webgl2","--dry-run"]),patch.object(
                launcher.subprocess,"run") as child:
            self.assertEqual(launcher.main(),0)
            child.assert_not_called()


if __name__=="__main__":
    unittest.main()
