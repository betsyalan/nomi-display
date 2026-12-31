import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TODAY = ROOT / "components" / "apps" / "today"
FONT_DIR = TODAY / "fonts"
GLYPH_FILE = FONT_DIR / "today_glyphs.txt"
ASSET_SOURCES = tuple(sorted((TODAY / "src").glob("*.c")))

NOTO_SHA = "a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da"
WEATHER_SHA = "176bda6661f213dde47c2114d76e476ec8ca9aae07dd54f9550d2d28fe02b4fd"

FONT_SYMBOLS = {
    "today_clock_98": set("0123456789:-"),
    "today_seconds_26": set("0123456789:"),
    "today_value_24": set("0123456789°CF.-"),
    "today_value_19": set("0123456789%.-"),
    "today_value_17": set("0123456789°CFkmhp/ .-"),
}
SMALL_FONTS = ("today_small_14", "today_small_12")
# Noto Sans SC has kerning pairs for these subsets (they contain Latin letters
# such as "C"); lv_font_conv must keep them instead of emitting NULL.
KERNED_FONTS = {
    "today_value_24", "today_value_17", "today_small_14", "today_small_12",
}
ICON_FONT = "today_weather_28"
ICON_CODEPOINTS = {
    0xF00D, 0xF002, 0xF013, 0xF041, 0xF019, 0xF01A, 0xF01B,
    0xF0B5, 0xF014, 0xF0B6, 0xF021, 0xF01E, 0xF07B,
}


def load_glyphs():
    chars = set()
    for line in GLYPH_FILE.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0]
        chars.update(c for c in line if not c.isspace())
    return chars


def font_codepoints(text):
    return {int(code, 16)
            for code in re.findall(r"/\* U\+([0-9A-Fa-f]{4,6})", text)}


class TodayAssetTests(unittest.TestCase):
    def test_fonts_icons_glyphs_licenses_and_hashes(self):
        self.assertTrue(GLYPH_FILE.exists(), f"missing {GLYPH_FILE}")
        glyphs = load_glyphs()
        required_small = {chr(c) for c in range(0x21, 0x7F)} | glyphs
        self.assertTrue(ASSET_SOURCES, "no Today source files")

        for source in ASSET_SOURCES:
            text = source.read_text(encoding="utf-8")
            missing_chars = sorted({c for c in text
                                    if ord(c) > 127 and c not in glyphs})
            self.assertEqual(
                missing_chars, [],
                f"{source.relative_to(ROOT)} uses characters missing from "
                f"today_glyphs.txt: {''.join(missing_chars)}")

        license_noto = FONT_DIR / "OFL-NotoSansSC.txt"
        license_weather = FONT_DIR / "OFL-WeatherIcons.txt"
        readme = FONT_DIR / "README.md"
        for path in (license_noto, license_weather, readme):
            self.assertTrue(path.exists(), f"missing {path}")
        self.assertIn("SIL OPEN FONT LICENSE",
                      license_noto.read_text(encoding="utf-8"))
        self.assertIn("SIL OPEN FONT LICENSE",
                      license_weather.read_text(encoding="utf-8"))
        readme_text = readme.read_text(encoding="utf-8")
        self.assertIn("Noto Sans SC", readme_text)
        self.assertIn("Weather Icons", readme_text)
        self.assertIn("OFL", readme_text)
        self.assertIn(NOTO_SHA, readme_text)
        self.assertIn(WEATHER_SHA, readme_text)

        generator = ROOT / "scripts" / "tools" / "generate_today_assets.py"
        self.assertTrue(generator.exists(), f"missing {generator}")
        generator_text = generator.read_text(encoding="utf-8")
        self.assertIn(NOTO_SHA, generator_text)
        self.assertIn(WEATHER_SHA, generator_text)
        self.assertIn("lv_font_conv@1.5.3", generator_text)
        self.assertIn("--no-compress", generator_text)

        for name in list(FONT_SYMBOLS) + list(SMALL_FONTS) + [ICON_FONT]:
            path = FONT_DIR / f"{name}.c"
            self.assertTrue(path.exists(), f"missing font {path}")
            text = path.read_text(encoding="utf-8")
            self.assertIn(".bpp = 8", text)
            self.assertIn(f"lv_font_t {name}", text)
            self.assertIn(f"-o {name}.c", text)
            self.assertNotIn("-o /", text)
            self.assertNotIn("-o C:", text)
            self.assertTrue(text.endswith("\n") and not text.endswith("\n\n"))
            found = font_codepoints(text)
            if name in FONT_SYMBOLS:
                expected = {ord(c) for c in FONT_SYMBOLS[name]}
                self.assertTrue(expected <= found,
                                f"{name} missing {expected - found}")
                # Digit-only subsets ("0123456789:-", "0123456789:",
                # "0123456789%.-") have no kerning pairs in the source font,
                # so lv_font_conv legitimately writes NULL. Kerning must still
                # not be disabled at generation time.
                self.assertNotIn("--no-kerning", text)
                if name in KERNED_FONTS:
                    self.assertNotIn(".kern_dsc = NULL", text)
            elif name in SMALL_FONTS:
                required = {ord(c) for c in required_small}
                missing = required - found
                self.assertEqual(missing, set(),
                                 f"{name} missing codepoints: {sorted(missing)}")
                self.assertNotIn("--no-kerning", text)
                self.assertNotIn(".kern_dsc = NULL", text)
            else:
                self.assertTrue(ICON_CODEPOINTS <= found,
                                f"{name} missing {ICON_CODEPOINTS - found}")
                self.assertIn(".kern_dsc = NULL", text)


if __name__ == "__main__":
    unittest.main()
