import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TABLE = ROOT / "components" / "core_ui" / "src" / "ui_theme_table.c"
CASE_RE = re.compile(
    r"case\s+CORE_UI_COLOR_([A-Z_]+)\s*:\s*return\s+0x([0-9A-Fa-f]{6})u\s*;")
ROLES = {
    "BG", "TEXT", "TEXT_MUTED", "ACCENT", "SURFACE", "DANGER", "SUCCESS",
    "WARNING", "SURFACE_RAISED", "BORDER", "TEXT_SECONDARY", "ACCENT_SOFT",
}
TEXT_ROLES = (
    "TEXT", "TEXT_SECONDARY", "TEXT_MUTED", "ACCENT", "DANGER", "SUCCESS",
    "WARNING",
)
SURFACES = ("BG", "SURFACE", "SURFACE_RAISED")


def luminance(rgb):
    def linear(channel):
        channel = channel / 255.0
        return channel / 12.92 if channel <= 0.04045 else (
            (channel + 0.055) / 1.055) ** 2.4

    red, green, blue = ((rgb >> shift) & 0xFF for shift in (16, 8, 0))
    return 0.2126 * linear(red) + 0.7152 * linear(green) + 0.0722 * linear(blue)


def contrast(foreground, background):
    first, second = luminance(foreground), luminance(background)
    high, low = max(first, second), min(first, second)
    return (high + 0.05) / (low + 0.05)


class UiThemeContrastTests(unittest.TestCase):
    def test_palette_contrast_pairs(self):
        text = TABLE.read_text(encoding="utf-8")
        colors = {match.group(1): int(match.group(2), 16)
                  for match in CASE_RE.finditer(text)}
        self.assertEqual(set(colors), ROLES)

        for foreground in TEXT_ROLES:
            for background in SURFACES:
                ratio = contrast(colors[foreground], colors[background])
                self.assertGreaterEqual(
                    ratio, 4.5,
                    f"{foreground} on {background} is {ratio:.2f}:1")
        self.assertGreaterEqual(contrast(colors["BG"], colors["ACCENT"]), 4.5)
        self.assertGreaterEqual(
            contrast(colors["ACCENT"], colors["ACCENT_SOFT"]), 3.0)


if __name__ == "__main__":
    unittest.main()
