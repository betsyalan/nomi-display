import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_links
from support import run_main, write


class CheckLinksTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)

    def test_accepts_valid_links_images_anchors_and_external_urls(self):
        write(self.root, "docs/b.md", "# B\n")
        write(self.root, "docs/img/pic.png", "placeholder")
        write(self.root, "docs/a.md", "\n".join([
            "[ok](b.md#part)",
            "![img](img/pic.png)",
            "[web](https://example.invalid/x)",
            "[anchor](#local)",
            "[title](b.md \"Title\")",
        ]))
        code, out, err = run_main(check_links, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_links\n", ""))

    def test_ignores_links_in_code_fences_and_inline_code(self):
        write(self.root, "docs/real.md", "# Real\n")
        write(self.root, "docs/a.md", "\n".join([
            "```md",
            "[bad](fake1.md)",
            "```",
            "`[bad](fake2.md)` and [ok](real.md)",
        ]))
        self.assertEqual(check_links.find_violations(self.root), [])

    def test_reports_broken_links_with_path_and_line(self):
        write(self.root, "docs/a.md", "\n".join([
            "# Doc",
            "[x](missing.md)",
            "![y](missing.png)",
        ]))
        self.assertEqual(check_links.find_violations(self.root), [
            "docs/a.md:2: broken link: missing.md",
            "docs/a.md:3: broken link: missing.png",
        ])
        code, out, err = run_main(check_links, ["--repo-root", str(self.root)])
        self.assertEqual(code, 1)
        self.assertIn("docs/a.md:2: broken link: missing.md", out)
        self.assertEqual(err, "")

    def test_cli_rejects_non_directory_root(self):
        missing = self.root / "missing"
        code, out, err = run_main(check_links, ["--repo-root", str(missing)])
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)

    def test_cli_returns_2_for_non_utf8_markdown(self):
        write(self.root, "docs/bad.md", "").write_bytes(b"\xff")
        code, out, err = run_main(check_links, ["--repo-root", str(self.root)])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
