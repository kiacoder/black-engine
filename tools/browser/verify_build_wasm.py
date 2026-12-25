#!/usr/bin/env python3
"""Regression for SDK archives containing launchers for multiple hosts."""
import os
from pathlib import Path
import unittest
from subprocess import CompletedProcess
from unittest.mock import patch

from build_wasm import ROOT, compiler, syntax_failures


class CompilerSelectionTests(unittest.TestCase):
    def setUp(self):
        self.sdk = Path.cwd()
        self.base = self.sdk / "upstream" / "emscripten"

    def test_select_host_launcher_from_mixed_archive(self):
        files = {"em++", "em++.exe", "em++.bat"}
        with patch.object(Path, "is_file", lambda p: p.name in files), \
             patch("os.access", return_value=True):
            expected = "em++.exe" if os.name == "nt" else "em++"
            self.assertEqual(Path(compiler(self.sdk)).name, expected)

    @unittest.skipIf(os.name == "nt", "POSIX-only executable check")
    def test_reject_foreign_launchers_and_nonexecutable_posix(self):
        with patch.object(Path, "is_file", lambda p: p.name in {"em++.exe", "em++.bat"}):
            with self.assertRaises(SystemExit):
                compiler(self.sdk)
        with patch.object(Path, "is_file", return_value=True), patch("os.access", return_value=False):
            with self.assertRaises(SystemExit):
                compiler(self.sdk)

    @unittest.skipUnless(os.name == "nt", "Windows batch fallback")
    def test_batch_fallback(self):
        with patch.object(Path, "is_file", lambda p: p.name in {"em++", "em++.bat"}):
            self.assertEqual(Path(compiler(self.sdk)).name, "em++.bat")

    def test_path_search_is_host_specific(self):
        expected = "em++.exe" if os.name == "nt" else "em++"
        with patch("shutil.which", return_value=str(self.base / expected)) as which:
            self.assertEqual(Path(compiler(None)).name, expected)
            which.assert_called_once_with(expected)


    def test_syntax_diagnostic_checks_every_source(self):
        names = ["engine/first.cpp", "engine/second.cpp", "engine/third.cpp"]
        paths = [str(ROOT / name) for name in names]
        with patch("subprocess.run", side_effect=[
            CompletedProcess([], 1), CompletedProcess([], 0), CompletedProcess([], 2)
        ]) as run:
            failures = syntax_failures(["em++", "-std=c++23"], paths)
            self.assertEqual([Path(f).as_posix() for f in failures], [names[0], names[2]])
            self.assertEqual(run.call_count, 3)
            for path, call in zip(paths, run.call_args_list):
                self.assertEqual(call.args[0], ["em++", "-std=c++23", "-fsyntax-only", path])
                self.assertFalse(call.kwargs["check"])


if __name__ == "__main__":
    unittest.main()
