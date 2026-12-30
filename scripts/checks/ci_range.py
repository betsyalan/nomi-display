#!/usr/bin/env python3
import argparse
import subprocess
import sys
from pathlib import Path


class RangeError(RuntimeError):
    pass


def _git(repo_root: Path, *args: str, check: bool = True) -> subprocess.CompletedProcess:
    try:
        result = subprocess.run(
            ["git", "-C", str(repo_root), *args],
            capture_output=True,
            text=True,
        )
    except OSError as exc:
        raise RangeError(str(exc)) from exc
    if check and result.returncode != 0:
        detail = (result.stderr or result.stdout).strip()
        raise RangeError(detail or f"git {' '.join(args)} failed")
    return result


def _resolve_commit(repo_root: Path, ref: str) -> str:
    value = ref.strip()
    if not value or value.startswith("-"):
        raise RangeError(f"invalid ref: {ref!r}")
    result = _git(
        repo_root,
        "rev-parse",
        "--verify",
        "--quiet",
        f"{value}^{{commit}}",
        check=False,
    )
    if result.returncode != 0 or not result.stdout.strip():
        raise RangeError(f"cannot resolve commit: {ref}")
    return result.stdout.strip()


def _merge_base(repo_root: Path, base: str, head: str) -> str:
    result = _git(repo_root, "merge-base", base, head, check=False)
    if result.returncode != 0 or not result.stdout.strip():
        raise RangeError(f"cannot find merge-base for {base} and {head}")
    return result.stdout.strip().splitlines()[0]


def _empty_tree(repo_root: Path) -> str:
    return _git(repo_root, "hash-object", "-t", "tree", "/dev/null").stdout.strip()


def _is_zero(value: str) -> bool:
    return bool(value) and set(value) == {"0"}


def select_range(
    repo_root: Path,
    pr_base: str = "",
    pr_head: str = "",
    push_before: str = "",
    push_head: str = "",
) -> tuple[str, str]:
    repo_root = Path(repo_root).resolve()
    if not repo_root.is_dir():
        raise RangeError(f"not a directory: {repo_root}")

    pr_base = pr_base.strip()
    pr_head = pr_head.strip()
    if pr_base or pr_head:
        if not pr_base or not pr_head:
            raise RangeError("both PR base and head SHAs are required")
        base = _resolve_commit(repo_root, pr_base)
        head = _resolve_commit(repo_root, pr_head)
        return _merge_base(repo_root, base, head), head

    push_head = push_head.strip()
    if not push_head:
        raise RangeError("head SHA is missing")
    head = _resolve_commit(repo_root, push_head)
    push_before = push_before.strip()
    if push_before and not _is_zero(push_before):
        return _resolve_commit(repo_root, push_before), head

    parent = _git(
        repo_root,
        "rev-parse",
        "--verify",
        "--quiet",
        f"{head}^",
        check=False,
    )
    if parent.returncode == 0 and parent.stdout.strip():
        return parent.stdout.strip(), head
    return _empty_tree(repo_root), head


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Select git base/head range for CI.")
    parser.add_argument("--repo-root", default=".")
    parser.add_argument("--pr-base", default="")
    parser.add_argument("--pr-head", default="")
    parser.add_argument("--push-before", default="")
    parser.add_argument("--push-head", default="")
    args = parser.parse_args(argv)
    try:
        base, head = select_range(
            Path(args.repo_root),
            pr_base=args.pr_base,
            pr_head=args.pr_head,
            push_before=args.push_before,
            push_head=args.push_head,
        )
    except RangeError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    print(base)
    print(head)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
