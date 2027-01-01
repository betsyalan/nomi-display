# UI fonts（Noto Sans SC，OFL-1.1）

这些字体文件由 [Noto Sans SC](https://fonts.google.com/noto/specimen/Noto+Sans+SC)（SIL Open Font License 1.1）生成，供 `core_ui` 主题角色 `core_ui_font()` 使用。

- 源字体（不提交 TTF）：Google Fonts `ofl/notosanssc/NotoSansSC[wght].ttf` 可变字体
  - 下载：`https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf`
  - SHA-256：`a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`（17,772,300 字节）
- 许可证：SIL Open Font License 1.1，见同目录 `OFL.txt`；源字体不放入仓库，运行期不下载字体。
- 字形清单：`ui_glyphs.txt` 列出所有非 ASCII 字符；ASCII 0x20-0x7E 始终包含。`scripts/tests/test_ui_font_glyphs.py` 会检查 `ui_widgets.c`/`smoke_app.c` 用到的非 ASCII 字符和每个生成字体包含的码点。
- 生成方式（仅生成期需要 Node/npx 和 fontTools）：

  ```bash
  curl -L -o /tmp/NotoSansSC-var.ttf 'https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf'
  python3 scripts/tools/generate_ui_fonts.py --font /tmp/NotoSansSC-var.ttf
  python3 -m unittest discover -s scripts/tests
  ```

  生成脚本校验源字体 SHA-256，用 fontTools 实例化 Regular(400)/Medium(500)/SemiBold(600)，再通过 `npx --yes lv_font_conv@1.5.3` 以 8bpp、`--no-compress`、开启 kerning 生成以下文件（均已提交）：
  - `nomi_font_caption_14.c` — Medium 14，`CORE_UI_FONT_CAPTION`
  - `nomi_font_body_16.c` — Regular 16，`CORE_UI_FONT_BODY`
  - `nomi_font_label_bold_16.c` — SemiBold 16，`CORE_UI_FONT_LABEL_BOLD`
  - `nomi_font_title_22.c` — SemiBold 22，`CORE_UI_FONT_TITLE`
  - `nomi_font_h1_36.c` — Medium 36，`CORE_UI_FONT_H1`

- 新增 UI 字符串时：把新非 ASCII 字符加入 `ui_glyphs.txt`，重新运行生成脚本并运行字形覆盖测试；不要手工编辑生成的字体 C 文件，也不要提交源 TTF。8bpp 提供更细的抗锯齿灰阶，kerning 改善拉丁字符间距；每个字体仍包含 ASCII 与基础 UI 字形子集（当前 275 字形，含启动器/系统页面新增字形）。Today 专用数字/天气图标/更多汉字后续另行扩展。
