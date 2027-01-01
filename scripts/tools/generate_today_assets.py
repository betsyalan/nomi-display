#!/usr/bin/env python3
"""Generate Today's private LVGL text fonts.

The source Noto Sans SC variable font is not committed. Download it from the
URL below, verify the expected SHA-256, and run this script. Noto Sans SC is
instantiated as Regular (400) and SemiBold (600); lv_font_conv 1.5.3 is called
through npx for every Today font. These fonts are private to
components/apps/today and do not change the shared core_ui font table.

Weather icons are drawn as LVGL vector shapes in src/today_view.c (following
the legacy Dotii implementation) and no longer use a private icon font.
"""

import argparse
import hashlib
import subprocess
import tempfile
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

NOTO_URL = (
    "https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/"
    "NotoSansSC%5Bwght%5D.ttf"
)
NOTO_SHA256 = (
    "a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da"
)
LV_FONT_CONV = "lv_font_conv@1.5.3"

VARIANTS = (
    ("Regular", 400, "NotoSansSC-Regular.ttf"),
    ("SemiBold", 600, "NotoSansSC-SemiBold.ttf"),
)
SYMBOL_FONTS = (
    ("today_clock_98", "SemiBold", 98, "0123456789:-"),
    ("today_seconds_26", "SemiBold", 26, "0123456789:"),
    ("today_value_40", "SemiBold", 40, "0123456789\u00b0CF.-"),
    ("today_value_34", "SemiBold", 34, "0123456789\u00b0CF.-"),
    ("today_value_24", "SemiBold", 24, "0123456789%.-"),
    ("today_value_21", "SemiBold", 21, "0123456789\u00b0CFkmhp/ .-"),
)
TEXT_FONTS = (
    ("today_small_22", "Regular", 22, False),
    ("today_small_20", "Regular", 20, True),
    ("today_small_16", "Regular", 16, False),
)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_glyphs(glyphs_file: Path) -> str:
    chars = []
    seen = set()
    for line in glyphs_file.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0]
        for char in line:
            if char.isspace() or ord(char) < 128 or char in seen:
                continue
            seen.add(char)
            chars.append(char)
    return "".join(chars)


def merge_glyphs(base: str, extra: str) -> str:
    seen = set(base)
    additions = []
    for char in extra:
        if char not in seen:
            seen.add(char)
            additions.append(char)
    return base + "".join(additions)


def c_string(text: str) -> str:
    return text.replace("\\", "\\\\").replace('"', '\\"')


def convert(tmp_dir: Path, name: str, size: int, font: str,
            extra_args: list[str]) -> str:
    command = [
        "npx", "--yes", LV_FONT_CONV,
        "--size", str(size),
        "--bpp", "8",
        "--format", "lvgl",
        "--no-compress",
        "--font", font,
        *extra_args,
        "--lv-font-name", name,
        "--lv-include", "lvgl.h",
        "-o", f"{name}.c",
    ]
    print("running:", " ".join(command))
    subprocess.run(command, cwd=tmp_dir, check=True)
    return (tmp_dir / f"{name}.c").read_text(encoding="utf-8")


def main() -> int:
    repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("--noto-font", required=True,
                        help="Path to NotoSansSC[wght].ttf variable font")
    parser.add_argument("--out", default=str(repo_root / "components" /
                                             "apps" / "today" / "fonts"))
    parser.add_argument("--glyphs", default=str(
        repo_root / "components" / "apps" / "today" / "fonts" /
        "today_glyphs.txt"))
    parser.add_argument("--location-glyphs", default=str(
        repo_root / "components" / "apps" / "today" / "fonts" /
        "today_location_glyphs.txt"))
    parser.add_argument("--glyph-header", default=str(
        repo_root / "components" / "apps" / "today" / "private_include" /
        "today_text_glyphs.h"))
    args = parser.parse_args()

    noto_path = Path(args.noto_font).expanduser()
    glyphs_file = Path(args.glyphs)
    location_glyphs_file = Path(args.location_glyphs)
    glyph_header = Path(args.glyph_header)
    out_dir = Path(args.out)
    if not noto_path.is_file():
        raise SystemExit(f"source font not found: {noto_path}")
    if not glyphs_file.is_file():
        raise SystemExit(f"glyph list not found: {glyphs_file}")
    if not location_glyphs_file.is_file():
        raise SystemExit(f"location glyph list not found: {location_glyphs_file}")
    actual_noto = sha256_file(noto_path)
    if actual_noto != NOTO_SHA256:
        raise SystemExit(
            f"Noto sha256 mismatch: expected {NOTO_SHA256}, got {actual_noto}"
        )
    base_symbols = load_glyphs(glyphs_file)
    location_symbols = load_glyphs(location_glyphs_file)
    if not base_symbols:
        raise SystemExit("glyph list contains no non-ASCII characters")
    if not location_symbols:
        raise SystemExit("location glyph list contains no non-ASCII characters")
    symbols = merge_glyphs(base_symbols, location_symbols)

    noto_cmap = TTFont(noto_path).getBestCmap()
    missing_symbols = sorted({char for char in symbols
                              if ord(char) not in noto_cmap})
    if missing_symbols:
        raise SystemExit(
            "Noto Sans SC is missing glyphs: " + "".join(missing_symbols))
    out_dir.mkdir(parents=True, exist_ok=True)
    glyph_header.parent.mkdir(parents=True, exist_ok=True)
    glyph_header.write_text(
        "#ifndef TODAY_TEXT_GLYPHS_H\n"
        "#define TODAY_TEXT_GLYPHS_H\n\n"
        "/* Generated by scripts/tools/generate_today_assets.py from\n"
        " * fonts/today_glyphs.txt + fonts/today_location_glyphs.txt. */\n"
        f'#define TODAY_TEXT_GLYPHS_UTF8 "{c_string(symbols)}"\n\n'
        "#endif\n",
        encoding="utf-8",
    )
    variant_file = {name: filename for name, _weight, filename in VARIANTS}
    with tempfile.TemporaryDirectory(prefix="nomi-today-fonts-") as tmp:
        tmp_dir = Path(tmp)
        for variant, weight, filename in VARIANTS:
            font = TTFont(noto_path)
            instance = instantiateVariableFont(font, {"wght": weight},
                                               inplace=True)
            instance.save(tmp_dir / filename)
            print(f"instanced {variant} ({weight}) -> {filename}")

        for name, variant, size, chars in SYMBOL_FONTS:
            generated = convert(tmp_dir, name, size,
                                variant_file[variant],
                                ["--symbols", chars])
            (out_dir / f"{name}.c").write_text(
                generated.rstrip() + "\n", encoding="utf-8")
            print(f"generated {out_dir / (name + '.c')}")

        for name, variant, size, with_location in TEXT_FONTS:
            font_symbols = symbols if with_location else base_symbols
            generated = convert(tmp_dir, name, size,
                                variant_file[variant],
                                ["--range", "0x20-0x7E",
                                 "--symbols", font_symbols])
            (out_dir / f"{name}.c").write_text(
                generated.rstrip() + "\n", encoding="utf-8")
            print(f"generated {out_dir / (name + '.c')}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
