import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TODAY = ROOT / "components" / "apps" / "today"
FONT_DIR = TODAY / "fonts"
TODAY_LAYOUT = TODAY / "private_include" / "today_layout.h"
TODAY_VIEW = TODAY / "src" / "today_view.c"
GLYPH_FILE = FONT_DIR / "today_glyphs.txt"
LOCATION_GLYPH_FILE = FONT_DIR / "today_location_glyphs.txt"
GLYPH_HEADER = TODAY / "private_include" / "today_text_glyphs.h"
ASSET_SOURCES = tuple(sorted((TODAY / "src").glob("*.c")))

NOTO_SHA = "a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da"

FONT_SYMBOLS = {
    "today_clock_98": set("0123456789:-"),
    "today_seconds_26": set("0123456789:"),
    "today_value_40": set("0123456789°CF.-"),
    "today_value_34": set("0123456789°CF.-"),
    "today_value_24": set("0123456789%.-"),
    "today_value_21": set("0123456789°CFkmhp/ .-"),
}
SMALL_FONTS = ("today_small_22", "today_small_20", "today_small_16")
# Noto Sans SC has kerning pairs for these subsets (they contain Latin letters
# such as "C"); lv_font_conv must keep them instead of emitting NULL.
KERNED_FONTS = {
    "today_value_40", "today_value_34", "today_value_21",
    "today_small_22", "today_small_20", "today_small_16",
}
STALE_FONTS = (
    "today_small_14", "today_small_12", "today_value_19", "today_value_17",
    "today_value_32", "today_weather_28",
)


def load_glyphs(path=GLYPH_FILE):
    chars = set()
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0]
        chars.update(c for c in line if not c.isspace())
    return chars


def font_codepoints(text):
    return {int(code, 16)
            for code in re.findall(r"/\* U\+([0-9A-Fa-f]{4,6})", text)}


