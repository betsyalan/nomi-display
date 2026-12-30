#!/usr/bin/env python3
import argparse
import re
import sys
from pathlib import Path, PurePosixPath


class InputError(RuntimeError):
    pass


SOURCE_SUFFIXES = {".c", ".h", ".cc", ".cpp", ".cxx", ".hpp"}
EXCLUDED_PARTS = {".git", "build", "managed_components", "test", "tests"}
INCLUDE_RE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
APPS_INCLUDE_RE = re.compile(r"(?:^|/)apps/([^/]+)(?:/|$)")

CMAKE_COMMAND_RE = re.compile(r"\bidf_component_register\s*\(")
CMAKE_TOKEN_RE = re.compile(r'"(?:\\.|[^"\\])*"|[^\s()]+|[()]')
CMAKE_REQUIRE_KEYWORDS = {"REQUIRES", "PRIV_REQUIRES"}
CMAKE_STOP_KEYWORDS = CMAKE_REQUIRE_KEYWORDS | {
    "SRCS",
    "SRC_DIRS",
    "INCLUDE_DIRS",
    "LDFRAGMENTS",
    "REQUIRED_IDF_TARGETS",
    "EMBED_FILES",
    "EMBED_TXTFILES",
    "KCONFIG",
    "KCONFIG_PROJBUILD",
    "WHOLE_ARCHIVE",
}

APP_ID_LITERAL = r'"(?:today|custom|nomi|ai)"'
APP_ID_PATTERNS = [
    re.compile(rf"\b(?:strcmp|strncmp)\s*\(\s*app_id\s*,\s*{APP_ID_LITERAL}\s*\)"),
    re.compile(rf"\b(?:strcmp|strncmp)\s*\(\s*{APP_ID_LITERAL}\s*,\s*app_id\s*\)"),
    re.compile(rf"\bapp_id\s*(?:==|!=)\s*{APP_ID_LITERAL}"),
    re.compile(rf"{APP_ID_LITERAL}\s*(?:==|!=)\s*app_id\b"),
]

FORBIDDEN_PATTERNS = [
    (re.compile(r"\blua(?:L_|_)[A-Za-z0-9_]*"), "Lua runtime API"),
    (re.compile(r"\.dapp\b"), "runtime APP package (.dapp)"),
    (
        re.compile(
            r"\b(?:install_app|upload_app|uninstall_app|app_install|app_upload|app_store)\s*\("
        ),
        "runtime APP installation",
    ),
    (re.compile(r"/api/v1/snapshot\b"), "legacy control-plane endpoint"),
    (re.compile(r"X-Bridge-Token\b"), "legacy bridge token"),
    (re.compile(r"\blegacy_(?:adapter|bridge)\b"), "legacy adapter"),
    (
        re.compile(r"\b(?:dlopen|popen|execve|execvp|system)\s*\("),
        "dynamic loading or command execution",
    ),
]


def _is_within(path: Path, directory: Path) -> bool:
    try:
        path.resolve().relative_to(directory.resolve())
        return True
    except ValueError:
        return False


def _source_files(repo_root: Path) -> list[Path]:
    files: list[Path] = []
    for root_name in ("components", "main"):
        root = repo_root / root_name
        if not root.is_dir():
            continue
        for path in root.rglob("*"):
            if not path.is_file():
                continue
            rel = path.relative_to(repo_root)
            if any(part in EXCLUDED_PARTS for part in rel.parts):
                continue
            if path.name.startswith("test_") or path.stem.endswith("_test"):
                continue
            if (
                path.name == "CMakeLists.txt"
                or path.suffix == ".cmake"
                or path.suffix in SOURCE_SUFFIXES
            ):
                files.append(path)
    return sorted(
        set(files), key=lambda path: path.relative_to(repo_root).as_posix()
    )


def _strip_c_comments(text: str) -> str:
    out: list[str] = []
    i = 0
    n = len(text)
    state = "code"
    while i < n:
        char = text[i]
        if state == "code":
            if char == "/" and i + 1 < n and text[i + 1] == "/":
                i += 2
                while i < n and text[i] != "\n":
                    i += 1
                continue
            if char == "/" and i + 1 < n and text[i + 1] == "*":
                i += 2
                while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                    if text[i] == "\n":
                        out.append("\n")
                    i += 1
                i = i + 2 if i + 1 < n else n
                continue
            if char in "\"'":
                state = "string" if char == '"' else "char"
            out.append(char)
            i += 1
            continue

        out.append(char)
        quote = '"' if state == "string" else "'"
        if char == "\\" and i + 1 < n:
            out.append(text[i + 1])
            i += 2
            continue
        i += 1
        if char == quote:
            state = "code"
    return "".join(out)


