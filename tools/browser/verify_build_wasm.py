#!/usr/bin/env python3
"""Regression for SDK archives containing launchers for multiple hosts."""
import os
from pathlib import Path
import unittest
from unittest.mock import patch

from build_wasm import compiler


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


if __name__ == "__main__":
    unittest.main()
