import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_repository_text import problems


class RepositoryTextTests(unittest.TestCase):
    def test_utf8_and_checkout_endings(self):
        self.assertEqual(problems("text \u03b1\r\n".encode(), "lf"), [])
        self.assertEqual(problems(b"@echo off\r\n", "lf"), [])

    def test_noncanonical(self):
        self.assertIn("invalid UTF-8", problems(b"\xff", "lf"))
        self.assertIn("NUL in repository text", problems(b"a\x00", "lf"))
        for eol in ("crlf", "mixed"):
            self.assertIn("non-canonical index line endings", problems(b"a", eol))


if __name__ == "__main__":
    unittest.main()
