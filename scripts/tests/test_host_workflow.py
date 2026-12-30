import unittest
from pathlib import Path

WORKFLOW = Path(__file__).resolve().parents[2] / ".github" / "workflows" / "host-tests.yml"


class HostTestsWorkflowTests(unittest.TestCase):
    def test_host_workflow_runs_host_c_tests(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        required = [
            "name: host-tests",
            "pull_request:",
            "push:",
            "branches: [main]",
            "permissions:",
            "contents: read",
            "cmake -S tests/host -B build/host",
            "cmake --build build/host",
            "ctest --test-dir build/host --output-on-failure",
        ]
        for item in required:
            with self.subTest(item=item):
                self.assertIn(item, text)


if __name__ == "__main__":
    unittest.main()
