#!/usr/bin/env python3
"""Generate the Noto Sans SC LVGL font subset used by core_ui.

The source Noto Sans SC variable font is not committed. Download it from the
URL in components/core_ui/fonts/README.md, verify the expected SHA-256, and
run this script. It instantiates Regular (400), Medium (500) and SemiBold
(600), then calls lv_font_conv 1.5.3 through npx for each UI font role.
"""

import argparse
import hashlib
import subprocess
import tempfile
from pathlib import Path

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

EXPECTED_SHA256 = (
    "a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da"
)
VARIANTS = (
    ("Regular", 400, "NotoSansSC-Regular.ttf"),
    ("Medium", 500, "NotoSansSC-Medium.ttf"),
    ("SemiBold", 600, "NotoSansSC-SemiBold.ttf"),
)
ROLES = (
    ("nomi_font_caption_14", "Medium", 14),
    ("nomi_font_body_16", "Regular", 16),
    ("nomi_font_label_bold_16", "SemiBold", 16),
    ("nomi_font_title_22", "SemiBold", 22),
    ("nomi_font_h1_36", "Medium", 36),
)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_symbols(glyphs_file: Path) -> str:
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


def main() -> int:
    repo_root = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser()
    parser.add_argument("--font", required=True,
                        help="Path to NotoSansSC[wght].ttf variable font")
    parser.add_argument("--out", default=str(repo_root / "components" /
                                             "core_ui" / "fonts"))
    parser.add_argument("--glyphs", default=str(repo_root / "components" /
                                                "core_ui" / "fonts" /
                                                "ui_glyphs.txt"))
    args = parser.parse_args()

    font_path = Path(args.font).expanduser()
    out_dir = Path(args.out)
    glyphs_file = Path(args.glyphs)
    if not font_path.is_file():
        raise SystemExit(f"source font not found: {font_path}")
    if not glyphs_file.is_file():
        raise SystemExit(f"glyph list not found: {glyphs_file}")
    actual = sha256_file(font_path)
    if actual != EXPECTED_SHA256:
        raise SystemExit(
            f"source font sha256 mismatch: expected {EXPECTED_SHA256}, got {actual}"
        )
    out_dir.mkdir(parents=True, exist_ok=True)
    symbols = load_symbols(glyphs_file)
    if not symbols:
        raise SystemExit("glyph list contains no non-ASCII characters")

    with tempfile.TemporaryDirectory(prefix="nomi-fonts-") as tmp:
        tmp_dir = Path(tmp)
        for variant, weight, filename in VARIANTS:
            font = TTFont(font_path)
            instance = instantiateVariableFont(font, {"wght": weight},
                                               inplace=True)
            instance.save(tmp_dir / filename)
            print(f"instanced {variant} ({weight}) -> {filename}")

        for name, variant, size in ROLES:
            variant_file = next(filename for v, _w, filename in VARIANTS
                                if v == variant)
            output = out_dir / f"{name}.c"
            command = [
                "npx", "--yes", "lv_font_conv@1.5.3",
                "--size", str(size),
                "--bpp", "8",
                "--format", "lvgl",
                "--no-compress",
                "--font", variant_file,
                "--range", "0x20-0x7E",
                "--symbols", symbols,
                "--lv-font-name", name,
                "--lv-include", "lvgl.h",
                "-o", f"{name}.c",
            ]
            print("running:", " ".join(command))
            subprocess.run(command, cwd=tmp_dir, check=True)
            generated = (tmp_dir / f"{name}.c").read_text(encoding="utf-8")
            output.write_text(generated.rstrip() + "\n", encoding="utf-8")
            print(f"generated {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
