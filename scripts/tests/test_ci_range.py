import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_docs_sync
import ci_range
from support import commit_all, init_git_repo, run_main, write


class CiRangeTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        init_git_repo(self.root)
        write(self.root, "README.md", "# Fixture\n")
        self.initial = commit_all(self.root, "initial")

    def test_pr_uses_merge_base_for_stale_branch(self):
        write(self.root, "components/apps/today/src/x.c", "int x;\n")
        write(self.root, "docs/design/feature.md", "# Feature\n")
        base_tip = commit_all(self.root, "base advances")

        subprocess.run(
            ["git", "checkout", "-q", "-b", "feature", self.initial],
            cwd=self.root,
            check=True,
        )
        write(self.root, "scripts/tool.py", "print('ok')\n")
        feature_head = commit_all(self.root, "feature script only")

        selected_base, selected_head = ci_range.select_range(
            self.root,
            pr_base=base_tip,
            pr_head=feature_head,
        )
        self.assertEqual((selected_base, selected_head), (self.initial, feature_head))
        self.assertEqual(check_docs_sync.find_violations(
            self.root, selected_base, selected_head
        ), [])
        self.assertNotEqual(check_docs_sync.find_violations(
            self.root, base_tip, selected_head
        ), [])

    def test_push_uses_before_and_head(self):
        write(self.root, "scripts/tool.py", "print('ok')\n")
        head = commit_all(self.root, "push")
        self.assertEqual(
            ci_range.select_range(
                self.root, push_before=self.initial, push_head=head
            ),
            (self.initial, head),
        )

    def test_zero_before_uses_parent_or_empty_tree(self):
        write(self.root, "scripts/tool.py", "print('ok')\n")
        head = commit_all(self.root, "second")
        self.assertEqual(
            ci_range.select_range(
                self.root, push_before="0" * 40, push_head=head
            ),
            (self.initial, head),
        )
        empty_tree = subprocess.run(
            ["git", "hash-object", "-t", "tree", "/dev/null"],
            cwd=self.root,
            check=True,
            text=True,
            capture_output=True,
        ).stdout.strip()
        self.assertEqual(
            ci_range.select_range(
                self.root, push_before="0" * 40, push_head=self.initial
            ),
            (empty_tree, self.initial),
        )

    def test_cli_outputs_range_and_reports_bad_ref(self):
        write(self.root, "scripts/tool.py", "print('ok')\n")
        head = commit_all(self.root, "second")
        code, out, err = run_main(ci_range, [
            "--repo-root", str(self.root),
            "--push-before", self.initial,
            "--push-head", head,
        ])
        self.assertEqual((code, err), (0, ""))
        self.assertEqual(out.splitlines(), [self.initial, head])

        code, out, err = run_main(ci_range, [
            "--repo-root", str(self.root),
            "--pr-base", "no-such-ref",
            "--pr-head", head,
        ])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
