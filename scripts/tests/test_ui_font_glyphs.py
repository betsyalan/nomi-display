import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FONT_DIR = ROOT / "components" / "core_ui" / "fonts"
GLYPH_FILE = FONT_DIR / "ui_glyphs.txt"
FONT_NAMES = (
    "nomi_font_caption_14",
    "nomi_font_body_16",
    "nomi_font_label_bold_16",
    "nomi_font_title_22",
    "nomi_font_h1_36",
)
OLD_FONT_NAMES = ("nomi_font_title_20", "nomi_font_h1_32")
SOURCES = (
    ROOT / "components" / "core_ui" / "src" / "ui_widgets.c",
    ROOT / "components" / "apps" / "smoke" / "src" / "smoke_app.c",
    ROOT / "main" / "app_shell" / "src" / "shell_ui.c",
)


def load_glyphs():
    chars = set()
    for line in GLYPH_FILE.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0]
        chars.update(c for c in line if not c.isspace())
    return chars


class UiFontGlyphTests(unittest.TestCase):
    def test_font_assets_and_glyph_coverage(self):
        self.assertTrue(GLYPH_FILE.exists(), f"missing {GLYPH_FILE}")
        glyphs = load_glyphs()
        required = {chr(c) for c in range(0x21, 0x7F)} | glyphs

        license_path = FONT_DIR / "OFL.txt"
        readme_path = FONT_DIR / "README.md"
        self.assertTrue(license_path.exists(), f"missing {license_path}")
        self.assertTrue(readme_path.exists(), f"missing {readme_path}")
        self.assertIn("SIL OPEN FONT LICENSE",
                      license_path.read_text(encoding="utf-8"))
        readme = readme_path.read_text(encoding="utf-8")
        self.assertIn("Noto Sans SC", readme)
        self.assertIn("OFL", readme)
        self.assertIn("8bpp", readme)

        for source in SOURCES:
            self.assertTrue(source.exists(), f"missing {source}")
            text = source.read_text(encoding="utf-8")
            missing_chars = sorted({c for c in text
                                    if ord(c) > 127 and c not in glyphs})
            self.assertEqual(
                missing_chars, [],
                f"{source.relative_to(ROOT)} uses characters missing from "
                f"ui_glyphs.txt: {''.join(missing_chars)}")

        for name in FONT_NAMES:
            path = FONT_DIR / f"{name}.c"
            self.assertTrue(path.exists(), f"missing font {path}")
            text = path.read_text(encoding="utf-8")
            self.assertIn(".bpp = 8", text)
            self.assertIn(".kern_dsc = &", text)
            self.assertNotIn(".kern_dsc = NULL", text)
            self.assertIn(f"-o {name}.c", text)
            self.assertNotIn("-o /", text)
            self.assertTrue(text.endswith("\n") and not text.endswith("\n\n"))
            found = {int(code, 16) for code in
                     re.findall(r"/\* U\+([0-9A-Fa-f]{4,6})", text)}
            missing = sorted(ord(c) for c in required if ord(c) not in found)
            self.assertEqual(
                missing, [],
                f"{name}.c missing codepoints: "
                f"{', '.join(f'U+{code:04X}' for code in missing)}")
        for old_name in OLD_FONT_NAMES:
            self.assertFalse((FONT_DIR / f"{old_name}.c").exists(),
                             f"stale font file: {old_name}.c")


if __name__ == "__main__":
    unittest.main()
