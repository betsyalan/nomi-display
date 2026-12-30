import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "checks"))
import check_traceability
from support import run_main, write

HEADER = "id,kind,title,design_ref,test_ref,status,notes\n"


class CheckTraceabilityTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        write(self.root, "docs/design/01.md", "# Design\n")

    def write_table(self, rows, header=HEADER):
        write(self.root, "docs/design/traceability/registry.csv", header + "".join(rows))

    def test_accepts_valid_implemented_and_planned_rows(self):
        write(self.root, "docs/apps/today/README.md", "# Today\n")
        self.write_table([
            "REQ-1,requirement,已实现需求,docs/design/01.md;docs/apps/today/README.md,tests/test_x.py,implemented,ok\n",
            "REQ-2,design,计划需求,docs/design/01.md,,planned,\n",
        ])
        code, out, err = run_main(check_traceability, ["--repo-root", str(self.root)])
        self.assertEqual((code, out, err), (0, "OK: check_traceability\n", ""))

    def test_reports_duplicate_invalid_fields_missing_paths_and_bad_test_refs(self):
        cases = [
            ("invalid kind", "REQ-1,other,标题,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: invalid kind: other"),
            ("invalid status", "REQ-1,requirement,标题,docs/design/01.md,tests/x.py,done,\n",
             "docs/design/traceability/registry.csv:2: invalid status: done"),
            ("missing title", "REQ-1,requirement,,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: missing title"),
            ("missing id", ",requirement,标题,docs/design/01.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: missing id"),
            ("missing design ref", "REQ-1,requirement,标题,docs/design/missing.md,,planned,\n",
             "docs/design/traceability/registry.csv:2: design_ref not found: docs/design/missing.md"),
            ("implemented without test", "REQ-1,requirement,标题,docs/design/01.md,,implemented,\n",
             "docs/design/traceability/registry.csv:2: implemented entry requires test_ref"),
            ("implemented with TBD", "REQ-1,requirement,标题,docs/design/01.md,TBD,implemented,\n",
             "docs/design/traceability/registry.csv:2: implemented entry requires test_ref"),
        ]
        for name, row, expected in cases:
            with self.subTest(name=name):
                self.write_table([row])
                self.assertEqual(check_traceability.find_violations(self.root), [expected])

        self.write_table([
            "REQ-1,requirement,标题,docs/design/01.md,,planned,\n",
            "REQ-1,requirement,标题,docs/design/01.md,,planned,\n",
        ])
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability/registry.csv:3: duplicate id: REQ-1",
        ])

    def test_reports_bad_header(self):
        self.write_table(["REQ-1,requirement,标题,docs/design/01.md,,planned,\n"],
                         header="id,kind,title,design_ref,test_ref,status\n")
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability/registry.csv:1: invalid header; expected id,kind,title,design_ref,test_ref,status,notes",
        ])

    def test_reports_duplicate_ids_across_csv_files(self):
        row = "REQ-1,requirement,标题,docs/design/01.md,,planned,\n"
        write(self.root, "docs/design/traceability/a.csv", HEADER + row)
        write(self.root, "docs/design/traceability/b.csv", HEADER + row)
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability/b.csv:2: duplicate id: REQ-1",
        ])

    def test_reports_missing_directory_or_csv(self):
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability: missing traceability directory",
        ])
        write(self.root, "docs/design/traceability/README.md", "# Traceability\n")
        self.assertEqual(check_traceability.find_violations(self.root), [
            "docs/design/traceability: no CSV files",
        ])

    def test_cli_rejects_non_directory_root(self):
        code, out, err = run_main(
            check_traceability, ["--repo-root", str(self.root / "missing")]
        )
        self.assertEqual(code, 2)
        self.assertIn("error: not a directory:", err)

    def test_cli_returns_2_for_non_utf8_csv(self):
        write(
            self.root, "docs/design/traceability/registry.csv", ""
        ).write_bytes(b"\xff")
        code, out, err = run_main(check_traceability, ["--repo-root", str(self.root)])
        self.assertEqual(code, 2)
        self.assertIn("error:", err)


if __name__ == "__main__":
    unittest.main()
