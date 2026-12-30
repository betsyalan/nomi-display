#!/usr/bin/env python3
import argparse
import subprocess
import sys
from pathlib import Path


CHECKS_DIR = Path(__file__).resolve().parent
BASE_CHECKS = [
    "check_links.py",
    "check_diagrams.py",
    "check_boundaries.py",
    "check_traceability.py",
]


def _run_check(command: list[str], repo_root: Path) -> tuple[int, str, str]:
    result = subprocess.run(
        command,
        cwd=repo_root,
        capture_output=True,
        text=True,
        check=False,
    )
    return result.returncode, result.stdout, result.stderr


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run all design guard checks.")
    parser.add_argument("--repo-root", default=".")
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--pr-body-file")
    args = parser.parse_args(argv)

    repo_root = Path(args.repo_root).resolve()
    if not repo_root.is_dir():
        print(f"error: not a directory: {args.repo_root}", file=sys.stderr)
        return 2

    commands: list[tuple[str, list[str]]] = []
    for script in BASE_CHECKS:
        commands.append(
            (
                script,
                [
                    sys.executable,
                    str(CHECKS_DIR / script),
                    "--repo-root",
                    str(repo_root),
                ],
            )
        )

    docs_command = [
        sys.executable,
        str(CHECKS_DIR / "check_docs_sync.py"),
        "--repo-root",
        str(repo_root),
        "--base",
        args.base,
        "--head",
        args.head,
    ]
    if args.pr_body_file:
        docs_command.extend(["--pr-body-file", str(Path(args.pr_body_file).resolve())])
    commands.append(("check_docs_sync.py", docs_command))

    failed: list[str] = []
    environment_error = False
    for script, command in commands:
        code, out, err = _run_check(command, repo_root)
        if code == 0:
            continue
        failed.append(script)
        environment_error = environment_error or code == 2
        print(f"FAIL {script} (exit {code})")
        if out.strip():
            print(out.rstrip())
        if err.strip():
            print(err.rstrip())

    if failed:
        print(
            f"FAILED: {len(failed)} of {len(commands)} checks failed: "
            + ", ".join(failed)
        )
        return 2 if environment_error else 1
    print(f"OK: {len(commands)} checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