class FontMetrics:
    """LVGL 9 font metrics parsed from a generated today_*.c font."""

    def __init__(self, name):
        path = FONT_DIR / f"{name}.c"
        if not path.exists():
            raise AssertionError(f"missing font {path}")
        self.name = name
        text = path.read_text(encoding="utf-8")
        glyph_block = re.search(r"glyph_dsc\[\]\s*=\s*\{(.*?)\n\};",
                                text, re.S)
        if glyph_block is None:
            raise AssertionError(f"missing glyph_dsc in {path}")
        self.adv_w = [int(value) for value in
                      re.findall(r"\.adv_w = (\d+)", glyph_block.group(1))]
        line_height = re.search(r"\.line_height\s*=\s*(\d+)", text)
        base_line = re.search(r"\.base_line\s*=\s*(\d+)", text)
        if line_height is None or base_line is None:
            raise AssertionError(f"missing line metrics in {path}")
        self.line_height = int(line_height.group(1))
        self.base_line = int(base_line.group(1))

        mapping_start = text.index("CHARACTER MAPPING")
        kern_start = text.find("KERNING", mapping_start)
        if kern_start == -1:
            kern_start = len(text)
        mapping_text = text[mapping_start:kern_start]
        self._arrays = {
            array: [int(value, 0) for value in
                    re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", body)]
            for array, body in re.findall(
                r"static const (?:uint16_t|uint8_t) (\w+)\[\]\s*=\s*"
                r"\{(.*?)\};",
                mapping_text, re.S)
        }
        cmaps_block = re.search(r"cmaps\[\]\s*=\s*\{(.*?)\n\};",
                                mapping_text, re.S)
        if cmaps_block is None:
            raise AssertionError(f"missing cmaps in {path}")
        self._cmaps = []
        for match in re.finditer(
                r"\{\s*\.range_start = (\d+), \.range_length = (\d+), "
                r"\.glyph_id_start = (\d+),\s*\.unicode_list = (\w+), "
                r"\.glyph_id_ofs_list = (\w+), \.list_length = (\d+), "
                r"\.type = (\w+)\s*\}",
                cmaps_block.group(1), re.S):
            range_start, range_length, glyph_start, unicode_list, ofs_list, \
                _list_length, cmap_type = match.groups()
            self._cmaps.append((int(range_start), int(range_length),
                                int(glyph_start), unicode_list, ofs_list,
                                cmap_type))

        kern_end = text.find("ALL CUSTOM", kern_start)
        if kern_end == -1:
            kern_end = len(text)
        kern_text = text[kern_start:kern_end]
        self._kern_arrays = {
            array: [int(value) for value in re.findall(r"-?\d+", body)]
            for array, body in re.findall(
                r"static const (?:uint16_t|uint8_t|int8_t) (\w+)\[\]\s*=\s*"
                r"\{(.*?)\};",
                kern_text, re.S)
        }
        self._kern_classes = re.search(r"\.kern_classes\s*=\s*1\b",
                                       text) is not None
        self._kern_scale = 16
        scale = re.search(r"\.kern_scale\s*=\s*(\d+)", text)
        if scale is not None:
            self._kern_scale = int(scale.group(1))
        self._kern_pair = {}
        glyph_ids = self._kern_arrays.get("kern_pair_glyph_ids")
        values = self._kern_arrays.get("kern_pair_values")
        if not self._kern_classes and glyph_ids and values:
            for index in range(0, len(glyph_ids), 2):
                self._kern_pair[(glyph_ids[index],
                                 glyph_ids[index + 1])] = values[index // 2]
        self._left_classes = self._kern_arrays.get(
            "kern_left_class_mapping")
        self._right_classes = self._kern_arrays.get(
            "kern_right_class_mapping")
        self._class_values = self._kern_arrays.get("kern_class_values")
        right_count = re.search(r"\.right_class_cnt\s*=\s*(\d+)", kern_text)
        self._right_class_cnt = (int(right_count.group(1))
                                 if right_count else 0)

    def glyph_id(self, codepoint):
        for (range_start, range_length, glyph_start, unicode_list,
             ofs_list, cmap_type) in self._cmaps:
            relative = codepoint - range_start
            if relative < 0 or relative >= range_length:
                continue
            if cmap_type == "LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY":
                return glyph_start + relative
            if cmap_type == "LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL":
                offset = self._arrays[ofs_list][relative]
                if offset == 0 and codepoint != range_start:
                    return None
                return glyph_start + offset
            if cmap_type == "LV_FONT_FMT_TXT_CMAP_SPARSE_TINY":
                offsets = self._arrays[unicode_list]
                if relative not in offsets:
                    return None
                return glyph_start + offsets.index(relative)
            if cmap_type == "LV_FONT_FMT_TXT_CMAP_SPARSE_FULL":
                offsets = self._arrays[unicode_list]
                if relative not in offsets:
                    return None
                index = offsets.index(relative)
                return glyph_start + self._arrays[ofs_list][index]
            raise AssertionError(f"unsupported cmap type {cmap_type}")
        return None

    def kern_value(self, left_gid, right_gid):
        if not left_gid or not right_gid:
            return 0
        if self._kern_classes:
            if not self._left_classes or not self._right_classes:
                return 0
            left_class = (self._left_classes[left_gid]
                          if left_gid < len(self._left_classes) else 0)
            right_class = (self._right_classes[right_gid]
                           if right_gid < len(self._right_classes) else 0)
            if left_class > 0 and right_class > 0 and self._class_values:
                index = ((left_class - 1) * self._right_class_cnt
                         + (right_class - 1))
                if 0 <= index < len(self._class_values):
                    return self._class_values[index]
            return 0
        return self._kern_pair.get((left_gid, right_gid), 0)

    def text_width(self, text):
        """Match lv_font_get_glyph_dsc_fmt_txt() whole-pixel advance math."""
        glyph_ids = [self.glyph_id(ord(char)) for char in text]
        total = 0
        for index, gid in enumerate(glyph_ids):
            if gid is None or gid <= 0 or gid >= len(self.adv_w):
                raise AssertionError(
                    f"{self.name}: missing glyph for {text[index]!r}")
            next_gid = (glyph_ids[index + 1]
                        if index + 1 < len(glyph_ids) else 0)
            scaled = ((self.kern_value(gid, next_gid)
                       * self._kern_scale) >> 4)
            total += (self.adv_w[gid] + scaled + 8) >> 4
        return total


class TodayAssetTests(unittest.TestCase):
    def test_fonts_icons_glyphs_licenses_and_hashes(self):
        self.assertTrue(GLYPH_FILE.exists(), f"missing {GLYPH_FILE}")
        self.assertTrue(LOCATION_GLYPH_FILE.exists(),
                        f"missing {LOCATION_GLYPH_FILE}")
        glyphs = load_glyphs()
        location_glyphs = load_glyphs(LOCATION_GLYPH_FILE)
        text_glyphs = glyphs | location_glyphs
        self.assertTrue(location_glyphs)
        sample_locations = set("上海北京市深圳广州杭州成都浦东")
        self.assertTrue(sample_locations <= location_glyphs,
                        "common Chinese location glyphs missing")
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
        readme = FONT_DIR / "README.md"
        for path in (license_noto, readme):
            self.assertTrue(path.exists(), f"missing {path}")
        self.assertIn("SIL OPEN FONT LICENSE",
                      license_noto.read_text(encoding="utf-8"))
        self.assertFalse((FONT_DIR / "OFL-WeatherIcons.txt").exists(),
                         "Weather Icons license should be removed with its font")
        readme_text = readme.read_text(encoding="utf-8")
        self.assertIn("Noto Sans SC", readme_text)
        self.assertIn("OFL", readme_text)
        self.assertIn(NOTO_SHA, readme_text)

        generator = ROOT / "scripts" / "tools" / "generate_today_assets.py"
        self.assertTrue(generator.exists(), f"missing {generator}")
        generator_text = generator.read_text(encoding="utf-8")
        self.assertIn(NOTO_SHA, generator_text)
        self.assertIn("lv_font_conv@1.5.3", generator_text)
        self.assertIn("--no-compress", generator_text)
        self.assertIn("today_location_glyphs.txt", generator_text)
        self.assertIn("today_text_glyphs.h", generator_text)

        self.assertTrue(GLYPH_HEADER.exists(), f"missing {GLYPH_HEADER}")
        header_text = GLYPH_HEADER.read_text(encoding="utf-8")
        macro = re.search(
            r'#define TODAY_TEXT_GLYPHS_UTF8 "([^"]*)"', header_text)
        self.assertIsNotNone(macro, "missing TODAY_TEXT_GLYPHS_UTF8")
        self.assertEqual(set(macro.group(1)), text_glyphs)

        for name in list(FONT_SYMBOLS) + list(SMALL_FONTS):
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
                required_chars = required_small
                if name == "today_small_20":
                    required_chars = required_small | location_glyphs
                required = {ord(c) for c in required_chars}
                missing = required - found
                self.assertEqual(missing, set(),
                                 f"{name} missing codepoints: {sorted(missing)}")
                self.assertNotIn("--no-kerning", text)
                self.assertNotIn(".kern_dsc = NULL", text)

        for name in STALE_FONTS:
            self.assertFalse((FONT_DIR / f"{name}.c").exists(),
                             f"stale font file: {name}.c")

    def test_layout_safe_circle_and_extreme_text(self):
        self.assertTrue(TODAY_LAYOUT.exists(), f"missing {TODAY_LAYOUT}")
        layout_text = TODAY_LAYOUT.read_text(encoding="utf-8")
        layout = {
            name: int(value)
            for name, value in re.findall(
                r"#define\s+(TODAY_LAYOUT_[A-Z0-9_]+)\s+(\d+)\b",
                layout_text)
        }
        expected = {
            "TODAY_LAYOUT_SCREEN_SIZE": 466,
            "TODAY_LAYOUT_CENTER_X": 233,
            "TODAY_LAYOUT_CENTER_Y": 233,
            "TODAY_LAYOUT_SAFE_RADIUS": 190,
            "TODAY_LAYOUT_BASELINE_DATE": 88,
            "TODAY_LAYOUT_BASELINE_LUNAR": 123,
            "TODAY_LAYOUT_BASELINE_CLOCK": 204,
            "TODAY_LAYOUT_BASELINE_CONDITION": 232,
            "TODAY_LAYOUT_BASELINE_RANGE": 272,
            "TODAY_LAYOUT_BASELINE_STATUS": 296,
            "TODAY_LAYOUT_BASELINE_LABEL": 317,
            "TODAY_LAYOUT_BASELINE_VALUE": 354,
            "TODAY_LAYOUT_COL_LEFT": 121,
            "TODAY_LAYOUT_COL_CENTER": 233,
            "TODAY_LAYOUT_COL_RIGHT": 346,
            "TODAY_LAYOUT_LABEL_WIDTH_LEFT": 111,
            "TODAY_LAYOUT_LABEL_WIDTH_CENTER": 100,
            "TODAY_LAYOUT_LABEL_WIDTH_RIGHT": 104,
            "TODAY_LAYOUT_HUMIDITY_WIDTH": 48,
            "TODAY_LAYOUT_TEMPERATURE_WIDTH": 107,
            "TODAY_LAYOUT_WIND_WIDTH": 46,
            "TODAY_LAYOUT_SEPARATOR_LEFT_X": 178,
            "TODAY_LAYOUT_SEPARATOR_RIGHT_X": 288,
            "TODAY_LAYOUT_SEPARATOR_Y": 300,
            "TODAY_LAYOUT_SEPARATOR_HEIGHT": 60,
            "TODAY_LAYOUT_DATE_WIDTH": 180,
            "TODAY_LAYOUT_LUNAR_WIDTH": 280,
            "TODAY_LAYOUT_LUNAR_WIDTH_EN": 264,
            "TODAY_LAYOUT_CONDITION_MAX_WIDTH": 300,
            "TODAY_LAYOUT_RANGE_WIDTH": 300,
            "TODAY_LAYOUT_STATUS_WIDTH": 320,
            "TODAY_LAYOUT_ICON_SIZE": 44,
            "TODAY_LAYOUT_ICON_GAP": 8,
        }
        for name, value in expected.items():
            self.assertEqual(layout.get(name), value,
                             f"unexpected layout constant {name}")

        self.assertTrue(TODAY_VIEW.exists(), f"missing {TODAY_VIEW}")
        view_text = TODAY_VIEW.read_text(encoding="utf-8")
        self.assertIn('#include "today_layout.h"', view_text)
        self.assertIn("today_value_34", view_text)
        self.assertNotIn("today_value_40", view_text)
        separator_calls = re.findall(
            r"today_create_separator\(\s*view,\s*view->container,\s*"
            r"([A-Z0-9_]+)\s*\)",
            view_text)
        self.assertEqual(
            separator_calls,
            ["TODAY_LAYOUT_SEPARATOR_LEFT_X",
             "TODAY_LAYOUT_SEPARATOR_RIGHT_X"],
            "both vertical separators must remain")
        clock_centers = {}
        for name in ("TODAY_CLOCK_CENTER_WITH_SECONDS",
                     "TODAY_CLOCK_CENTER_ONLY"):
            match = re.search(rf"#define\s+{name}\s+(\d+)", view_text)
            self.assertIsNotNone(match, f"missing {name} in today_view.c")
            clock_centers[name] = int(match.group(1))

        fonts = {
            name: FontMetrics(name)
            for name in list(FONT_SYMBOLS) + list(SMALL_FONTS)
        }
        small20 = fonts["today_small_20"]
        small22 = fonts["today_small_22"]
        small16 = fonts["today_small_16"]
        value24 = fonts["today_value_24"]
        value34 = fonts["today_value_34"]
        value21 = fonts["today_value_21"]
        clock98 = fonts["today_clock_98"]
        seconds26 = fonts["today_seconds_26"]

        center_x = layout["TODAY_LAYOUT_CENTER_X"]
        center_y = layout["TODAY_LAYOUT_CENTER_Y"]
        size = layout["TODAY_LAYOUT_SCREEN_SIZE"]
        radius = layout["TODAY_LAYOUT_SAFE_RADIUS"]

        def frame(center, width, font, baseline):
            top = baseline - (font.line_height - font.base_line)
            left = center - width // 2
            return (left, top, left + width, top + font.line_height)

        def union(frames):
            return (min(item[0] for item in frames),
                    min(item[1] for item in frames),
                    max(item[2] for item in frames),
                    max(item[3] for item in frames))

        date_frame = frame(center_x, layout["TODAY_LAYOUT_DATE_WIDTH"],
                           small22, layout["TODAY_LAYOUT_BASELINE_DATE"])
        lunar_zh_frame = frame(center_x, layout["TODAY_LAYOUT_LUNAR_WIDTH"],
                               small20, layout["TODAY_LAYOUT_BASELINE_LUNAR"])
        lunar_en_frame = frame(center_x,
                               layout["TODAY_LAYOUT_LUNAR_WIDTH_EN"],
                               small16, layout["TODAY_LAYOUT_BASELINE_LUNAR"])
        range_frame = frame(center_x, layout["TODAY_LAYOUT_RANGE_WIDTH"],
                            small20, layout["TODAY_LAYOUT_BASELINE_RANGE"])
        status_frame = frame(center_x, layout["TODAY_LAYOUT_STATUS_WIDTH"],
                             small20, layout["TODAY_LAYOUT_BASELINE_STATUS"])
        label_left_frame = frame(
            layout["TODAY_LAYOUT_COL_LEFT"],
            layout["TODAY_LAYOUT_LABEL_WIDTH_LEFT"], small20,
            layout["TODAY_LAYOUT_BASELINE_LABEL"])
        label_center_frame = frame(
            layout["TODAY_LAYOUT_COL_CENTER"],
            layout["TODAY_LAYOUT_LABEL_WIDTH_CENTER"], small20,
            layout["TODAY_LAYOUT_BASELINE_LABEL"])
        label_right_frame = frame(
            layout["TODAY_LAYOUT_COL_RIGHT"],
            layout["TODAY_LAYOUT_LABEL_WIDTH_RIGHT"], small20,
            layout["TODAY_LAYOUT_BASELINE_LABEL"])
        value_humidity_frame = frame(
            layout["TODAY_LAYOUT_COL_LEFT"],
            layout["TODAY_LAYOUT_HUMIDITY_WIDTH"], value24,
            layout["TODAY_LAYOUT_BASELINE_VALUE"])
        value_temperature_frame = frame(
            layout["TODAY_LAYOUT_COL_CENTER"],
            layout["TODAY_LAYOUT_TEMPERATURE_WIDTH"], value34,
            layout["TODAY_LAYOUT_BASELINE_VALUE"])
        value_wind_frame = frame(
            layout["TODAY_LAYOUT_COL_RIGHT"],
            layout["TODAY_LAYOUT_WIND_WIDTH"], value21,
            layout["TODAY_LAYOUT_BASELINE_VALUE"])
        separator_left_frame = (
            layout["TODAY_LAYOUT_SEPARATOR_LEFT_X"],
            layout["TODAY_LAYOUT_SEPARATOR_Y"],
            layout["TODAY_LAYOUT_SEPARATOR_LEFT_X"] + 1,
            layout["TODAY_LAYOUT_SEPARATOR_Y"]
            + layout["TODAY_LAYOUT_SEPARATOR_HEIGHT"])
        separator_right_frame = (
            layout["TODAY_LAYOUT_SEPARATOR_RIGHT_X"],
            layout["TODAY_LAYOUT_SEPARATOR_Y"],
            layout["TODAY_LAYOUT_SEPARATOR_RIGHT_X"] + 1,
            layout["TODAY_LAYOUT_SEPARATOR_Y"]
            + layout["TODAY_LAYOUT_SEPARATOR_HEIGHT"])

        clock_width = clock98.text_width("23:59")
        seconds_width = seconds26.text_width(":59")
        clock_top = (layout["TODAY_LAYOUT_BASELINE_CLOCK"]
                     - (clock98.line_height - clock98.base_line))
        seconds_top = (layout["TODAY_LAYOUT_BASELINE_CLOCK"]
                       - (seconds26.line_height - seconds26.base_line))
        clock_without = frame(
            clock_centers["TODAY_CLOCK_CENTER_ONLY"], clock_width, clock98,
            layout["TODAY_LAYOUT_BASELINE_CLOCK"])
        clock_left = (clock_centers["TODAY_CLOCK_CENTER_WITH_SECONDS"]
                      - clock_width // 2)
        clock_face = (clock_left, clock_top, clock_left + clock_width,
                      clock_top + clock98.line_height)
        seconds_face = (clock_left + clock_width, seconds_top,
                        clock_left + clock_width + seconds_width,
                        seconds_top + seconds26.line_height)
        clock_with = union([clock_face, seconds_face])

        condition_width = layout["TODAY_LAYOUT_CONDITION_MAX_WIDTH"]
        icon_size = layout["TODAY_LAYOUT_ICON_SIZE"]
        icon_gap = layout["TODAY_LAYOUT_ICON_GAP"]
        condition_total = icon_size + icon_gap + condition_width
        condition_start = center_x - condition_total // 2
        condition_top = (layout["TODAY_LAYOUT_BASELINE_CONDITION"]
                         - (small20.line_height - small20.base_line))
        icon_top = (condition_top
                    + (small20.line_height - icon_size) // 2 + 1)
        icon_frame = (condition_start, icon_top,
                      condition_start + icon_size, icon_top + icon_size)
        condition_frame = (
            condition_start + icon_size + icon_gap, condition_top,
            condition_start + condition_total,
            condition_top + small20.line_height)

        frames = {
            "date": date_frame,
            "lunar-zh": lunar_zh_frame,
            "lunar-en": lunar_en_frame,
            "range": range_frame,
            "status": status_frame,
            "label-humidity": label_left_frame,
            "label-current": label_center_frame,
            "label-wind": label_right_frame,
            "value-humidity": value_humidity_frame,
            "value-temperature": value_temperature_frame,
            "value-wind": value_wind_frame,
            "weather-icon": icon_frame,
            "condition": condition_frame,
            "clock-no-seconds": clock_without,
            "clock-with-seconds": clock_with,
            "separator-left": separator_left_frame,
            "separator-right": separator_right_frame,
        }
        for name, item in frames.items():
            for x, y in ((item[0], item[1]), (item[2], item[1]),
                         (item[0], item[3]), (item[2], item[3])):
                self.assertGreaterEqual(x, 0, f"{name} left edge")
                self.assertGreaterEqual(y, 0, f"{name} top edge")
                self.assertLessEqual(x, size, f"{name} right edge")
                self.assertLessEqual(y, size, f"{name} bottom edge")
                dx = x - center_x
                dy = y - center_y
                self.assertLessEqual(
                    dx * dx + dy * dy, radius * radius,
                    f"{name} corner ({x}, {y}) is outside r={radius}")

        label_cases = [
            ("湿度 %", "TODAY_LAYOUT_LABEL_WIDTH_LEFT"),
            ("Humidity %", "TODAY_LAYOUT_LABEL_WIDTH_LEFT"),
            ("风速 km/h", "TODAY_LAYOUT_LABEL_WIDTH_RIGHT"),
            ("风速 mph", "TODAY_LAYOUT_LABEL_WIDTH_RIGHT"),
            ("Wind km/h", "TODAY_LAYOUT_LABEL_WIDTH_RIGHT"),
            ("Wind mph", "TODAY_LAYOUT_LABEL_WIDTH_RIGHT"),
            ("当前", "TODAY_LAYOUT_LABEL_WIDTH_CENTER"),
            ("Current", "TODAY_LAYOUT_LABEL_WIDTH_CENTER"),
        ]
        for text, width_name in label_cases:
            self.assertLessEqual(
                small20.text_width(text), layout[width_name],
                f"{text!r} does not fit {width_name}")
        for text, width_name, font in (
                ("100", "TODAY_LAYOUT_HUMIDITY_WIDTH", value24),
                ("500", "TODAY_LAYOUT_WIND_WIDTH", value21),
                ("--", "TODAY_LAYOUT_HUMIDITY_WIDTH", value24),
                ("--", "TODAY_LAYOUT_WIND_WIDTH", value21)):
            self.assertLessEqual(
                font.text_width(text), layout[width_name],
                f"{text!r} does not fit {width_name}")
        for text in ("-100°C", "100°C", "-100°F", "100°F", "--"):
            self.assertLessEqual(
                value34.text_width(text),
                layout["TODAY_LAYOUT_TEMPERATURE_WIDTH"],
                f"{text!r} does not fit TODAY_LAYOUT_TEMPERATURE_WIDTH")
        self.assertLessEqual(
            small22.text_width("12月30日 周三"),
            layout["TODAY_LAYOUT_DATE_WIDTH"])
        self.assertLessEqual(
            small22.text_width("Wed, Dec 30"),
            layout["TODAY_LAYOUT_DATE_WIDTH"])
        for lunar_text in ("农历丙午年正月初一 · 壬辰日",
                           "农历丙午年冬月初十 · 壬辰日",
                           "农历丙午年腊月三十 · 壬辰日"):
            self.assertLessEqual(
                small20.text_width(lunar_text),
                layout["TODAY_LAYOUT_LUNAR_WIDTH"],
                f"{lunar_text!r} should remain fully visible")
        self.assertLessEqual(
            small20.text_width("高 100° · 低 -100°"),
            layout["TODAY_LAYOUT_RANGE_WIDTH"])
        self.assertLessEqual(
            small20.text_width("H 100° · L -100°"),
            layout["TODAY_LAYOUT_RANGE_WIDTH"])
        self.assertLessEqual(
            small20.text_width("Location unavailable"),
            layout["TODAY_LAYOUT_STATUS_WIDTH"])
        self.assertLessEqual(
            small20.text_width("数据已过期 · 08:00"),
            layout["TODAY_LAYOUT_STATUS_WIDTH"])
        self.assertLessEqual(
            small20.text_width("Partly cloudy"),
            layout["TODAY_LAYOUT_CONDITION_MAX_WIDTH"])
        self.assertLessEqual(
            small20.text_width("多云"),
            layout["TODAY_LAYOUT_CONDITION_MAX_WIDTH"])

        separator_top = layout["TODAY_LAYOUT_SEPARATOR_Y"]
        separator_bottom = (separator_top
                            + layout["TODAY_LAYOUT_SEPARATOR_HEIGHT"])
        bottom_frames = {
            "label-humidity": label_left_frame,
            "label-current": label_center_frame,
            "label-wind": label_right_frame,
            "value-humidity": value_humidity_frame,
            "value-temperature": value_temperature_frame,
            "value-wind": value_wind_frame,
        }
        for separator_x in (layout["TODAY_LAYOUT_SEPARATOR_LEFT_X"],
                            layout["TODAY_LAYOUT_SEPARATOR_RIGHT_X"]):
            for name, item in bottom_frames.items():
                if item[1] < separator_bottom and item[3] > separator_top:
                    self.assertTrue(
                        item[2] <= separator_x - 1
                        or item[0] >= separator_x + 2,
                        f"{name} touches or crosses separator x={separator_x}")


if __name__ == "__main__":
    unittest.main()
