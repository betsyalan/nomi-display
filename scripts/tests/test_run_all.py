import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import run_all
from support import commit_all, init_git_repo, run_main, write

HEADER = "id,kind,title,design_ref,test_ref,status,notes\n"


class RunAllTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name) / "repo"
        self.root.mkdir()
        init_git_repo(self.root)
        write(self.root, "README.md", "# Fixture\n")
        write(self.root, "docs/design/README.md", "# Design\n")
        write(self.root, "docs/design/traceability/registry.csv", HEADER)

    def run_all_on(self, base, head):
        return run_main(run_all, [
            "--repo-root", str(self.root), "--base", base, "--head", head,
        ])

    def test_reports_all_five_checks_pass(self):
        sha = commit_all(self.root, "clean")
        code, out, err = self.run_all_on(sha, sha)
        self.assertEqual(code, 0)
        self.assertEqual(err, "")
        self.assertIn("OK: 5 checks passed", out)
        self.assertEqual(out.count("OK: 5 checks passed"), 1)

    def test_aggregates_multiple_failures(self):
        base = commit_all(self.root, "clean")
        write(self.root, "docs/design/broken.md", "[x](missing.md)\n")
        write(self.root, "docs/design/diagrams/bad.svg", "<svg")
        head = commit_all(self.root, "broken")
        code, out, err = self.run_all_on(base, head)
        self.assertEqual(code, 1)
        self.assertIn("FAIL check_links.py (exit 1)", out)
        self.assertIn("FAIL check_diagrams.py (exit 1)", out)
        self.assertIn("docs/design/broken.md:1: broken link: missing.md", out)
        self.assertIn("docs/design/diagrams/bad.svg: invalid SVG XML", out)
        self.assertIn(
            "FAILED: 2 of 5 checks failed: check_links.py, check_diagrams.py", out
        )

    def test_missing_repo_root_returns_2(self):
        code, out, err = run_main(run_all, [
            "--repo-root", str(self.root / "missing"), "--base", "a", "--head", "b",
        ])
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)

    def test_child_environment_error_makes_aggregate_exit_2(self):
        head = commit_all(self.root, "clean")
        code, out, err = run_main(run_all, [
            "--repo-root", str(self.root),
            "--base", "no-such-ref",
            "--head", head,
        ])
        self.assertEqual(code, 2)
        self.assertIn("FAIL check_docs_sync.py (exit 2)", out)
        self.assertNotIn("OK: 5 checks passed", out)


if __name__ == "__main__":
    unittest.main()
