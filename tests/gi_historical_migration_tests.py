import ast
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from upgrade_gi_live_fast import prepare_edit


class HistoricalMigrationTests(unittest.TestCase):
    def test_exact_anchors(self):
        self.assertEqual(prepare_edit("first second", "fixture", [("first", "new"), ("second", "done")]), "new done")
        for text in ("missing", "first first"):
            with self.assertRaises(ValueError):
                prepare_edit(text, "fixture", [("first", "new")])

    def test_no_dynamic_execution(self):
        for name in ("finish_gi_live_fast.py", "upgrade_gi_live_fast.py"):
            tree = ast.parse((ROOT / "tools" / name).read_text(encoding="utf-8"))
            forbidden = [n for n in ast.walk(tree) if isinstance(n, ast.Call) and isinstance(n.func, ast.Name) and n.func.id in {"exec", "eval"}]
            self.assertEqual(forbidden, [])


if __name__ == "__main__":
    unittest.main()
