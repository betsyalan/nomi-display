#!/usr/bin/env python3
"""Generate Today's private LVGL fonts and weather icon font.

The source Noto Sans SC variable font and Weather Icons font are not
committed. Download them from the URLs below, verify the expected SHA-256,
and run this script. Noto Sans SC is instantiated as Regular (400) and
SemiBold (600); lv_font_conv 1.5.3 is called through npx for every Today
font. These fonts are private to components/apps/today and do not change the
shared core_ui font table.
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
WEATHER_URL = (
    "https://raw.githubusercontent.com/erikflowers/weather-icons/master/"
    "font/weathericons-regular-webfont.ttf"
)
WEATHER_SHA256 = (
    "176bda6661f213dde47c2114d76e476ec8ca9aae07dd54f9550d2d28fe02b4fd"
)
LV_FONT_CONV = "lv_font_conv@1.5.3"

VARIANTS = (
    ("Regular", 400, "NotoSansSC-Regular.ttf"),
    ("SemiBold", 600, "NotoSansSC-SemiBold.ttf"),
)
SYMBOL_FONTS = (
    ("today_clock_98", "SemiBold", 98, "0123456789:-"),
    ("today_seconds_26", "SemiBold", 26, "0123456789:"),
    ("today_value_24", "SemiBold", 24, "0123456789\u00b0CF.-"),
    ("today_value_19", "SemiBold", 19, "0123456789%.-"),
    ("today_value_17", "SemiBold", 17, "0123456789\u00b0CFkmhp/ .-"),
)
TEXT_FONTS = (
    ("today_small_14", "Regular", 14),
    ("today_small_12", "Regular", 12),
)
ICON_FONT_NAME = "today_weather_28"
ICON_SIZE = 28
ICON_CODEPOINTS = (
    0xF00D, 0xF002, 0xF013, 0xF041, 0xF019, 0xF01A, 0xF01B,
    0xF0B5, 0xF014, 0xF0B6, 0xF021, 0xF01E, 0xF07B,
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
    parser.add_argument("--weather-font", required=True,
                        help="Path to weathericons-regular-webfont.ttf")
    parser.add_argument("--out", default=str(repo_root / "components" /
                                             "apps" / "today" / "fonts"))
    parser.add_argument("--glyphs", default=str(
        repo_root / "components" / "apps" / "today" / "fonts" /
        "today_glyphs.txt"))
    args = parser.parse_args()

    noto_path = Path(args.noto_font).expanduser()
    weather_path = Path(args.weather_font).expanduser()
    glyphs_file = Path(args.glyphs)
    out_dir = Path(args.out)
    if not noto_path.is_file():
        raise SystemExit(f"source font not found: {noto_path}")
    if not weather_path.is_file():
        raise SystemExit(f"source font not found: {weather_path}")
    if not glyphs_file.is_file():
        raise SystemExit(f"glyph list not found: {glyphs_file}")
    actual_noto = sha256_file(noto_path)
    if actual_noto != NOTO_SHA256:
        raise SystemExit(
            f"Noto sha256 mismatch: expected {NOTO_SHA256}, got {actual_noto}"
        )
    actual_weather = sha256_file(weather_path)
    if actual_weather != WEATHER_SHA256:
        raise SystemExit(
            f"Weather Icons sha256 mismatch: expected {WEATHER_SHA256}, "
            f"got {actual_weather}"
        )
    symbols = load_glyphs(glyphs_file)
    if not symbols:
        raise SystemExit("glyph list contains no non-ASCII characters")

    noto_cmap = TTFont(noto_path).getBestCmap()
    missing_symbols = sorted({char for char in symbols
                              if ord(char) not in noto_cmap})
    if missing_symbols:
        raise SystemExit(
            "Noto Sans SC is missing glyphs: " + "".join(missing_symbols))
    weather_cmap = TTFont(weather_path).getBestCmap()
    missing_icons = [hex(code) for code in ICON_CODEPOINTS
                     if code not in weather_cmap]
    if missing_icons:
        raise SystemExit(
            "Weather Icons is missing codepoints: " + ", ".join(missing_icons))

    out_dir.mkdir(parents=True, exist_ok=True)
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

        for name, variant, size in TEXT_FONTS:
            generated = convert(tmp_dir, name, size,
                                variant_file[variant],
                                ["--range", "0x20-0x7E",
                                 "--symbols", symbols])
            (out_dir / f"{name}.c").write_text(
                generated.rstrip() + "\n", encoding="utf-8")
            print(f"generated {out_dir / (name + '.c')}")

        icon_symbols = "".join(chr(code) for code in ICON_CODEPOINTS)
        generated = convert(tmp_dir, ICON_FONT_NAME, ICON_SIZE,
                            str(weather_path),
                            ["--no-kerning", "--symbols", icon_symbols])
        (out_dir / f"{ICON_FONT_NAME}.c").write_text(
            generated.rstrip() + "\n", encoding="utf-8")
        print(f"generated {out_dir / (ICON_FONT_NAME + '.c')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
