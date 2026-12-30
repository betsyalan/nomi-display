#!/usr/bin/env python3
import argparse
import re
import subprocess
import sys
from pathlib import Path, PurePosixPath


CODE_EXTENSIONS = {".c", ".h", ".cc", ".cpp", ".cxx", ".hpp", ".cmake"}
EXCLUDED_PARTS = {".git", "build", "managed_components", "test", "tests"}
EXEMPTION_RE = re.compile(r"^Design-Impact:\s*none\s*[—–-]\s*(\S.*)$")
MESSAGE_PREFIX = (
    "design sync required: code changed without docs/design or docs/apps update "
    'or "Design-Impact: none — <reason>" exemption: '
)


class DocsSyncError(RuntimeError):
    pass


def is_code_path(path: str) -> bool:
    candidate = PurePosixPath(path)
    parts = candidate.parts
    if not parts or parts[0] not in {"components", "main"}:
        return False
    if not (
        candidate.name == "CMakeLists.txt" or candidate.suffix in CODE_EXTENSIONS
    ):
        return False
    if any(part in EXCLUDED_PARTS for part in parts):
        return False
    if candidate.name.startswith("test_") or candidate.stem.endswith("_test"):
        return False
    return True


def _is_design_doc(path: str) -> bool:
    candidate = PurePosixPath(path)
    return (
        len(candidate.parts) >= 3
        and candidate.parts[0] == "docs"
        and candidate.parts[1] in {"design", "apps"}
        and candidate.suffix == ".md"
    )


def _has_exemption(pr_body: str | None) -> bool:
    if not pr_body:
        return False
    for line in pr_body.splitlines():
        if EXEMPTION_RE.match(line.strip()):
            return True
    return False


def find_violations(
    repo_root: Path,
    base: str,
    head: str,
    pr_body: str | None = None,
) -> list[str]:
    repo_root = Path(repo_root)
    try:
        result = subprocess.run(
            [
                "git",
                "-c",
                "core.quotepath=false",
                "-C",
                str(repo_root),
                "diff",
                "--name-status",
                "--no-renames",
                base,
                head,
                "--",
            ],
            capture_output=True,
            text=True,
            check=True,
        )
    except subprocess.CalledProcessError as exc:
        detail = (exc.stderr or "").strip() or f"git diff exited {exc.returncode}"
        raise DocsSyncError(detail) from exc
    except OSError as exc:
        raise DocsSyncError(str(exc)) from exc

    code_paths: set[str] = set()
    design_updated = False
    for line in result.stdout.splitlines():
        if not line.strip():
            continue
        status, separator, path = line.partition("\t")
        if not separator:
            continue
        if is_code_path(path):
            code_paths.add(path)
        if status != "D" and _is_design_doc(path):
            design_updated = True

    if not code_paths or design_updated or _has_exemption(pr_body):
        return []
    return [MESSAGE_PREFIX + ", ".join(sorted(code_paths))]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Check that code changes include a design/APP doc update or exemption."
    )
    parser.add_argument("--repo-root", default=".")
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--pr-body-file")
    args = parser.parse_args(argv)

    repo_root = Path(args.repo_root)
    if not repo_root.is_dir():
        print(f"error: not a directory: {repo_root}", file=sys.stderr)
        return 2

    pr_body: str | None = None
    if args.pr_body_file:
        try:
            pr_body = Path(args.pr_body_file).read_text(encoding="utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            print(f"error: {exc}", file=sys.stderr)
            return 2

    try:
        violations = find_violations(repo_root, args.base, args.head, pr_body)
    except DocsSyncError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if violations:
        print("\n".join(violations))
        return 1
    print("OK: check_docs_sync")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
