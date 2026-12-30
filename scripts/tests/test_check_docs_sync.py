import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_docs_sync
from support import commit_all, init_git_repo, run_main, write

MSG = ('design sync required: code changed without docs/design or docs/apps update '
       'or "Design-Impact: none — <reason>" exemption: ')


class CheckDocsSyncTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp_root = Path(self._tmp.name)

    def new_repo(self, name="repo"):
        root = self.tmp_root / name
        root.mkdir(parents=True)
        init_git_repo(root)
        write(root, "README.md", "# Fixture\n")
        return root

    def test_code_path_definition(self):
        expected_true = [
            "components/apps/today/src/main.c",
            "components/apps/today/include/today.h",
            "main/app_shell/shell.c",
            "components/core_time/CMakeLists.txt",
            "components/core_time/extra.cmake",
            "main/a.cpp",
            "components/apps/today/src/a.hpp",
        ]
        expected_false = [
            "docs/design/01.md",
            "scripts/tests/test_x.py",
            "components/apps/today/test/test_main.c",
            "components/apps/today/tests/main.h",
            "components/apps/today/src/main_test.c",
            "main/test_shell.c",
            "components/core_time/build/generated.c",
            "sdkconfig.defaults",
            "components/core_time/README.md",
        ]
        for path in expected_true:
            with self.subTest(path=path):
                self.assertTrue(check_docs_sync.is_code_path(path))
        for path in expected_false:
            with self.subTest(path=path):
                self.assertFalse(check_docs_sync.is_code_path(path))

    def test_code_change_requires_design_doc_or_valid_exemption(self):
        root = self.new_repo()
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x;\n")
        head = commit_all(root, "code only")
        expected = [MSG + "components/apps/today/src/main.c"]
        self.assertEqual(check_docs_sync.find_violations(root, base, head), expected)
        self.assertEqual(check_docs_sync.find_violations(
            root, base, head, pr_body="Summary\n\nDesign-Impact: none — 仅调整内部变量\n"
        ), [])

        for body in [
            "Design-Impact: none —\n",
            "Design-Impact: none\n",
            "Design-Impact: none —   \n",
            "design-impact: none — reason\n",
            "Design-Impact: 无\n",
        ]:
            with self.subTest(body=body):
                self.assertEqual(check_docs_sync.find_violations(root, base, head, pr_body=body), expected)

    def test_updated_design_or_app_doc_satisfies_sync(self):
        for name, doc in [
            ("design-doc", "docs/design/01-架构.md"),
            ("app-doc", "docs/apps/today/UI设计.md"),
        ]:
            with self.subTest(doc=doc):
                root = self.new_repo(name)
                base = commit_all(root, "base")
                write(root, "components/apps/today/src/main.c", "int x;\n")
                write(root, doc, "# Updated design\n")
                head = commit_all(root, "code and design")
                self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_deleting_design_doc_does_not_count_as_sync(self):
        root = self.new_repo()
        write(root, "components/apps/today/src/main.c", "int x;\n")
        write(root, "docs/design/01-架构.md", "# Design\n")
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x = 1;\n")
        (root / "docs/design/01-架构.md").unlink()
        head = commit_all(root, "code and delete design")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [
            MSG + "components/apps/today/src/main.c",
        ])

    def test_test_files_and_test_dirs_do_not_trigger_code_sync(self):
        root = self.new_repo()
        base = commit_all(root, "base")
        write(root, "components/apps/today/test/test_main.c", "int x;\n")
        write(root, "main/test_shell.c", "int y;\n")
        write(root, "components/core_time/tests/main.h", "int z;\n")
        head = commit_all(root, "tests only")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_code_rename_triggers_and_design_doc_rename_counts(self):
        root = self.new_repo("code-rename")
        write(root, "components/apps/today/src/old.c", "int x;\n")
        base = commit_all(root, "base")
        (root / "components/apps/today/src/old.c").rename(root / "components/apps/today/src/new.c")
        head = commit_all(root, "rename code")
        self.assertEqual(len(check_docs_sync.find_violations(root, base, head)), 1)
        msg = check_docs_sync.find_violations(root, base, head)[0]
        self.assertIn("old.c", msg)
        self.assertIn("new.c", msg)

        root = self.new_repo("design-rename")
        write(root, "components/apps/today/src/main.c", "int x;\n")
        write(root, "docs/design/old.md", "# Old\n")
        base = commit_all(root, "base")
        write(root, "components/apps/today/src/main.c", "int x = 1;\n")
        (root / "docs/design/old.md").rename(root / "docs/design/new.md")
        head = commit_all(root, "code and rename design")
        self.assertEqual(check_docs_sync.find_violations(root, base, head), [])

    def test_cli_returns_2_for_invalid_git_ref(self):
        root = self.new_repo()
        write(root, "README.md", "# Changed\n")
        commit_all(root, "head")
        code, out, err = run_main(check_docs_sync, [
            "--repo-root", str(root), "--base", "no-such-ref", "--head", "HEAD"
        ])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)

    def test_cli_returns_2_for_missing_pr_body_file(self):
        root = self.new_repo()
        head = commit_all(root, "head")
        code, out, err = run_main(check_docs_sync, [
            "--repo-root", str(root), "--base", head, "--head", head,
            "--pr-body-file", str(root / "missing.md"),
        ])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
