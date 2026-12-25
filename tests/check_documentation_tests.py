"""Focused tests for the documentation path and code-fence checker."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_documentation import destinations, resolve, visible_lines, MOJIBAKE


class DocumentationTests(unittest.TestCase):
    def test_local_references(self):
        text = '[a](../docs/file.md#heading)\n![alt](pic.png)\n[space](<a b.md>)\n' \
               '[ref]: ./other.md\n<img src="image.jpg">\n[outer](![a](nested.png))'
        self.assertIn((1, "../docs/file.md#heading"), list(destinations(text)))
        self.assertIn((2, "pic.png"), list(destinations(text)))
        self.assertIn((3, "a b.md"), list(destinations(text)))
        self.assertIn((4, "./other.md"), list(destinations(text)))
        self.assertIn((5, "image.jpg"), list(destinations(text)))
        self.assertEqual(resolve("wiki/page.md", "../docs/file.md#heading"), "docs/file.md")
        self.assertEqual(resolve("wiki/page.md", "a%20b.md"), "wiki/a b.md")
        self.assertIsNone(resolve("wiki/page.md", "https://example.com/a"))
        self.assertIsNone(resolve("wiki/page.md", "#heading"))

    def test_ignored_examples_and_text(self):
        tick = chr(96)
        text = f"<!-- [a](hidden.md) -->\n{tick*3}\n[a](example.md)\n{tick*3}\n{tick}[a](inline.md){tick}\n" \
               "Heading ? corrupted\nHeading \u2014 good"
        self.assertEqual(list(destinations(text)), [])
        observed = [line for _, line in visible_lines(text) if MOJIBAKE.search(line)]
        self.assertEqual(observed, ["Heading ? corrupted"])


if __name__ == "__main__":
    unittest.main()
