"""Stdlib-only CLI protocol and inventory regressions; no SDK/GPU/tool imports."""
import argparse
from contextlib import redirect_stdout, redirect_stderr
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))
import cli_diagnostics as diag
import check_tool_cli_contract as contract
import check_documentation
import check_repository_text


class Diagnostics(unittest.TestCase):
    def test_stderr_verbosity_and_exit(self):
        for verbose in (False, True):
            with redirect_stdout(io.StringIO()) as out, redirect_stderr(io.StringIO()) as err:
                args = diag.parse_cli(argparse.ArgumentParser(), "fixture",
                                      ["--verbose"] if verbose else [])
                self.assertEqual(args.verbose, verbose)
                with self.assertRaises(SystemExit) as exc:
                    with diag.cli_failures("fixture"):
                        raise ValueError("fixture failure")
                self.assertEqual(exc.exception.code, 1)
            self.assertEqual(out.getvalue(), "")
            self.assertIn("ERROR fixture: command failed: fixture failure", err.getvalue())
            self.assertEqual("DEBUG fixture:" in err.getvalue(), verbose)

    def test_usage_code(self):
        parser = argparse.ArgumentParser()
        parser.add_argument("--required", required=True)
        with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as exc:
            diag.parse_cli(parser, "fixture", [])
        self.assertEqual(exc.exception.code, 2)


class Inventory(unittest.TestCase):
    def test_inventory_complete(self):
        result = contract.check()
        self.assertEqual(result["issues"], [], result)
        self.assertGreaterEqual(result["count"], 404)
        self.assertGreaterEqual(result["roles"]["supported-cli"], 28)

    def test_unclassified_and_stdout_contract_violation(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tools = root / "tools"
            tools.mkdir()
            (tools / "migrated.py").write_text(
                "from cli_diagnostics import parse_cli\nparse_cli(None, 'fixture')\nprint('unexpected')\n",
                encoding="utf-8")
            (tools / "unclassified.py").write_text("pass\n", encoding="utf-8")
            (tools / "tool_cli_inventory.json").write_text(json.dumps({
                "schema": 1, "tools": {"migrated.py": {
                    "role": "supported-cli", "reason": "fixture",
                    "stdout": "none", "exit_status": "0/1/2", "stdout_print_sites": 0
                }}}), encoding="utf-8")
            errors = contract.check(root)["issues"]
            self.assertTrue(any("unclassified tool" in e for e in errors), errors)
            self.assertTrue(any("stdout result sites changed" in e for e in errors), errors)


class ActiveCli(unittest.TestCase):
    def test_documentation_failure_report(self):
        with patch.object(check_documentation, "check", return_value=(["broken fixture"], 5, 6)):
            with patch.object(sys, "argv", ["check_documentation.py", "--json", "--verbose"]):
                with redirect_stdout(io.StringIO()) as out, redirect_stderr(io.StringIO()) as err:
                    rc = check_documentation.main()
        self.assertEqual(rc, 1)
        self.assertEqual(json.loads(out.getvalue()), {"files":5,"links":6,"issues":["broken fixture"]})
        self.assertIn("ERROR documentation-check: broken fixture", err.getvalue())

    def test_repository_text_failure_report(self):
        with patch.object(check_repository_text, "check", return_value=(4,[("fixture.py","NUL")])):
            with patch.object(sys, "argv", ["check_repository_text.py", "--json"]):
                with redirect_stdout(io.StringIO()) as out, redirect_stderr(io.StringIO()) as err:
                    rc=check_repository_text.main()
        self.assertEqual(rc,1)
        self.assertEqual(json.loads(out.getvalue()),{"files":4,"issues":[{"path":"fixture.py","message":"NUL"}]})
        self.assertIn("ERROR repository-text: fixture.py: NUL",err.getvalue())

    def test_package_stdout_and_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/"standalone.zip"
            cmd=[sys.executable,"-B",str(TOOLS/"package_bvg.py"),"--verbose","--json","--output",str(out)]
            result=subprocess.run(cmd,capture_output=True,text=True,cwd=ROOT,timeout=30)
            self.assertEqual(result.returncode,0,result.stderr)
            report=json.loads(result.stdout)
            self.assertEqual(report["bytes"],out.stat().st_size)
            self.assertIn("DEBUG BVG-package:",result.stderr)
            with zipfile.ZipFile(out) as z:
                self.assertIsNone(z.testzip())
                for name in ("requirements.txt","requirements-gi.txt"):
                    self.assertEqual(z.read(name),(TOOLS/name).read_bytes())
                self.assertEqual(z.read("tools/cli_diagnostics.py"),(TOOLS/"cli_diagnostics.py").read_bytes())
            # Existing output is not overwritten; no traceback by default.
            denied=subprocess.run([sys.executable,"-B",str(TOOLS/"package_bvg.py"),
                                   "--json","--output",str(out)],capture_output=True,text=True,cwd=ROOT,timeout=30)
            self.assertEqual(denied.returncode,1)
            self.assertEqual(denied.stdout,"")
            self.assertIn("ERROR BVG-package:",denied.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