def _strip_cmake_comments(text: str) -> str:
    out: list[str] = []
    for line in text.splitlines(keepends=True):
        in_string = False
        cut: int | None = None
        i = 0
        while i < len(line):
            char = line[i]
            if in_string and char == "\\":
                i += 2
                continue
            if char == '"':
                in_string = not in_string
            elif char == "#" and not in_string:
                cut = i
                break
            i += 1
        if cut is None:
            out.append(line)
        else:
            newline = ""
            if line.endswith("\r\n"):
                newline = "\r\n"
            elif line.endswith("\n"):
                newline = "\n"
            out.append(line[:cut] + newline)
    return "".join(out)


def _normalize_include(include: str) -> str:
    value = include.replace("\\", "/")
    while value.startswith("./"):
        value = value[2:]
    return value


def _has_component_name(parts: tuple[str, ...], names: set[str]) -> bool:
    for part in parts:
        for name in names:
            if part == name or part.startswith(f"{name}.") or part.startswith(f"{name}_"):
                return True
    return False


def _include_candidates(
    file_path: Path, repo_root: Path, include: str
) -> list[Path]:
    return [
        (base / include).resolve()
        for base in (file_path.parent, repo_root / "components")
    ]


def _app_include_forbidden(
    file_path: Path,
    repo_root: Path,
    include: str,
    own_app: str,
    app_ids: list[str],
) -> bool:
    normalized = _normalize_include(include)
    parts = tuple(PurePosixPath(normalized).parts)
    match = APPS_INCLUDE_RE.search(normalized)
    if match and match.group(1) != own_app:
        return True
    if _has_component_name(parts, {"app_shell", "core_control"}):
        return True

    apps_dir = repo_root / "components" / "apps"
    for candidate in _include_candidates(file_path, repo_root, normalized):
        if _is_within(candidate, repo_root / "components" / "app_shell"):
            return True
        if _is_within(candidate, repo_root / "components" / "core_control"):
            return True
        for app_id in app_ids:
            if app_id != own_app and _is_within(candidate, apps_dir / app_id):
                return True
    return False


def _core_include_forbidden(
    file_path: Path, repo_root: Path, include: str
) -> bool:
    normalized = _normalize_include(include)
    if _has_component_name(
        tuple(PurePosixPath(normalized).parts), {"app_sdk", "app_shell", "apps"}
    ):
        return True
    for candidate in _include_candidates(file_path, repo_root, normalized):
        for name in ("app_sdk", "app_shell", "apps"):
            if _is_within(candidate, repo_root / "components" / name):
                return True
    return False


def _app_shell_include_forbidden(
    file_path: Path, repo_root: Path, include: str
) -> bool:
    normalized = _normalize_include(include)
    if _has_component_name(tuple(PurePosixPath(normalized).parts), {"apps"}):
        return True
    for candidate in _include_candidates(file_path, repo_root, normalized):
        if _is_within(candidate, repo_root / "components" / "apps"):
            return True
    return False


def _cmake_command_contents(text: str) -> list[tuple[int, int]]:
    spans: list[tuple[int, int]] = []
    for match in CMAKE_COMMAND_RE.finditer(text):
        open_paren = match.end() - 1
        depth = 1
        i = open_paren + 1
        in_string = False
        while i < len(text):
            char = text[i]
            if in_string:
                if char == "\\":
                    i += 2
                    continue
                if char == '"':
                    in_string = False
            else:
                if char == '"':
                    in_string = True
                elif char == "(":
                    depth += 1
                elif char == ")":
                    depth -= 1
                    if depth == 0:
                        spans.append((open_paren + 1, i))
                        break
            i += 1
    return spans


