"""Focused tests for the documentation path and code-fence checker."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_documentation import destinations, resolve, visible_lines, MOJIBAKE, render_wiki_page, render_wiki, check_wiki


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

    def test_wiki_routes_preserve_code_and_fragments(self):
        files={"wiki/README.md","wiki/Page One.md","docs/file.md","docs/a b.md"}
        dirs={".","wiki","docs"}
        text='[page](<Page One.md#heading>)\n[home](README.md)\n[docs](../docs/a%20b.md#x)\n[dir](../docs)\n[anchor](#x)\n'
        text+='[ref]: ../docs/file.md\n<a href="../docs/file.md">doc</a>\n'
        text+='<!-- [hidden](missing.md) -->\n' + chr(96)*3 + '\n[code](missing.md)\n' + chr(96)*3 + '\n'
        text+=chr(96)+'[inline](missing.md)'+chr(96)+'\n'
        out=render_wiki_page("wiki/README.md",text,files,dirs)
        self.assertIn("[page](<Page%20One#heading>)",out)
        self.assertIn("[home](Home)",out)
        self.assertIn("[docs](https://github.com/kiacoder/black-engine/blob/main/docs/a%20b.md#x)",out)
        self.assertIn("[dir](https://github.com/kiacoder/black-engine/tree/main/docs)",out)
        self.assertIn("[anchor](#x)",out)
        self.assertIn("[ref]: https://github.com/kiacoder/black-engine/blob/main/docs/file.md",out)
        self.assertIn('<a href="https://github.com/kiacoder/black-engine/blob/main/docs/file.md">',out)
        self.assertIn("[hidden](missing.md)",out)
        self.assertIn("[code](missing.md)",out)
        self.assertIn("[inline](missing.md)",out)
        with self.assertRaisesRegex(ValueError,"missing tracked link"):
            render_wiki_page("wiki/README.md","[bad](missing.md)",files,dirs)

    def test_wiki_render_and_live_routes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/"wiki").mkdir()
            (root/"docs").mkdir()
            (root/"wiki/README.md").write_text("[page](Page.md) [file](../docs/file.md)",encoding="utf-8")
            (root/"wiki/Page.md").write_text("[home](README.md)",encoding="utf-8")
            (root/"docs/file.md").touch()
            files={"wiki/README.md","wiki/Page.md","docs/file.md"}
            out=root/"out"
            with patch("check_documentation.tracked",return_value=files):
                self.assertEqual(render_wiki(root,out),2)
                self.assertEqual(check_wiki(root,out),([],2,3))
                with self.assertRaisesRegex(ValueError,"must be empty"):
                    render_wiki(root,out)
                (out/"Page.md").write_text("[bad](Home.md) [bad](../docs/file.md) [bad](Missing) [good](Home)",encoding="utf-8")
                errors,count,links=check_wiki(root,out)
                self.assertEqual((len(errors),count,links),(3,2,6))

    def test_ignored_examples_and_text(self):
        tick = chr(96)
        text = f"<!-- [a](hidden.md) -->\n{tick*3}\n[a](example.md)\n{tick*3}\n{tick}[a](inline.md){tick}\n" \
               "Heading ? corrupted\nHeading \u2014 good"
        self.assertEqual(list(destinations(text)), [])
        observed = [line for _, line in visible_lines(text) if MOJIBAKE.search(line)]
        self.assertEqual(observed, ["Heading ? corrupted"])


if __name__ == "__main__":
    unittest.main()
