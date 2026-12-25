"""Focused tests for tracked repository storage accounting and growth policy."""
import importlib.util
import io
from pathlib import Path
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).resolve().parents[1] / "tools/check_repository_storage.py"
spec = importlib.util.spec_from_file_location("repository_storage", SCRIPT)
storage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(storage)
OID_A = "a" * 40
OID_B = "b" * 40
OID_C = "c" * 40
LARGE = storage.LARGE_BLOB


def manifest(*exceptions, tracked=20 * LARGE, payload=20 * LARGE,
             research=20 * LARGE, shader=20 * LARGE, reviewed=None):
    return {"schemaVersion": 2, "thresholdBytes": LARGE,
            "budgets": {"trackedBytes": tracked, "payloadBytes": payload,
                        "researchBytes": research, "shaderBytes": shader},
            "exceptions": list(exceptions),
            "reviewedPayloads": reviewed if reviewed is not None else
            {x["path"]: [x["oid"], x["bytes"]] for x in exceptions
             if storage.payload_path(x["path"])}}


def exception(path, oid=OID_A, size=LARGE):
    return {"path": path, "oid": oid, "bytes": size, "reason": "reviewed fixture"}


class StorageTests(unittest.TestCase):
    def test_exact_exception_and_distinct_storage(self):
        rows = [("asset.png", OID_A, LARGE), ("copy.png", OID_A, LARGE)]
        stats, issues = storage.check(rows, manifest(exception("asset.png")))
        self.assertEqual(stats["trackedBytes"], 2 * LARGE)
        self.assertEqual(stats["distinctBlobBytes"], LARGE)
        self.assertEqual(stats["payloadBytes"], 2 * LARGE)
        self.assertEqual(len(issues), 2)
        self.assertTrue(any("unapproved large blob: copy.png" in x for x in issues))
        self.assertTrue(any("unapproved payload" in x and "copy.png" in x for x in issues))

    def test_changed_blob_rejected_even_same_size(self):
        _, issues = storage.check([("large.bin", OID_B, LARGE)],
                                  manifest(exception("large.bin")))
        self.assertEqual(len(issues), 2)
        self.assertTrue(all("identity changed" in x for x in issues))

    def test_exact_exception_passes_and_removed_or_reduced_allowed(self):
        allowed = manifest(exception("large.cpp"))
        for rows in ([("large.cpp", OID_A, LARGE)], [],
                     [("large.cpp", OID_B, LARGE - 1)]):
            with self.subTest(rows=rows):
                self.assertEqual(storage.check(rows, allowed)[1], [])

    def test_aggregate_budgets_catch_small_payload_growth(self):
        rows = [("research/paper.pdf", OID_A, LARGE - 1),
                ("engine/shaders/generated/shader.h", OID_B, LARGE - 1),
                ("other.png", OID_C, LARGE - 1)]
        stats, issues = storage.check(rows, manifest(
            tracked=2 * LARGE, payload=LARGE, research=10, shader=10,
            reviewed={p:[o,n] for p,o,n in rows}))
        self.assertEqual(stats["largeFiles"], 0)
        self.assertEqual(len(issues), 4)
        for key in storage.BUDGET_KEYS:
            self.assertTrue(any(key in issue for issue in issues))

    def test_all_payloads_require_exact_review_even_when_small(self):
        rows = [("asset.png", OID_A, 17), ("model.gltf", OID_B, 32),
                ("engine/shaders/generated/compact.h", OID_C, 42)]
        _, issues = storage.check(rows, manifest())
        self.assertEqual(len(issues), 3)
        approved = manifest(reviewed={p:[o,n] for p,o,n in rows})
        self.assertEqual(storage.check(rows, approved)[1], [])
        replacement = [("asset.png", OID_B, 17)] + rows[1:]
        self.assertIn("payload identity changed", storage.check(replacement, approved)[1][0])
        duplicate = rows + [("engine/shaders/generated/duplicate.h", OID_C, 42)]
        self.assertEqual(len(storage.check(duplicate, approved)[1]), 1)
        self.assertIn("duplicate.h", storage.check(duplicate, approved)[1][0])
        duplicate_elsewhere = rows + [("other/copied.txt", OID_C, 42)]
        self.assertIn("other/copied.txt", storage.check(duplicate_elsewhere, approved)[1][0])
        self.assertEqual(storage.check(rows[:2], approved)[1], [])
        self.assertEqual(storage.review_plan(rows[:2], approved, set())["unusedPayloadIdentities"],
                         ["engine/shaders/generated/compact.h"])

    def test_unknown_binary_and_text_pointer_replacement(self):
        rows = [("fixture.custom", OID_A, 11)]
        self.assertIn("unapproved payload", storage.check(rows, manifest(), {OID_A})[1][0])
        approved = manifest(reviewed={"fixture.custom": [OID_A,11]})
        self.assertEqual(storage.check(rows, approved, {OID_A})[1], [])
        replaced = [("fixture.custom", OID_B, 11)]
        self.assertIn("payload identity changed", storage.check(replaced, approved, set())[1][0])

    def test_binary_stream_classifies_full_content(self):
        valid = b"a"*65535 + "\u00e9".encode("utf-8")
        for data, expected in ((valid,False),(b"a"*65536+b"\x00",True),
                               (b"a"*65536+b"\xff",True),(b"\xc3",True),(b"",False)):
            with self.subTest(expected=expected, size=len(data)):
                self.assertEqual(storage.binary_stream(io.BytesIO(data),len(data)), expected)
        with self.assertRaises(ValueError):
            storage.binary_stream(io.BytesIO(b"x"),2)

    def test_malformed_manifest_rejected(self):
        with self.assertRaises(ValueError):
            storage.unique_json_object([("duplicate", 1), ("duplicate", 2)])
        dup = exception("large.bin")
        with self.assertRaises(ValueError):
            storage.check([], manifest(dup, dup))
        missing_reason = dict(dup, reason="")
        with self.assertRaises(ValueError):
            storage.check([], manifest(missing_reason))
        with self.assertRaises(ValueError):
            storage.check([], manifest(reviewed={"bad.bin": ["invalid",1]}))

    def test_tree_and_index_parse_paths_with_spaces_and_skip_submodule(self):
        with patch.object(storage, "git", side_effect=[
                (OID_A + "\n").encode(),
                (f"100644 blob {OID_B} 17\tpath with spaces.bin\0"
                 f"160000 commit {OID_C} -\tsubmodule\0").encode()]):
            self.assertEqual(storage.tree_rows("HEAD"),
                             [("path with spaces.bin", OID_B, 17)])
        with patch.object(storage, "git", side_effect=[
                (f"100644 {OID_B} 0\tpath with spaces.bin\0"
                 f"160000 {OID_C} 0\tsubmodule\0").encode(),
                f"{OID_B} blob 17\n".encode()]):
            self.assertEqual(storage.index_rows(),
                             [("path with spaces.bin", OID_B, 17)])

    def test_index_rejects_conflict_and_missing_object(self):
        with patch.object(storage, "git", return_value=
                          f"100644 {OID_A} 1\tconflict\0".encode()):
            with self.assertRaises(ValueError):
                storage.index_rows()
        with patch.object(storage, "git", side_effect=[
                f"100644 {OID_A} 0\tmissing\0".encode(), f"{OID_A} missing\n".encode()]):
            with self.assertRaises(ValueError):
                storage.index_rows()


if __name__ == "__main__":
    unittest.main()
