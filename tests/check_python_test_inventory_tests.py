"""Regression tests for the explicit Python test-coverage inventory."""
import importlib.util
from pathlib import Path
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "tools/check_python_test_inventory.py"
spec = importlib.util.spec_from_file_location("python_test_inventory", SCRIPT)
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)
WORKFLOW = ".github/workflows/test.yml"


def inventory(scripts):
    return {"schemaVersion": 1, "scripts": scripts}


class InventoryTests(unittest.TestCase):
    def test_explicit_workflow_and_manual(self):
        scripts = {"tests/one.py": {"kind":"workflow", "reason":"CPU", "workflow":WORKFLOW},
                   "tests/two.py": {"kind":"manual","reason":"native GPU", "entry":"run locally"},
                   "tests/assets/gen.py":{"kind":"fixture-generator","reason":"offline authoring",
                                          "entry":"explicit DCC export"}}
        counts, issues = check.evaluate(set(scripts), inventory(scripts),
                                        {WORKFLOW:"run: |\n  python3 -B tests/one.py --fixture fixture"}.__getitem__)
        self.assertEqual(issues, [])
        self.assertEqual(dict(counts), {"workflow":1,"manual":1,"fixture-generator":1})

    def test_unclassified_and_stale(self):
        _, issues = check.evaluate({"tests/new.py"}, inventory({"tests/old.py":{}}), {}.__getitem__)
        self.assertEqual(len(issues),2)
        self.assertTrue(any("unclassified" in x for x in issues))
        self.assertTrue(any("stale" in x for x in issues))

    def test_comment_or_similar_filename_not_invocation(self):
        scripts={"tests/foo.py":{"kind":"workflow","reason":"CPU","workflow":WORKFLOW}}
        for text in ("# python tests/foo.py","python tests/foo.py.bak","name: python tests/foo.py"):
            with self.subTest(text=text):
                self.assertEqual(len(check.evaluate(set(scripts), inventory(scripts),
                                                    {WORKFLOW:text}.__getitem__)[1]),1)

    def test_manual_requires_reason_and_entry(self):
        _, issues = check.evaluate({"tests/foo.py"}, inventory({"tests/foo.py":{"kind":"manual"}}), {}.__getitem__)
        self.assertEqual(len(issues),2)

    def test_named_ctest_and_full_workflow(self):
        scripts={"tests/2d/foo.py":{"kind":"ctest","reason":"Linux","workflow":WORKFLOW,
             "test":"black_2d_foo","cmake":"tests/2d/CMakeLists.txt","sourceDir":"tests/2d","buildDir":"build-2d"}}
        sources={WORKFLOW:"run: cmake -S tests/2d -B build-2d -DBLACK_2D_REQUIRE_PYTHON_TESTS=ON\nrun: cmake --build build-2d --parallel 2\n"
                          "run: ctest --test-dir build-2d --no-tests=error",
                 "tests/2d/CMakeLists.txt":"add_test(NAME black_2d_foo\n"
                     '    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/foo.py" target)'}
        self.assertEqual(check.evaluate(set(scripts), inventory(scripts), sources.__getitem__)[1],[])
        original=sources[WORKFLOW]
        for flag in (" -R '^different_test$'"," -N"," --rerun-failed"," --tests-from-file=none"):
            with self.subTest(flag=flag):
                sources[WORKFLOW]=original+flag
                self.assertEqual(len(check.evaluate(set(scripts), inventory(scripts), sources.__getitem__)[1]),1)
        sources["tests/2d/CMakeLists.txt"]="# add_test(NAME black_2d_foo COMMAND foo.py)"
        self.assertEqual(len(check.evaluate(set(scripts), inventory(scripts), sources.__getitem__)[1]),2)

    def test_duplicate_keys_rejected(self):
        with self.assertRaises(ValueError):
            check.unique_object([("foo",1),("foo",2)])


if __name__=="__main__":
    unittest.main()
