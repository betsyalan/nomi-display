# Today 私有字体与天气图标

本目录只服务 `components/apps/today`，不进入 `core_ui` 共享字体表，也不修改共享主题字体。源字体不提交；运行期不下载字体。

## 生成文件

| 生成文件 | 来源与字重 | 字号 | 字形 |
| --- | --- | --- | --- |
| `today_clock_98.c` | Noto Sans SC SemiBold | 98px | `0123456789:-` |
| `today_seconds_26.c` | Noto Sans SC SemiBold | 26px | `0123456789:` |
| `today_value_24.c` | Noto Sans SC SemiBold | 24px | `0123456789°CF.-` |
| `today_value_19.c` | Noto Sans SC SemiBold | 19px | `0123456789%.-` |
| `today_value_17.c` | Noto Sans SC SemiBold | 17px | `0123456789°CFkmhp/ .-` |
| `today_small_14.c` | Noto Sans SC Regular | 14px | ASCII 0x20-0x7E + `today_glyphs.txt` |
| `today_small_12.c` | Noto Sans SC Regular | 12px | ASCII 0x20-0x7E + `today_glyphs.txt` |
| `today_weather_28.c` | Weather Icons Regular | 28px | 13 个天气图标 PUA（关闭 kerning） |

以上字体均为 LVGL 9 字体 C 源，`8bpp`、不压缩（`--no-compress`）。Noto 字体生成时不关闭 kerning，源字体有字距对的子集（`today_value_24`/`today_value_17`/`today_small_14`/`today_small_12`）输出字距表；纯数字/符号子集（`today_clock_98`/`today_seconds_26`/`today_value_19`）在 Noto Sans SC 中没有字距对，LVGL 输出 `.kern_dsc = NULL` 是正确结果。Weather Icons 图标字体关闭 kerning（`--no-kerning`）。

## 来源与许可证

- **Noto Sans SC**（SIL OFL 1.1，见 `OFL-NotoSansSC.txt`）
  - 源 URL：`https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf`
  - SHA-256：`a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`
  - 使用 Google Fonts 可变字体，生成时实例化为 Regular（400）与 SemiBold（600）。
- **Weather Icons 2.0.10**（Erik Flowers，SIL OFL 1.1，见 `OFL-WeatherIcons.txt`）
  - 源 URL：`https://raw.githubusercontent.com/erikflowers/weather-icons/master/font/weathericons-regular-webfont.ttf`
  - SHA-256：`176bda6661f213dde47c2114d76e476ec8ca9aae07dd54f9550d2d28fe02b4fd`
  - 图标 PUA 映射：`F00D` 晴、`F002` 多云、`F013` 阴、`F041` 阴/密云、`F019` 雨、`F01A` 阵雨、`F01B` 雪、`F0B5` 雨夹雪、`F014` 雾、`F0B6` 霾、`F021` 大风、`F01E` 雷雨、`F07B` 未知/占位。

## 字形表

`today_glyphs.txt` 需要包含 `components/apps/today/src/*.c` 中所有非 ASCII 字符，以及运行时可能显示的农历干支/生肖字符。`scripts/tests/test_today_assets.py` 会扫描源码并检查覆盖；新增中文文案后必须更新该文件并重新生成。

## 重新生成

源字体不提交，先下载到本机临时目录：

```bash
curl -fsSL -o /tmp/NotoSansSC-var.ttf \
  'https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf'
curl -fsSL -o /tmp/weathericons.ttf \
  'https://raw.githubusercontent.com/erikflowers/weather-icons/master/font/weathericons-regular-webfont.ttf'
python3 scripts/tools/generate_today_assets.py \
  --noto-font /tmp/NotoSansSC-var.ttf --weather-font /tmp/weathericons.ttf
```

脚本会校验两个源文件的 SHA-256，使用 `npx --yes lv_font_conv@1.5.3` 生成全部文件，并用 `python3 -m unittest discover -s scripts/tests` 做资产门禁。
