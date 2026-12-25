"""Verify central preview registry against the retained legacy profiles."""
import importlib.util
import os
from pathlib import Path
import re
import sys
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
