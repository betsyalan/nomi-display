#!/usr/bin/env python3
import argparse
import csv
import sys
from pathlib import Path


class InputError(RuntimeError):
    pass


HEADER = ["id", "kind", "title", "design_ref", "test_ref", "status", "notes"]
KINDS = {"requirement", "design", "test"}
STATUSES = {"planned", "implemented", "deferred"}
PLACEHOLDER_TEST_REFS = {"", "tbd", "todo", "-"}


def _inside_repo(repo_root: Path, value: str) -> bool:
    if Path(value).is_absolute():
        return False
    try:
        (repo_root / value).resolve().relative_to(repo_root)
        return True
    except ValueError:
        return False


def _check_design_refs(
    repo_root: Path, value: str
) -> list[str]:
    refs = [part.strip() for part in value.split(";") if part.strip()]
    if not refs:
        return ["missing design_ref"]
    errors: list[str] = []
    for ref in refs:
        if not _inside_repo(repo_root, ref):
            errors.append(f"design_ref outside repository: {ref}")
        elif not (repo_root / ref).exists():
            errors.append(f"design_ref not found: {ref}")
    return errors


def find_violations(repo_root: Path) -> list[str]:
    repo_root = Path(repo_root).resolve()
    if not repo_root.is_dir():
        raise NotADirectoryError(str(repo_root))

    trace_dir = repo_root / "docs" / "design" / "traceability"
    if not trace_dir.is_dir():
        return ["docs/design/traceability: missing traceability directory"]
    csv_files = sorted(
        (path for path in trace_dir.glob("*.csv") if path.is_file()),
        key=lambda path: path.relative_to(repo_root).as_posix(),
    )
    if not csv_files:
        return ["docs/design/traceability: no CSV files"]

    violations: list[tuple[str, int, str]] = []
    seen_ids: set[str] = set()
    for path in csv_files:
        rel = path.relative_to(repo_root).as_posix()
        try:
            with path.open(encoding="utf-8", newline="") as handle:
                rows = list(csv.reader(handle))
        except (OSError, UnicodeError, csv.Error) as exc:
            raise InputError(f"cannot read {rel}: {exc}") from exc
        if not rows or rows[0] != HEADER:
            violations.append(
                (rel, 1, f"invalid header; expected {','.join(HEADER)}")
            )
            continue

        for lineno, row in enumerate(rows[1:], 2):
            if len(row) != len(HEADER):
                violations.append(
                    (
                        rel,
                        lineno,
                        f"invalid field count: {len(row)}; expected {len(HEADER)}",
                    )
                )
            values = row + [""] * (len(HEADER) - len(row))
            record = dict(zip(HEADER, values))
            entry_id = record["id"].strip()
            title = record["title"].strip()
            kind = record["kind"].strip()
            status = record["status"].strip()

            if not entry_id:
                violations.append((rel, lineno, "missing id"))
            elif entry_id in seen_ids:
                violations.append((rel, lineno, f"duplicate id: {entry_id}"))
            if entry_id:
                seen_ids.add(entry_id)
            if not title:
                violations.append((rel, lineno, "missing title"))
            if kind not in KINDS:
                violations.append((rel, lineno, f"invalid kind: {kind}"))
            if status not in STATUSES:
                violations.append((rel, lineno, f"invalid status: {status}"))

            for error in _check_design_refs(repo_root, record["design_ref"]):
                violations.append((rel, lineno, error))
            if status == "implemented" and (
                record["test_ref"].strip().lower() in PLACEHOLDER_TEST_REFS
            ):
                violations.append(
                    (rel, lineno, "implemented entry requires test_ref")
                )

    violations.sort(key=lambda item: (item[0], item[1], item[2]))
    return [f"{rel}:{lineno}: {reason}" for rel, lineno, reason in violations]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check design traceability CSV files.")
    parser.add_argument("--repo-root", default=".")
    args = parser.parse_args(argv)
    repo_root = Path(args.repo_root)
    if not repo_root.is_dir():
        print(f"error: not a directory: {repo_root}", file=sys.stderr)
        return 2
    try:
        violations = find_violations(repo_root)
    except InputError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    if violations:
        print("\n".join(violations))
        return 1
    print("OK: check_traceability")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
