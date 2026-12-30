#!/usr/bin/env python3
import argparse
import re
import sys
from pathlib import Path


LINK_RE = re.compile(r'!?\[[^\]]*\]\((<[^>]+>|[^)\s]+)(?:\s+"[^"]*")?\)')
INLINE_CODE_RE = re.compile(r"(`+)(.*?)\1")


class InputError(RuntimeError):
    pass


def _markdown_files(repo_root: Path) -> list[Path]:
    files: list[Path] = []
    for name in ("README.md", "AGENTS.md"):
        path = repo_root / name
        if path.is_file():
            files.append(path)
    docs = repo_root / "docs"
    if docs.is_dir():
        files.extend(path for path in docs.rglob("*.md") if path.is_file())
    return sorted(set(files), key=lambda path: path.relative_to(repo_root).as_posix())


def _fence_marker(line: str) -> tuple[str, int] | None:
    stripped = line.lstrip()
    for char in ("`", "~"):
        if stripped.startswith(char * 3):
            length = len(stripped) - len(stripped.lstrip(char))
            return char, length
    return None


def find_violations(repo_root: Path) -> list[str]:
    repo_root = Path(repo_root).resolve()
    if not repo_root.is_dir():
        raise NotADirectoryError(str(repo_root))

    violations: list[tuple[str, int, str]] = []
    for path in _markdown_files(repo_root):
        rel = path.relative_to(repo_root).as_posix()
        try:
            lines = path.read_text(encoding="utf-8").splitlines()
        except (OSError, UnicodeError) as exc:
            raise InputError(f"cannot read {rel}: {exc}") from exc
        fence: tuple[str, int] | None = None
        for lineno, line in enumerate(lines, 1):
            marker = _fence_marker(line)
            if fence is None:
                if marker is not None:
                    fence = marker
                    continue
            else:
                if marker is not None and marker[0] == fence[0] and marker[1] >= fence[1]:
                    fence = None
                continue

            scan = INLINE_CODE_RE.sub("", line)
            for match in LINK_RE.finditer(scan):
                target = match.group(1).strip("<>")
                if not target or target.startswith(("http://", "https://", "mailto:", "#")):
                    continue
                path_part = target.split("#", 1)[0]
                if not path_part:
                    continue
                candidate = (path.parent / path_part).resolve()
                if not candidate.exists():
                    violations.append((rel, lineno, target))

    violations.sort(key=lambda item: (item[0], item[1], item[2]))
    return [f"{rel}:{lineno}: broken link: {target}" for rel, lineno, target in violations]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check relative Markdown links and images.")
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
    print("OK: check_links")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
