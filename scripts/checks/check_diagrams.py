#!/usr/bin/env python3
import argparse
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


class InputError(RuntimeError):
    pass


def _svg_files(repo_root: Path) -> list[Path]:
    files: list[Path] = []
    diagrams = repo_root / "docs" / "design" / "diagrams"
    if diagrams.is_dir():
        files.extend(diagrams.rglob("*.svg"))
    apps = repo_root / "docs" / "apps"
    if apps.is_dir():
        for app in apps.iterdir():
            ui = app / "ui"
            if ui.is_dir():
                files.extend(ui.rglob("*.svg"))
    return sorted(
        (path for path in set(files) if path.is_file()),
        key=lambda path: path.relative_to(repo_root).as_posix(),
    )


def find_violations(repo_root: Path) -> list[str]:
    repo_root = Path(repo_root).resolve()
    if not repo_root.is_dir():
        raise NotADirectoryError(str(repo_root))

    violations: list[tuple[str, str]] = []
    for path in _svg_files(repo_root):
        rel = path.relative_to(repo_root).as_posix()
        try:
            ET.parse(path)
        except ET.ParseError:
            violations.append((rel, "invalid SVG XML"))
        except (OSError, UnicodeError) as exc:
            raise InputError(f"cannot read {rel}: {exc}") from exc
        if not path.with_suffix(".png").is_file():
            violations.append((rel, "missing sibling PNG"))

    violations.sort()
    return [f"{rel}: {reason}" for rel, reason in violations]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check SVG XML and sibling PNG files.")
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
    print("OK: check_diagrams")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
