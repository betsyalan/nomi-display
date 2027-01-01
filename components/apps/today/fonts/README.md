# Today 私有字体

本目录只服务 `components/apps/today`，不进入 `core_ui` 共享字体表，也不修改共享主题字体。源字体不提交；运行期不下载字体。

天气图标不再使用字体文件，而是在 `src/today_view.c` 中以 LVGL 矢量图形按当前样式色板绘制（13 个归一化条件含 `UNKNOWN` + 1 个占位，共 14 种，参考旧项目 `dotii-display` 的实现方式）。

## 生成文件

| 生成文件 | 来源与字重 | 字号 | 字形 |
| --- | --- | --- | --- |
| `today_clock_98.c` | Noto Sans SC SemiBold | 98px | `0123456789:-` |
| `today_seconds_26.c` | Noto Sans SC SemiBold | 26px | `0123456789:` |
| `today_value_40.c` | Noto Sans SC SemiBold | 40px | `0123456789°CF.-`（保留历史字体，当前视图不再引用） |
| `today_value_34.c` | Noto Sans SC SemiBold | 34px | `0123456789°CF.-`（底部中心温度） |
| `today_value_24.c` | Noto Sans SC SemiBold | 24px | `0123456789%.-`（底部湿度） |
| `today_value_21.c` | Noto Sans SC SemiBold | 21px | `0123456789°CFkmhp/ .-`（底部风速） |
| `today_small_22.c` | Noto Sans SC Regular | 22px | ASCII 0x20-0x7E + `today_glyphs.txt`（日期） |
| `today_small_20.c` | Noto Sans SC Regular | 20px | ASCII 0x20-0x7E + `today_glyphs.txt` + `today_location_glyphs.txt`（中文农历/天气条件/位置名/高低温/状态/三栏标签） |
| `today_small_16.c` | Noto Sans SC Regular | 16px | ASCII 0x20-0x7E + `today_glyphs.txt`（英文农历，保证安全圆内不截断） |

以上字体均为 LVGL 9 字体 C 源，`8bpp`、不压缩（`--no-compress`）。字号已于 2026-12-31 按真机可读性与旧项目实现细节校准放大（Radial Arc 设计版本不变）：旧 `today_small_14`/`today_small_12`/`today_value_19`/`today_value_17`/`today_value_32`/`today_weather_28` 已删除，改为上表的 22/20/16/40/24/21px 私有字体，全部按目标尺寸预生成、不使用运行时缩放，避免旧项目提到的“小号位图字体放大产生锯齿”。2027-01-01 新增 34px 私有温度字体 `today_value_34`，使 `-100°C` 等极端温度在 r=190 安全圆内完整显示；`today_value_40` 保留为历史生成物，当前视图不再引用。Noto 字体生成时不关闭 kerning，源字体有字距对的子集（`today_value_40`/`today_value_34`/`today_value_21`/`today_small_22`/`today_small_20`/`today_small_16`）输出字距表；纯数字/符号子集（`today_clock_98`/`today_seconds_26`/`today_value_24`）在 Noto Sans SC 中没有字距对，LVGL 输出 `.kern_dsc = NULL` 是正确结果。

## 来源与许可证

- **Noto Sans SC**（SIL OFL 1.1，见 `OFL-NotoSansSC.txt`）
  - 源 URL：`https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf`
  - SHA-256：`a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`
  - 使用 Google Fonts 可变字体，生成时实例化为 Regular（400）与 SemiBold（600）。
## 字形表

`today_glyphs.txt` 需要包含 `components/apps/today/src/*.c` 中所有非 ASCII 字符，以及运行时可能显示的农历干支/生肖字符。`scripts/tests/test_today_assets.py` 会扫描源码并检查覆盖；新增中文文案后必须更新该文件并重新生成。

`today_location_glyphs.txt` 提供运行时位置名常用的中国省市/行政区划字符（`today_small_20` 专用）。生成器把基础字形 + 位置名字形写入 `private_include/today_text_glyphs.h`；`today_model` 用该表判断运行时 `location_name` 是否可完整渲染，**不可渲染的位置名会省略（不显示缺字方框）**。若需要显示新的动态字符，请加入该文件并重新生成字体与头文件；样本城市字形由资产测试校验。

## 重新生成

源字体不提交，先下载到本机临时目录：

```bash
curl -fsSL -o /tmp/NotoSansSC-var.ttf \
  'https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf'
python3 scripts/tools/generate_today_assets.py \
  --noto-font /tmp/NotoSansSC-var.ttf
```

脚本会校验源文件的 SHA-256，使用 `npx --yes lv_font_conv@1.5.3` 生成全部文件，并用 `python3 -m unittest discover -s scripts/tests` 做资产门禁。
