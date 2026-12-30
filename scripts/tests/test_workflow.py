import unittest
from pathlib import Path

WORKFLOW = Path(__file__).resolve().parents[2] / ".github" / "workflows" / "design-guards.yml"


class DesignGuardsWorkflowTests(unittest.TestCase):
    def test_workflow_runs_tests_and_all_checks(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        required = [
            "name: design-guards",
            "pull_request:",
            "push:",
            "branches: [main]",
            "permissions:",
            "contents: read",
            "fetch-depth: 0",
            "python3 -m unittest discover -s scripts/tests -v",
            "scripts/checks/ci_range.py",
            '--pr-base "$PR_BASE_SHA"',
            '--pr-head "$PR_HEAD_SHA"',
            '--push-before "$PUSH_BEFORE_SHA"',
            '--push-head "$PUSH_HEAD_SHA"',
            "scripts/checks/run_all.py",
            "--pr-body-file",
            "PR_BODY: ${{ github.event.pull_request.body }}",
        ]
        for item in required:
            with self.subTest(item=item):
                self.assertIn(item, text)

    def test_pr_body_is_not_directly_interpolated_into_shell(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertEqual(text.count("${{ github.event.pull_request.body }}"), 1)
        self.assertNotIn('"${{ github.event.pull_request.body }}"', text)
        self.assertIn('printf \'%s\' "$PR_BODY" > "$RUNNER_TEMP/pr-body.md"', text)


if __name__ == "__main__":
    unittest.main()