def _app_cmake_violations(
    text: str, own_app: str, app_ids: list[str]
) -> list[tuple[int, str]]:
    violations: list[tuple[int, str]] = []
    other_apps = [app_id for app_id in app_ids if app_id != own_app]
    for start, end in _cmake_command_contents(text):
        content = text[start:end]
        tokens: list[tuple[str, bool, int]] = []
        for match in CMAKE_TOKEN_RE.finditer(content):
            raw = match.group(0)
            quoted = len(raw) >= 2 and raw.startswith('"') and raw.endswith('"')
            value = raw[1:-1] if quoted else raw
            tokens.append((value, quoted, start + match.start()))
        i = 0
        while i < len(tokens):
            value, quoted, _ = tokens[i]
            if not quoted and value in CMAKE_REQUIRE_KEYWORDS:
                j = i + 1
                while j < len(tokens):
                    dep, dep_quoted, offset = tokens[j]
                    if not dep_quoted and (
                        dep in CMAKE_STOP_KEYWORDS or dep in {"(", ")"}
                    ):
                        break
                    if dep in other_apps or dep in {
                        f"app_{app_id}" for app_id in other_apps
                    } or dep in {f"apps_{app_id}" for app_id in other_apps}:
                        line = text.count("\n", 0, offset) + 1
                        violations.append(
                            (line, f"APP depends on another APP component: {dep}")
                        )
                    j += 1
                i = j
                continue
            i += 1
    return violations


def find_violations(repo_root: Path) -> list[str]:
    repo_root = Path(repo_root).resolve()
    if not repo_root.is_dir():
        raise NotADirectoryError(str(repo_root))

    apps_dir = repo_root / "components" / "apps"
    app_ids = (
        sorted(path.name for path in apps_dir.iterdir() if path.is_dir())
        if apps_dir.is_dir()
        else []
    )
    violations: set[tuple[str, int, str]] = set()

    for path in _source_files(repo_root):
        rel_path = path.relative_to(repo_root)
        rel = rel_path.as_posix()
        parts = rel_path.parts
        is_cmake = path.name == "CMakeLists.txt" or path.suffix == ".cmake"
        try:
            original = path.read_text(encoding="utf-8")
        except (OSError, UnicodeError) as exc:
            raise InputError(f"cannot read {rel}: {exc}") from exc
        text = _strip_cmake_comments(original) if is_cmake else _strip_c_comments(original)

        own_app = (
            parts[2]
            if len(parts) >= 4 and parts[0] == "components" and parts[1] == "apps"
            else None
        )
        is_core = (
            len(parts) >= 3
            and parts[0] == "components"
            and parts[1].startswith("core_")
        )
        is_app_shell = len(parts) >= 3 and parts[0] == "main" and parts[1] == "app_shell"

        if not is_cmake:
            for lineno, line in enumerate(text.splitlines(), 1):
                match = INCLUDE_RE.match(line)
                if not match:
                    continue
                include_raw = match.group(1)
                include = _normalize_include(include_raw)
                if own_app and _app_include_forbidden(
                    path, repo_root, include_raw, own_app, app_ids
                ):
                    violations.add(
                        (rel, lineno, f"APP forbidden include: {include_raw}")
                    )
                if is_core and _core_include_forbidden(path, repo_root, include_raw):
                    violations.add((rel, lineno, f"Core forbidden include: {include_raw}"))
                if is_app_shell and _app_shell_include_forbidden(
                    path, repo_root, include_raw
                ):
                    violations.add(
                        (rel, lineno, f"app_shell forbidden include: {include_raw}")
                    )

        if is_cmake and own_app:
            for lineno, reason in _app_cmake_violations(text, own_app, app_ids):
                violations.add((rel, lineno, reason))

        if is_core or is_app_shell:
            for pattern in APP_ID_PATTERNS:
                for match in pattern.finditer(text):
                    lineno = text.count("\n", 0, match.start()) + 1
                    violations.add(
                        (rel, lineno, "forbidden pattern: APP id special-case")
                    )

        for pattern, label in FORBIDDEN_PATTERNS:
            for match in pattern.finditer(text):
                lineno = text.count("\n", 0, match.start()) + 1
                violations.add((rel, lineno, f"forbidden pattern: {label}"))

    ordered = sorted(violations, key=lambda item: (item[0], item[1], item[2]))
    return [f"{rel}:{lineno}: {reason}" for rel, lineno, reason in ordered]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check component boundaries and forbidden patterns.")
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
    print("OK: check_boundaries")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
