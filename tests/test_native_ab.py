"""Deterministic validation of the paired timing evidence policy (no GPU)."""
import importlib.util
from pathlib import Path
import unittest
import tempfile
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location(
    "native_ab", Path(__file__).resolve().parents[1] / "tools" / "benchmark" / "native_ab.py")
assert SPEC is not None and SPEC.loader is not None
ab = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ab)


def sample(pair, p50, p95, p99):
    return {"ab": {"pair": pair}, "cpuRenderMs": {"p50": p50, "p95": p95, "p99": p99},
            "gpuFrameMs": {"p50": p50, "p95": p95, "p99": p99}}


class PairedEffectsTests(unittest.TestCase):
    def effects(self, changes):
        baseline = [sample(i, 10, 20, 30) for i in range(len(changes))]
        candidate = [sample(i, 10, 20 * (1 + d / 100), 30 * (1 + d / 100))
                     for i, d in enumerate(changes)]
        return ab.paired_effects({"baseline": baseline, "candidate": candidate}, 10)

    def test_too_few_pairs(self):
        self.assertEqual(self.effects([50, 50, 50])["cpuRenderMs"]["p95"]["status"],
                         "insufficient-pairs")

    def test_mixed_noise_is_not_a_proven_regression(self):
        self.assertEqual(self.effects([20, -20, 20, -20, 0])["cpuRenderMs"]["p95"]["status"],
                         "mixed-or-within-threshold")

    def test_repeated_regression(self):
        result = self.effects([20, 20, 20, 20, -5])
        for group in ("cpuRenderMs", "gpuFrameMs"):
            self.assertEqual(result[group]["p95"]["status"], "repeated-regression")
            self.assertEqual(result[group]["p99"]["slowerPairs"], 4)
            self.assertEqual(result[group]["p50"]["status"], "mixed-or-within-threshold")

    def test_repeated_improvement(self):
        self.assertEqual(self.effects([-15] * 5)["gpuFrameMs"]["p99"]["status"],
                         "repeated-improvement")

    def test_near_parity_not_a_speedup(self):
        self.assertEqual(self.effects([1] * 5)["gpuFrameMs"]["p95"]["status"],
                         "mixed-or-within-threshold")

    def test_mismatched_pairs_rejected(self):
        with self.assertRaisesRegex(RuntimeError, "pair order"):
            ab.paired_effects({"baseline": [sample(0, 10, 20, 30)],
                              "candidate": [sample(1, 10, 20, 30)]}, 10)



PREP_SPEC = importlib.util.spec_from_file_location(
    "prepare_native_ab", Path(__file__).resolve().parents[1] / "tools" /
    "benchmark" / "prepare_native_ab_baseline.py")
assert PREP_SPEC is not None and PREP_SPEC.loader is not None
prep = importlib.util.module_from_spec(PREP_SPEC)
PREP_SPEC.loader.exec_module(prep)


class BaselineDiagnosticsTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        (self.root / "engine").mkdir()

    def write(self, complete=False, partial=False):
        header = "std::uint64_t geometryRebuildCount=0;" if complete or partial else ""
        cpp = ("std::uint64_t geometryRebuildCount_=0;\n"
               "++geometryRebuildCount_;\n"
               "frameDiagnostics_.geometryRebuildCount=geometryRebuildCount_;")
        (self.root / "engine/renderer.h").write_text(header, encoding="utf-8")
        (self.root / "engine/renderer.cpp").write_text(cpp if complete else "", encoding="utf-8")

    def test_present_does_not_apply_patch(self):
        self.write(complete=True)
        before = [(self.root / f).read_bytes() for f in prep.ENGINE_FILES]
        with patch.object(prep, "git") as git:
            self.assertEqual(prep.prepare(self.root, self.root / "not-needed.patch"),
                             "already-present")
            git.assert_called_once_with(self.root.resolve(), "diff", "--exit-code", "HEAD", "--", "engine")
        self.assertEqual(before, [(self.root / f).read_bytes() for f in prep.ENGINE_FILES])

    def test_absent_checks_and_applies_once(self):
        self.write()
        def fake_git(root, *args):
            if args[0] == "apply" and "--check" not in args:
                self.write(complete=True)
        with patch.object(prep, "git", side_effect=fake_git) as git:
            self.assertEqual(prep.prepare(self.root, self.root / "legacy.patch"), "patched")
            self.assertEqual(git.call_count, 3)

    def test_partial_refuses_without_patch(self):
        self.write(partial=True)
        with patch.object(prep, "git") as git:
            with self.assertRaisesRegex(RuntimeError, "Partial or duplicate"):
                prep.prepare(self.root, self.root / "legacy.patch")
            git.assert_called_once()

    def test_duplicate_refuses(self):
        self.write(complete=True)
        with (self.root / "engine/renderer.cpp").open("a", encoding="utf-8") as f:
            f.write("\n++geometryRebuildCount_;")
        with self.assertRaisesRegex(RuntimeError, "Partial or duplicate"):
            prep.diagnostics_state(self.root)

    def test_present_current_renderer(self):
        self.assertEqual(prep.diagnostics_state(Path(__file__).resolve().parents[1]),
                         "present")


if __name__ == "__main__":
    unittest.main()
