import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_diagrams
from support import run_main, write

SVG = '<svg xmlns="http://www.w3.org/2000/svg"/>\n'


class CheckDiagramsTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)

    def test_accepts_parseable_svg_with_sibling_png(self):
        write(self.root, "docs/design/diagrams/a.svg", SVG)
        write(self.root, "docs/design/diagrams/a.png", "placeholder")
        write(self.root, "docs/apps/today/ui/explorations/b.svg", SVG)
        write(self.root, "docs/apps/today/ui/explorations/b.png", "placeholder")
        code, out, err = run_main(check_diagrams, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_diagrams\n", ""))

    def test_reports_invalid_xml_and_missing_png(self):
        write(self.root, "docs/design/diagrams/bad.svg", "<svg")
        write(self.root, "docs/design/diagrams/bad.png", "placeholder")
        write(self.root, "docs/design/diagrams/missing.svg", SVG)
        write(self.root, "docs/apps/today/ui/missing.svg", SVG)
        self.assertEqual(check_diagrams.find_violations(self.root), [
            "docs/apps/today/ui/missing.svg: missing sibling PNG",
            "docs/design/diagrams/bad.svg: invalid SVG XML",
            "docs/design/diagrams/missing.svg: missing sibling PNG",
        ])

    def test_cli_rejects_non_directory_root(self):
        code, out, err = run_main(
            check_diagrams, ["--repo-root", str(self.root / "missing")]
        )
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)

    def test_cli_returns_2_for_unreadable_svg(self):
        write(self.root, "docs/design/diagrams/a.svg", SVG)
        write(self.root, "docs/design/diagrams/a.png", "placeholder")
        with mock.patch.object(check_diagrams.ET, "parse", side_effect=OSError("denied")):
            code, out, err = run_main(check_diagrams, ["--repo-root", str(self.root)])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
