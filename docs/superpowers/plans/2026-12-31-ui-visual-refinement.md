# 视觉体系精修：Nocturne 主题、精细字体与 UI Kit 重设计（3e） Implementation Plan

> 评审/执行状态：**已获用户确认（2026-12-31），已按 `executing-plans` 完成 Task 1-5 实现与真机验证**（分支 `ui-visual-refinement`，固件 `075b1ce`）；whole-branch 评审/合并/CI 见后续提交与本计划结果。用户反馈“先目前这样……继续下一轮计划”，保留当前 Nocturne 视觉继续后续，不将本次记录表述为最终美学冻结。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 精修 3d 交付的固定主题、字体与共享 UI Kit，把“能显示”的 Classic gallery 提升为有明确层级、克制色彩和精细文字的 Nocturne 视觉体系，并在 ESP32-S3 466×466 圆屏上由用户确认美观与可用。

**Architecture:** 不改公开函数签名与头文件边界。`nomi/ui.h` 继续保持 LVGL-free，只在 `core_ui_color_role_t` 末尾追加 4 个颜色角色；纯 C 表 `ui_theme_table.c` 更新为 12 色和 5 个新字号；`ui_theme.c` 继续把角色映射到字体/颜色。字体仍由同一 Noto Sans SC 可变字体离线生成，但改为 8bpp、开启 kerning、实例化 400/500/600 三个字重，重新命名 TITLE/H1 字体。`ui_widgets.c` 只改视觉参数并追加 `NOMI_STATUS_READY`；`smoke_app.c` 用现有控件与少量 LVGL 布局容器重排 gallery，保留 descriptor、`greeting`、`on_config`、点击日志与生命周期。

**Tech Stack:** C11、ESP-IDF 6.0.2、LVGL 9.4.0（`lv_arc`/flex/label long mode/样式状态）、fontTools、`npx --yes lv_font_conv@1.5.3`、Noto Sans SC（OFL-1.1）、CMake/CTest、Python unittest、ESP32-S3 设备 `/dev/cu.usbmodem101`。

**Spec:** [11-共享UI-Kit规范](../../design/11-共享UI-Kit规范.md)（本切片完成后升至 v1.1/Nocturne）；[03-Core服务接口规范](../../design/03-Core服务接口规范.md) §2.1/§2.2（API-10/11）；[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §3.1/§3.2/§3.5/§3.6/§5.1/§6（ARC-01/04/11/12/29）；[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §2/§3.1/§7/§9.4；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3（T-UNIT-UI-02）/§4（T-COMP-UI-02）；[Today UI 设计](../../apps/today/UI设计.md) §2-§4（仅作安全区/圆屏约束参考；Today 四风格不在本切片）。

## Global Constraints

- 只做固定系统主题的视觉精修、字体精度/层级、v1 控件外观、`smoke` gallery 与文档/测试同步。**不新增控件函数，不改已有函数签名、APP SDK、Descriptor、存储/配置/Shell/UI 任务语义。** `nomi/ui.h` 必须保持 LVGL-free；主机 CTest/Python 不包含 LVGL 或字体 C；`app_sdk.h` 仍只包含 `nomi/ui.h`。
- 颜色/字重/字号在控件与 gallery 中只通过 `core_ui_color()`/`core_ui_font()` 角色获取；不得在 `ui_widgets.c`、`smoke_app.c` 写死颜色或字体。布局容器可调用 LVGL 设置透明背景、间距、flex、尺寸与省略模式，但不新增第二套“主题”。
- 主题固定为 Nocturne 深色（3e 起取代 3d 的 Classic 基线）；不做运行时主题切换、Today 四风格/专用数字字体/天气图标、浅色主题、图片/图标系统、启动器/系统页面、产品 APP、网络/时间/天气、动作/控制面、`core_log`、动画/滚动性能优化或 2d-b。Today 的四风格为其既有独立设计，后续按现有 Today 设计实现；3e 不修改 Today 的色板/原型。
- 保留 `smoke` 的 `.id="smoke"`、settings schema（`greeting` 字符串，默认 `Nomi`、最大 32 字节）、`on_config`、点击计数与日志 `tap count=<n>`、descriptor/lifecycle/当前 APP 恢复；不修改 `target_selfcheck.c`/`nomi.apps-state`。刷写不擦除 NVS/data，保留设备 `current=smoke` 与 `greeting=Nomi online`。
- 字体：同一 Noto Sans SC 可变字体（SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`，17,772,300 字节）实例化 Regular 400/Medium 500/SemiBold 600，生成 5 个 8bpp、`--no-compress`、**开启 kerning** 的子集；源 TTF 只放 `/tmp`、不提交、不运行期下载。`ui_glyphs.txt` 的非 ASCII 字符（当前 128 个）继续全部包含；新增/修改 UI 字符串若出现新字符，先更新字形清单并重新生成。
- 目标端视觉行为以目标构建 + 真机验收验证（TDD 例外，与 3d 相同）；可主机测试的颜色表、字号、对比度、字体资产、字形覆盖仍先写失败测试再实现。
- 无障碍门槛：文本角色在 `BG`/`SURFACE`/`SURFACE_RAISED` 上对比度 ≥ 4.5:1；`BG` 文字在 `ACCENT` 上 ≥ 4.5:1；`ACCENT` 在 `ACCENT_SOFT` 上用于非文本指示 ≥ 3:1。`TEXT_MUTED` 不得放在 `ACCENT_SOFT` 上（仅 2.94:1）。
- **用户对美观的接受是完成条件**：最终 Task 4 固件刷机后，必须让用户目视确认配色层次、字体精细度/层级、间距、控件和触摸。用户不满意时调整 Task 1-4（按需）并重新构建/刷写/验证，直至接受，才可进行文档收尾、评审与合并。
- 任一改变固件行为的修复都必须重建、重刷并复验启动/屏幕/触摸/重启；不得声称未刷写代码已在设备运行。8bpp/kerning 会增大字体 rodata 与 PSRAM 映射，必须在目标构建和 `ui stats` 中记录实测值。
- 已知 2c 远端 `host-tests` Linux CI 构建失败按用户指示保持未处理；`design-guards` 应通过。完成声明前本轮必须实际运行并读取命令输出/退出码。

## Review Focus

- **颜色可读性与配对**：所有正文/语义色在三种深色表面上达到对比度门槛，强调按钮上的深色文字可读；新增角色追加在枚举末尾，旧角色数值顺序不变，无效角色仍按 3d 规则回落（纯 C 表 0、`core_ui_color`→TEXT、`core_ui_font`→NULL/控件 BODY）。`TEXT_MUTED` 不放到 `ACCENT_SOFT` 上。
- **字体精度与资产一致性**：5 个字体均为 8bpp 且含 kerning 数据；`nomi_font_title_22`/`nomi_font_h1_36` 新符号名与 `ui_theme.c`、CMake、README、测试一致；旧字体文件已删除；所有 UI 中文字符仍在字形清单与每个生成字体中；生成文件不含本机绝对输出路径/多余 EOF 空行。
- **圆屏布局与动态文本**：`smoke` gallery 在 466×466 安全区内完整可见、无缺字/重叠/溢出/裁切；卡片顶角在安全圆内；较长 `greeting` 被省略而不破坏卡片；按钮/状态/计数位置稳定。用户目视确认不可用日志替代。
- **交互与所有权回归**：按钮“点我”触摸后计数与 `tap count` 增长；按钮回调上下文仍随 DELETE 释放，无泄漏/崩溃；新增头注释说明 UI 任务、对象所有权与 `user_ctx` 借用期限；无效 kind 回落、ring 夹紧、NULL 安全保持。
- **构建/资源/证据**：目标构建无 warning/error；记录新镜像、字体对象、DIRAM、`stack_hwm`/`heap_free`/`psram_free`/`flushes`；无 panic/WDT/错误；重启恢复 current/greeting；不擦除设备；提交不含 TTF、日志、sdkconfig 或 managed_components。

---

## Scope and Decisions

### 1. 视觉方向：Nocturne（固定深色系统主题）

3d 的 Classic 调色板高饱和亮蓝 `#5DA9FF` + 深海军蓝表面 `#0E2233` 对比强，但卡片与背景层次粗、强调色偏“霓虹”。Nocturne 改为**真黑底 + 近黑蓝表面 + 极细边框 + 低饱和冰蓝强调**，用 12 个角色拉开背景/表面/边框/文字层级；强调色只用于主操作与进度指示，不再把 greeting 等正文染成强调色。

| 枚举（保持顺序；后 4 项为 3e 追加） | RGB | 角色与用途 | 在 `BG` / `SURFACE` / `SURFACE_RAISED` 上对比度 |
| --- | --- | --- | --- |
| `CORE_UI_COLOR_BG` | `#000000` | 全屏真黑 AMOLED 背景 | 文字在其上见下 |
| `CORE_UI_COLOR_TEXT` | `#F2F6FA` | 主文字、标题、关键数值 | 19.34 / 17.60 / 16.17 |
| `CORE_UI_COLOR_TEXT_MUTED` | `#7F8C9A` | 辅助标签/占位 | 6.12 / 5.57 / 5.12 |
| `CORE_UI_COLOR_ACCENT` | `#8FC7F5` | 主按钮填充、进度指示、强调 | 11.66 / 10.61 / 9.75 |
| `CORE_UI_COLOR_SURFACE` | `#0A1016` | 卡片/面板表面 | — |
| `CORE_UI_COLOR_DANGER` | `#E88A8A` | 错误/危险语义 | 8.43 / 7.68 / 7.05 |
| `CORE_UI_COLOR_SUCCESS` | `#86CFA8` | 成功/就绪语义 | 11.50 / 10.47 / 9.62 |
| `CORE_UI_COLOR_WARNING` | `#E8BE82` | 警告语义 | 12.12 / 11.03 / 10.13 |
| `CORE_UI_COLOR_SURFACE_RAISED`（新） | `#111A23` | 抬升表面（后续悬浮层/选中态的基色） | — |
| `CORE_UI_COLOR_BORDER`（新） | `#1D2A36` | 1px 卡片/容器描边与分隔 | — |
| `CORE_UI_COLOR_TEXT_SECONDARY`（新） | `#B8C4D0` | 次级正文/说明 | 11.84 / 10.78 / 9.90 |
| `CORE_UI_COLOR_ACCENT_SOFT`（新） | `#2E4457` | 进度环轨道、强调的柔和底 | — |

其他固定配对：`BG` 文字在 `ACCENT` 上 11.66:1；`ACCENT` 在 `ACCENT_SOFT` 上 5.60:1；`TEXT_MUTED` 在 `ACCENT_SOFT` 上仅 2.94:1，禁止用于文字。`BORDER` 仅作非文本描边，不承担文字对比度。此表由新增的 Python 对比度测试从 `ui_theme_table.c` 解析校验。

### 2. 字体：Noto Sans SC 8bpp + kerning + 三档字重

| 角色 | 3e 字体符号 | 字号 / 字重 | 用途 |
| --- | --- | --- | --- |
| `CORE_UI_FONT_CAPTION` | `nomi_font_caption_14` | 14 / Medium 500 | eyebrow、辅助标签、状态说明 |
| `CORE_UI_FONT_BODY` | `nomi_font_body_16` | 16 / Regular 400 | 正文 |
| `CORE_UI_FONT_LABEL_BOLD` | `nomi_font_label_bold_16` | 16 / SemiBold 600 | 按钮、关键小标签（62%） |
| `CORE_UI_FONT_TITLE` | `nomi_font_title_22` | 22 / SemiBold 600 | 卡片主文字/greeting |
| `CORE_UI_FONT_H1` | `nomi_font_h1_36` | 36 / Medium 500 | 页面大标题 |

- 移除 `nomi_font_title_20.c`/`nomi_font_h1_32.c`；新增 `nomi_font_title_22.c`/`nomi_font_h1_36.c`，其余名字不变（`label_bold` 是角色名，实际为 SemiBold 600）。
- `lv_font_conv@1.5.3` 参数：`--bpp 8 --no-compress`、移除 `--no-kerning`；`--lv-include lvgl.h`。8bpp 提升抗锯齿灰阶，kerning 改善拉丁字符间距；Medium 500 用于 caption/H1，SemiBold 600 用于 title/label，形成比 3d 更清楚的字重层级。
- 生成脚本顺带修复 3d 记录的生成类 Minor：在临时目录用**相对 `-o <name>.c`** 调用 `lv_font_conv`，再把结果复制到目标目录并规范为单个结尾换行，避免 `Opts` 注释写入本机绝对路径与 EOF 空行；`OFL.txt` 保持上游原样不重写。
- 生成命令（源字体可重新下载，不入库）：

  ```bash
  curl -L -o /tmp/NotoSansSC-var.ttf 'https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf'
  python3 scripts/tools/generate_ui_fonts.py --font /tmp/NotoSansSC-var.ttf
  ```

### 3. v1 控件视觉

| 控件 | 3e 外观参数 |
| --- | --- |
| `nomi_button_create` | 160×52；全圆角胶囊（radius 26）；`ACCENT` 填充 + `BG` 深色文字；`LABEL_BOLD` 16；无边框/阴影；按下态 `LV_OPA_80`；保持可聚焦标志与 `cb/user_ctx` 生命周期 |
| `nomi_card_create` | `SURFACE` 填充；1px `BORDER` 描边；radius 24；padding 20；无阴影/不可滚动；尺寸由调用方决定 |
| `nomi_list_create` | 透明；无边框/内边距 0；纵向 flex；行间距 14；可滚动；交叉轴居中 |
| `nomi_progress_ring_create` | track `ACCENT_SOFT`、indicator `ACCENT`；track/indicator 圆头；`LV_ARC_MODE_NORMAL`；无 knob、不可点击；尺寸/线宽约束与 0..100 夹紧不变 |
| `nomi_status_create` | 追加 `NOMI_STATUS_READY`（旧值 0/1/2 不变）：`LV_SYMBOL_OK` + 默认 `"就绪"` + `SUCCESS`；ERROR 改 `DANGER`；LOADING/EMPTY 仍 `TEXT_MUTED`；图标 Montserrat 20、文字 `CAPTION`；`set_text` 更新第 2 个子对象 |
| `nomi/ui_widgets.h` | 不改函数签名；追加 `NOMI_STATUS_READY`；补充 UI 任务、LVGL 所有权、父对象删除、`user_ctx` 借用期限与回调线程的契约注释 |

### 4. `smoke` gallery 版式（466×466 圆屏）

```text
              框架自检 · UI KIT          ← CAPTION 14 Medium / TEXT_MUTED，字间距 1
                    诺米                 ← H1 36 Medium / TEXT
        ┌────────────────────────────┐
        │   ◯ 62%    问候语           │   card 336×132，SURFACE + 1px BORDER
        │            Nomi online      │   ring 92/6，轨道 ACCENT_SOFT，指示 ACCENT
        └────────────────────────────┘   greeting TITLE 22 SemiBold / TEXT
             [   点我   ]   点击: 0      ← ACCENT 胶囊按钮 + CAPTION/TEXT_SECONDARY
                   ✓ 组件就绪            ← READY：SUCCESS 图标/文字
```

- `nomi_list_create` 380×380 居中，gallery 内设为纵向 flex 主/交叉/轨道居中，行距 14，内容在 380×380 安全矩形内；卡片 336×132 位于安全圆内（按最终行高估算顶角距圆心约 188px，小于 190px），由用户目视复核。gallery 将 card `pad_all` 覆盖为 19 以抵消 1px 边框（内容区 296×92）；card 控件默认 padding 仍为 20。
- 卡片内部：flex 行、交叉轴居中、`pad_column=20`；左侧 92×92 进度环（宽 6，值 62），中心 `62%`（`LABEL_BOLD`/`TEXT`）；右侧透明文本列宽 184、纵向 flex、行距 4：`问候语`（`CAPTION`/`TEXT_MUTED`）+ greeting（`TITLE`/`TEXT`，宽 184，`LV_LABEL_LONG_MODE_DOTS` 防止 32 字节动态配置破坏布局）。
- 操作行：透明 flex 行（内边距 0、无边框、不可滚动、宽高随内容、列距 16）；`nomi_button_create` 默认 160×52；点击计数 `点击: N` 用 `CAPTION`/`TEXT_SECONDARY`。
- 状态：`NOMI_STATUS_READY`，`nomi_status_set_text(..., "组件就绪")`。
- 保留 eyebrow 中的中文 `框架自检`、标题 `诺米`、`问候语`、`点我`、`点击:`、`组件就绪`；全部字符已在现行字形清单。移除 3d 的 `进度` 小标签（62% 与进度环已表达进度语义），文档同步说明。
- `s_state` 只保留 `ctx`、`greeting_label`、`tap_label`、`tap_count`；`read_greeting`、`smoke_tap_cb`、`smoke_on_config`、`smoke_deactivate` 与 descriptor 逻辑保持。

### 5. 验收与测试计数

- 主机 CTest 仍为 **18** 个可执行测试（`test_core_ui_theme` 断言 12 色与新字号；新增函数计数不变）；ASan/UBSan 18/18。
- Python 由 **44 → 45**：新增 `scripts/tests/test_ui_theme_contrast.py` 1 个测试方法；`test_ui_font_glyphs.py` 保持 1 个方法并加 8bpp/kerning/无绝对路径/新字体名断言。
- 门禁 `scripts/checks/run_all.py` 5/5；目标构建无 warning/error；最终 `nomi_display.bin`、DIRAM、heap/PSRAM/stack/flushes 记录在计划结果与 07 §4。
- 真机由用户确认：Nocturne 配色/层次、字体抗锯齿与字重层级、间距、卡片/按钮/进度环/状态、无缺字/溢出/重叠、触摸计数与重启恢复。用户未接受则继续迭代，不得合并。

---

### Task 1: Nocturne 颜色角色表与对比度测试

**Files:**
- Modify: `components/core_ui/include/nomi/ui.h`
- Modify: `components/core_ui/src/ui_theme_table.c`
- Modify: `components/core_ui/src/ui_theme.c`
- Modify: `tests/host/test_core_ui_theme.c`
- Add: `scripts/tests/test_ui_theme_contrast.py`

**Interfaces:**
- Consumes: 3d 的 `core_ui_color_role_t`（现有 8 个值顺序不变）与 `core_ui_theme_rgb()`/`core_ui_color()`。
- Produces: 在 `CORE_UI_COLOR_WARNING` 之后依次追加 `CORE_UI_COLOR_SURFACE_RAISED`、`CORE_UI_COLOR_BORDER`、`CORE_UI_COLOR_TEXT_SECONDARY`、`CORE_UI_COLOR_ACCENT_SOFT`。`core_ui_theme_rgb()` 对 12 个角色返回上表 RGB，无效返回 0；`core_ui_color()` 有效范围到 `CORE_UI_COLOR_ACCENT_SOFT`，无效回落 `CORE_UI_COLOR_TEXT`。

- [ ] **Step 1: 更新主机颜色断言并新增对比度测试（RED）**

  `tests/host/test_core_ui_theme.c` 的 `test_color_roles` 改为断言 12 个 RGB 值（上表精确值），仍断言 `(core_ui_color_role_t)99` 返回 0；本任务不改字号断言（Task 2 更新）。

  新增 `scripts/tests/test_ui_theme_contrast.py`，一个测试方法 `test_palette_contrast_pairs`：读取 `components/core_ui/src/ui_theme_table.c`，用正则解析
  `case CORE_UI_COLOR_<ROLE>: return 0x<6 hex>u;`，断言 12 个角色全部存在；按 WCAG 相对亮度计算并断言：
  - `TEXT`/`TEXT_SECONDARY`/`TEXT_MUTED`/`ACCENT`/`DANGER`/`SUCCESS`/`WARNING` 分别在 `BG`、`SURFACE`、`SURFACE_RAISED` 上 ≥ 4.5；
  - `BG` 在 `ACCENT` 上 ≥ 4.5；
  - `ACCENT` 在 `ACCENT_SOFT` 上 ≥ 3.0。

- [ ] **Step 2: 运行测试确认 RED**

  Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host -R test_core_ui_theme --output-on-failure`；Expected: FAIL（颜色值或枚举不匹配）。
  Run: `python3 scripts/tests/test_ui_theme_contrast.py -v`；Expected: FAIL（缺少新角色/新值）。

- [ ] **Step 3: 实现枚举、颜色表与有效范围**

  在 `nomi/ui.h` 的 `core_ui_color_role_t` 末尾追加 4 个新角色；`ui_theme_table.c` 写入 12 个 RGB 值；`ui_theme.c` 的 `core_ui_color()` 上界改为 `CORE_UI_COLOR_ACCENT_SOFT`。不要改函数签名、头文件包含关系或旧枚举顺序。

- [ ] **Step 4: 运行 GREEN 回归并提交**

  Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`（18/18）。
  Run: `cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g' && cmake --build build/host-asan && ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/host-asan --output-on-failure`（18/18）。
  Run: `python3 -m unittest discover -s scripts/tests`（45 项，OK）。
  Run: `git diff --check -- . ':(exclude)components/cjson'`。
  Commit: `git add components/core_ui/include/nomi/ui.h components/core_ui/src/ui_theme_table.c components/core_ui/src/ui_theme.c tests/host/test_core_ui_theme.c scripts/tests/test_ui_theme_contrast.py && git commit -m "feat: refine ui palette to nocturne roles"`。

---

### Task 2: 8bpp/kerning 字体与字号/字重升级

**Files:**
- Modify: `scripts/tools/generate_ui_fonts.py`
- Modify: `scripts/tests/test_ui_font_glyphs.py`
- Modify: `components/core_ui/src/ui_theme.c`
- Modify: `components/core_ui/src/ui_theme_table.c`
- Modify: `components/core_ui/CMakeLists.txt`
- Modify: `components/core_ui/fonts/README.md`、`ui_glyphs.txt`（仅当出现新字符时）
- Delete: `components/core_ui/fonts/nomi_font_title_20.c`、`nomi_font_h1_32.c`
- Create (regenerated): `components/core_ui/fonts/nomi_font_title_22.c`、`nomi_font_h1_36.c`
- Regenerate: `components/core_ui/fonts/nomi_font_caption_14.c`、`nomi_font_body_16.c`、`nomi_font_label_bold_16.c`
- Modify: `tests/host/test_core_ui_theme.c`（字号断言）

**Interfaces:**
- Consumes: Task 1 的 12 色表和 `core_ui_font_role_t` 现有 5 个值。
- Produces: 字体符号 `nomi_font_caption_14`、`nomi_font_body_16`、`nomi_font_label_bold_16`、`nomi_font_title_22`、`nomi_font_h1_36`；`core_ui_theme_font_size()` 返回 CAPTION 14、BODY 16、LABEL_BOLD 16、TITLE 22、H1 36；`core_ui_font()` 映射 TITLE→title_22、H1→h1_36，其余不变。

- [ ] **Step 1: 更新字体/字号测试并观察 RED**

  `test_core_ui_theme.c` 的 `test_font_sizes` 断言 TITLE 22、H1 36，其余 14/16/16 不变，无效角色仍 0。
  `test_ui_font_glyphs.py`：`FONT_NAMES` 改为新 5 个符号；断言旧 `nomi_font_title_20.c`/`nomi_font_h1_32.c` 不存在；每个生成文件包含 `.bpp = 8`、非空的 kerning 描述（`.kern_dsc = &` 且不是 `NULL`）、`-o <name>.c`（相对输出）且不含 `-o /` 绝对路径；文件以单个换行结尾，不出现连续两个结尾换行。保留 OFL/README/字形清单/源字符串扫描/码点覆盖断言。
  Run: `python3 scripts/tests/test_ui_font_glyphs.py -v`；Expected: FAIL（旧字体名/旧 4bpp/无 kerning/路径）。

- [ ] **Step 2: 更新生成脚本与字体 README**

  `VARIANTS` 增加 `Medium 500`；`ROLES` 设为上表 5 行；`--bpp 8`，移除 `--no-kerning`；调用 `lv_font_conv` 时在临时工作目录以相对 `-o <name>.c` 生成，再读取结果、去除多余结尾空行、写回 `components/core_ui/fonts/<name>.c`。README 更新为 8bpp/kerning/400-500-600 三字重、新字体名与生成说明。不得改 `OFL.txt`。

- [ ] **Step 3: 生成字体并更新映射/构建/字号**

  确保源字体在 `/tmp`（否则按 Scope 命令下载）并校验 SHA-256；运行 `python3 scripts/tools/generate_ui_fonts.py --font /tmp/NotoSansSC-var.ttf`；删除旧 `title_20.c`/`h1_32.c`。更新 `ui_theme.c` 的 `LV_FONT_DECLARE`/返回、`CMakeLists.txt` 字体源列表、`ui_theme_table.c` 的 22/36 字号。若脚本报告缺字，更新 `ui_glyphs.txt` 后重新生成（当前 gallery 字符串不新增字符，预期保持 128 个非 ASCII）。

- [ ] **Step 4: 回归、目标构建与提交**

  Run: `ctest --test-dir build/host --output-on-failure`（18/18）、ASan 18/18、`python3 -m unittest discover -s scripts/tests`（45，OK）。
  Target（`set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u`）：`idf.py -B build/target build`；Expected: 无 warning/error，链接到新 `title_22`/`h1_36`；用 `find build/target ... nomi_font_*.c.obj | xargs size` 与 `idf.py -B build/target size` 记录字体对象/镜像/DIRAM，确认旧字体不再被链接。
  Run: `git diff --check -- . ':(exclude)components/cjson'`；检查生成文件不含本机绝对路径/连续 EOF 空行后，提交 `git add components/core_ui scripts/tools/generate_ui_fonts.py scripts/tests/test_ui_font_glyphs.py tests/host/test_core_ui_theme.c && git commit -m "feat: render ui fonts at 8bpp with kerning"`。

---

### Task 3: v1 控件视觉重设计

**Files:**
- Modify: `components/core_ui/include/nomi/ui_widgets.h`
- Modify: `components/core_ui/src/ui_widgets.c`

**Interfaces:**
- Consumes: Task 1 的 12 个颜色角色、Task 2 的字体映射、LVGL 9.4 `lv_obj_set_style_arc_rounded`/`lv_arc_set_mode`/`LV_STATE_PRESSED`。
- Produces: 函数签名不变；`nomi_status_kind_t` 在原 `ERROR=2` 后追加 `NOMI_STATUS_READY=3`；控件视觉参数按 Scope §3；头文件补充线程/所有权契约注释。

- [ ] **Step 1: 更新头文件枚举与契约注释**

  `nomi_status_kind_t` 追加 `NOMI_STATUS_READY`；说明：主题/控件仅在 UI 任务调用，创建对象归父对象树所有（删除父对象或显式 `lv_obj_delete` 即可），回调在 UI 任务执行，`user_ctx` 为借用指针、须在按钮存活期间有效，库只释放内部包装上下文。不得改任何函数签名。

- [ ] **Step 2: 更新 `ui_widgets.c` 视觉参数**

  - button：160×52、radius 26、`ACCENT` 填充/`BG` 文字、`LABEL_BOLD`、边框/阴影 0、pad 12、`LV_STATE_PRESSED` 背景 `LV_OPA_80`、`LV_OBJ_FLAG_CLICK_FOCUSABLE`；callback ctx 逻辑保持。
  - card：radius 24、padding 20、1px `BORDER` 描边（`border_opa=LV_OPA_COVER`）、`SURFACE`、无阴影/不可滚动。
  - list：`pad_row=14`，其余透明/无边框/flex 纵向/可滚动/交叉居中不变。
  - ring：track `ACCENT_SOFT`、indicator `ACCENT`；`lv_arc_set_mode(arc, LV_ARC_MODE_NORMAL)`；`LV_PART_MAIN`/`LV_PART_INDICATOR` 均 `lv_obj_set_style_arc_rounded(arc, true, ...)`；no knob/不可点击与 24..466、2..size/2 约束不变。
  - status：新增 READY 分支（`LV_SYMBOL_OK`、`"就绪"`、`SUCCESS`）；ERROR 改 `DANGER`；LOADING/EMPTY 仍 `TEXT_MUTED`。无效 kind 仍回落 EMPTY，`set_text` 仍更新子索引 1。

- [ ] **Step 3: 目标构建、回归与提交**

  Run: `idf.py -B build/target build`（无 warning/error；确认新控件代码被编译）。
  Run: CTest 18/18、ASan 18/18、Python 45（`ui_widgets.c` 新字符串均在字形清单/字体中）。
  Commit: `git add components/core_ui/include/nomi/ui_widgets.h components/core_ui/src/ui_widgets.c && git commit -m "feat: refine ui kit visual styling"`。
  记录 TDD 例外：控件外观只在 LVGL/目标运行，主机测试不编译 LVGL；由目标构建 + Task 5 真机验收覆盖。

---

### Task 4: 重排 `smoke` gallery

**Files:**
- Modify: `components/apps/smoke/src/smoke_app.c`

**Interfaces:**
- Consumes: Task 1-3 的 Nocturne 角色、8bpp 字体、新控件外观与 `NOMI_STATUS_READY`。
- Produces: 与 3d 相同的 descriptor/settings/logs/lifecycle；新 gallery 排版；`s_state` 只保留 `ctx`、`greeting_label`、`tap_label`、`tap_count`。

- [ ] **Step 1: 按 Scope §4 改写 `smoke_activate` 排版**

  - list 380×380 居中，`lv_obj_set_flex_align(list, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER)`，保持 `pad_row=14`。
  - eyebrow `"框架自检 · UI KIT"`（`CAPTION`/`TEXT_MUTED`，`letter_space=1`）；H1 `"诺米"`（`TEXT`）。
  - card 336×132；设 `pad_all=19` 抵消 1px 边框，设为 flex 行、`LV_FLEX_ALIGN_START/CENTER/CENTER`、`pad_column=20`。ring `(92, 6)` 值 62；`62%`（`LABEL_BOLD`/`TEXT`）居中。
  - 卡片右侧透明文本列：宽 184、高 `LV_SIZE_CONTENT`、无边框/内边距/滚动、纵向 flex、`pad_row=4`；`问候语`（`CAPTION`/`TEXT_MUTED`）+ greeting（`TITLE`/`TEXT`，宽 184，`LV_LABEL_LONG_MODE_DOTS`）。
  - 操作行：透明 flex 行（`LV_SIZE_CONTENT`、`pad_all=0`、无边框、无滚动、行方向、居中对齐、`pad_column=16`）；默认按钮 `"点我"` + 点击标签 `"点击: 0"`（`CAPTION`/`TEXT_SECONDARY`）；`s_state.tap_label` 保持原回调更新逻辑。
  - 状态 `nomi_status_create(list, NOMI_STATUS_READY)` 后 `nomi_status_set_text(status, "组件就绪")`。
  - 所有颜色/字体通过角色获取；只保留必要的 LVGL 布局/透明容器/letter_space/long_mode 设置。`read_greeting`、`smoke_on_config`、`smoke_tap_cb`、descriptor 与日志保持。

- [ ] **Step 2: 构建并验证结构/字形**

  Run: `python3 -m unittest discover -s scripts/tests`（45，OK；确认新/保留字符串均在字形清单与字体）。
  Run: `idf.py -B build/target build`；Expected: 无 warning/error。
  Run: `idf.py -B build/target size`，记录镜像/DIRAM。
  Run: `ctest --test-dir build/host --output-on-failure`（18/18）、ASan 18/18。
  Run: `git diff --check -- . ':(exclude)components/cjson'`。
  Commit: `git add components/apps/smoke/src/smoke_app.c && git commit -m "feat: redesign smoke gallery layout"`。

- [ ] **Step 3: 自检**

  检查：gallery 五行结构完整；`list` 内边距/居中不裁切；gallery card `pad_all=19` 抵消 1px 边框后内容区为 `336-2×(19+1)=296` 宽、`132-2×(19+1)=92` 高，等于 `92+20+184` 宽且适配 92 高进度环（card 控件默认 padding 仍 20）；`greeting` 省略模式生效条件；按钮回调与计数标签仍连接；`smoke_on_config` 仍更新 `s_state.greeting_label`。

---

### Task 5: 目标构建、真机刷写与用户视觉验收（含迭代门禁）

**Files:** 无（如需调整，回到 Task 1-4 对应文件并重新验证）。

**Interfaces:**
- Consumes: Task 4 的固件提交；设备 `/dev/cu.usbmodem101`；保留的 NVS/data。
- Produces: 用户接受的固件提交与真机证据（版本、镜像、启动/触摸/重启日志、资源）。未获接受不得进入 Task 6。

- [ ] **Step 1: 在 Task 4 提交上构建**

  Run: `set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u; idf.py -B build/target build`；确认无 warning/error；记录 `nomi_display.bin` 大小/factory 余量、DIRAM、5 个字体对象大小与总 rodata。

- [ ] **Step 2: 刷写（不擦除）并采集日志**

  Run: `idf.py -B build/target -p /dev/cu.usbmodem101 flash`（不得执行 erase）；确认 hash verified。
  启动监视（后台任务记录到 `/tmp/nomi-3e-device-*.log`），等待启动后检查：`App version` 等于 Task 4 提交 SHA、8MB PSRAM、CO5300 466×466、CST9217 ready、`smoke activate ... ui_task=1`、`shell ready active=smoke (restored current)`、`greeting already applied`、无 panic/Guru/WDT/assert/E 日志；`ui stats` 记录 `stack_hwm`、`heap_free`、`psram_free`、`flushes`。
  请用户点击“点我”，检查串口 `tap count` 与画面计数；停止监视后重启一次，确认 current/greeting 恢复、无错误。记录所有证据到账本/计划，不提交日志。

- [ ] **Step 3: 请用户验收美观与触摸**

  向用户明确询问：Nocturne 黑/蓝黑/冰蓝层次是否协调；8bpp 字体是否更细腻、36/22/16/14 层级与字重是否舒服；卡片/圆角描边、胶囊按钮、圆头进度环、间距是否美观；是否有缺字/模糊/锯齿/重叠/裁切；按钮触摸是否正常。
  - 用户接受：记录“用户已确认配色/字体/布局/触摸正常”，继续 Task 6。
  - 用户指出配色、字体或布局不满意：不得将其视为小修自行结束；按反馈调整 Task 1-4（必要时增加对比度对或重新生成字体），运行全部相关测试，重建、重刷、重采日志并再次请用户确认。
  - 用户报告显示/触摸异常：先复现并捕获日志，按系统化调试修复；涉及固件则重刷复验，不合并。
  - 把每次迭代的固件提交、最终证据与用户结论写入 `.superpowers/sdd/2026-12-31-ui-visual-refinement/progress.md` 与本计划 Execution Results。

- [ ] **Step 4: 记录最终设备状态**

  在最终接受的固件提交上（若之后只有文档改动，设备保持该提交）记录 App version、镜像/余量、DIRAM、stack_hwm、heap_free、psram_free、flushes、tap count、重启恢复与用户确认。设备保持未擦除 NVS/data。

---

### Task 6: 规范、文档与追溯同步

**Files:**
- Modify: `docs/design/11-共享UI-Kit规范.md`
- Modify: `docs/design/01-系统架构与线程模型.md`、`02-App框架与SDK规范.md`、`03-Core服务接口规范.md`、`07-测试与验收规范.md`、`docs/design/README.md`
- Modify: `docs/design/traceability/ui.csv`、`docs/design/traceability/README.md`
- 不修改: `docs/apps/today/UI设计.md`（Today 设计保留，后续按其设计实现）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划
- Read/confirm: `components/core_ui/fonts/README.md`

**Interfaces:**
- Consumes: Task 1-5 的最终设计值、测试计数、目标构建/设备证据与用户结论。
- Produces: 规格/状态/追溯与实现一致；`11` 规范 v1.1 记录 Nocturne 12 色、8bpp/kerning 三字重、新字号/字体名、控件外观、READY、线程/所有权、gallery 布局与真机证据。

- [ ] **Step 1: 更新 11 规范**

  主题名改为 Nocturne（说明 3e 起取代 3d Classic 基线）；颜色表改 12 色/对比度配对/禁用 `TEXT_MUTED`+`ACCENT_SOFT`；字体表改 22/36、400/500/600、8bpp/kerning/新字体名；控件表更新按钮/卡片/列表/环/状态（含 READY 与 ERROR=DANGER）；加入头文件线程/所有权契约；gallery 版式改 380×380/336×132/92×6/READY/无“进度”标签；更新资源/真机证据、测试数量与未实现边界。

- [ ] **Step 2: 同步设计/测试/追溯/状态文档**

  - 01：3.2 文件/字体说明、3.5/3.6 UI/状态描述、5.1 资源实测、ARC-01 头边界说明（Nocturne/8bpp 子集）。
  - 02：§2 头清单/§9.4 状态（3e 主题/字体/控件/gallery；仍无 Today/launcher/产品 APP）。
  - 03：§2.1/§2.2 实现状态（12 色/8bpp/READY/gallery；仍无运行时换肤等）。
  - 07：修订行、§3 T-UNIT-UI-02（12 色/新字号/对比度/8bpp/kerning/字体名）、§4 测试计数（CTest 18/18、ASan 18/18、Python 45、门禁 5/5）与 3e 真机证据/用户视觉确认；T-COMP-UI-02 的 gallery 描述/证据同步。保留 3a-3d 历史数值，不改写历史。
  - 追溯：`ui.csv` 更新 T-UNIT-UI-02/T-COMP-UI-02 说明（不虚构新测试 ID；如需新增 ID 先同步 registry/07）；`traceability/README.md` 同步当前状态。
  - `docs/design/README.md`：11 规范状态/版本、资源已测数值与 Today 设计保留说明（后续按现有 Today 设计实现）。
  - 不修改 `docs/apps/today/UI设计.md`；在 01/02/11 说明 Today 的既有设计保留、后续按其设计实现，3e 不修改其色板/原型。
  - README/AGENTS/CONTEXT：3e 状态改为已实现并真机验证，列出新固件提交/镜像/测试数与用户“先目前这样、继续下一轮”的反馈（不表述为最终美学冻结）；下一批仍为 Today/启动器等待计划；移除过期“Classic/4bpp/8 色”当前状态表述，保留历史记录。

- [ ] **Step 3: 文档门禁与提交**

  Run: `python3 scripts/checks/check_links.py --repo-root .`、`python3 scripts/checks/check_traceability.py --repo-root .`、`python3 scripts/checks/run_all.py --repo-root .`；Expected: 全部通过（5/5）。
  Commit: `git add README.md AGENTS.md docs components/core_ui/fonts/README.md`（按实际改动）`&& git commit -m "docs: record nocturne visual refinement"`。
  注意：只在实际测试/真机/用户确认后写入“完成/通过/接受”，不提前宣称。

---

### Task 7: 全量验证、fresh 评审、合并与 CI

**Files:** 无新功能文件；按评审/验证结果修复受影响文件。

**Interfaces:**
- Consumes: Task 1-6 分支提交、设备证据、用户接受结论。
- Produces: 合并到 `main` 的可回退提交、远端 `design-guards` 通过、最终报告与账本。

- [ ] **Step 1: 分支最终验证**

  Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`（18/18）。
  Run: ASan/UBSan 18/18；`python3 -m unittest discover -s scripts/tests`（45，OK）；`python3 scripts/checks/run_all.py --repo-root . --base 984c041 --head HEAD`（5/5）。
  Run: `idf.py -B build/target build`（在分支 HEAD；仅文档提交后也应重建目标，确认最终代码可构建）；记录镜像/DIRAM，确认无 warning/error。
  Run: `git diff --check -- . ':(exclude)components/cjson'` 与 `git diff --check 984c041..HEAD -- . ':(exclude)components/cjson'`：工作树必须干净；提交范围若只剩 `OFL.txt` 上游行尾空白，按 3d 记录为已知例外，其他空白/EOF 问题须修复。检查 `git status`、无 TTF/日志/sdkconfig/managed_components/构建产物入库。

- [ ] **Step 2: Fresh whole-branch 评审**

  派发只读评审（base `984c041`，head 分支 HEAD），重点：颜色对比度/角色顺序/无效回落、8bpp/kerning 字体资产与生成脚本、CMake/符号/文档一致性、控件参数/回调所有权、gallery 安全区/动态 greeting/字形、用户视觉接受证据、资源/构建结论、测试与文档是否同步、无范围蔓延。分类 Critical/Important/Minor；Important/Critical 修复并重新跑对应验证；涉及固件的修复必须重刷并重新请用户确认视觉/触摸，再更新证据。

- [ ] **Step 3: 合并 `main`、复跑与推送**

  `exit_worktree` 回到主工作区；`git merge --ff-only ui-visual-refinement`；在主工作区重新跑主机 CTest 18/18、ASan 18/18、Python 45、`run_all` 5/5、目标构建（重新生成 `sdkconfig` 后确认 8bpp 字体/ARC/FLEX 配置一致）；`git push origin main`；记录 HEAD SHA。

- [ ] **Step 4: 核实远端 CI 与账本收尾**

  轮询 GitHub Actions：`design-guards` 应成功；`host-tests` 若失败于已知 `Build host tests`（2c Linux 构建问题）按用户指示不调查，本地 18/18 另记。把合并/CI/设备最终状态与评审结论写入 `.superpowers/sdd/2026-12-31-ui-visual-refinement/progress.md`；`todo_write` 收尾；向用户报告实现、真机视觉确认、测试、评审、提交与 CI。

---

## Execution Results（2026-12-31）

- **提交**：Task 1 `877b5d2`（Nocturne 12 色角色表 + WCAG 对比度测试）；Task 2 `e8556cd`（8bpp/kerning/400-500-600 五字体、新符号名、生成器规范化、字号 22/36）；Task 3 `21e4d27`（v1 控件视觉与 READY/头文件契约）；Task 4 `075b1ce`（`smoke` Nocturne 圆屏 gallery）。文档同步与评审提交见后续。
- **主机/工具验证**：CTest **18/18**（`test_core_ui_theme` 2 函数：12 色 RGB/5 字号/无效角色）；ASan/UBSan **18/18**；Python **45**（新增 `test_ui_theme_contrast` 1：12 色 WCAG 配对；`test_ui_font_glyphs` 加强 8bpp/kerning/新字体名/无旧文件/相对输出路径/单 EOF）；`run_all.py` 5/5；工作树 `git diff --check` 干净。
- **字体/授权**：同一源字形（SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`）实例化 Regular 400/Medium 500/SemiBold 600；`lv_font_conv@1.5.3` 生成 8bpp/no-compress/kerning 5 个字体（各 223 字形；`title_22`/`h1_36` 取代 `title_20`/`h1_32`，旧文件已删除）；生成器使用相对 `-o` 和单个 EOF 换行；`OFL.txt` 保持上游原样；源 TTF 不提交。
- **目标构建**：`nomi_display.bin` **992352 字节 / 0xf2460**（factory 余量 `0x50dba0`/**84.23%**），DIRAM 206405/341760（**60.39%**）；5 个字体对象合计 **357533 字节**（body 39493、caption 31977、h1 173172、label 40759、title 72132）；无 warning/error。
- **设备（未擦除 NVS/data）**：初始验证固件 `326545b`；启动日志 `/tmp/nomi-3e-device-1.log` 确认 App version `326545b`、8 MB PSRAM、`CO5300 466x466`/`CST9217`、`smoke activate ... ui_task=1`、`shell ready active=smoke (restored current)`、`greeting already applied`、`tap count=1`、`ui stats stack_hwm=1300 heap_free=7183592 psram_free=7005852`、无 panic/WDT/错误；`flushes` 2→6。重启 `/tmp/nomi-3e-device-2.log` 确认 current/greeting 恢复、无错误，`flushes=1`。评审修复后最终固件 `075b1ce` 重新刷写：`/tmp/nomi-3e-device-3.log`（启动）与 `/tmp/nomi-3e-device-4.log`（重启）确认 App version `075b1ce`、PSRAM/CO5300/CST9217、`smoke activate ... ui_task=1`、`restored current=smoke`、`greeting already applied`、无 panic/WDT/错误；资源数值相同，触摸路径未改（`tap count=1` 记录于 `326545b`）。
- **资源变化**：相对 3d，heap/PSRAM 空闲各减少 **199840 字节**（5 个 8bpp/kerning 字体经 `SPIRAM_RODATA` 映射；字体对象 158KB→357533 字节）；镜像 0xc1520→0xf2460；仍无完整资源预算，后续 Today/网络任务/性能测试继续校准。
- **用户验收记录**：2026-12-31 查看设备后反馈“先目前这样，，第一个APP已经做了设计，到时按照设计来实现就行。继续下一轮计划。”——保留当前 Nocturne 视觉继续后续计划；Today 设计保留，后续按现有设计实现，3e 未修改 Today 色板/原型。该反馈不是最终美学冻结，也不构成 Today/Step 3 完成声明。
- **评审修复**：README 当前状态重写为 3e 现状（历史 3d 留在 07/计划列表）；AGENTS/CONTEXT/07 修订行同步；gallery card 因 1px border 将 `pad_all` 覆盖为 19，得到 296×92 内容区（92 环+20 间距+184 文本列），目标固件重建/重刷并复验。
- **遗留/后续**：Today 四风格及专用数字字体/天气图标/完整汉字集按 Today 设计后续实现；启动器/系统页面 UI、多 APP 切换、动画/滚动性能、按键 indev/手势、网络/时间/天气、动作/控制面、`core_log`、完整并发压力、旋转/局部刷新/PPA 与 2d-b 仍待后续计划。`T-INT-UI-01`、`T-INT-APPSWITCH-01`、`T-INT-UI-THREAD-01`、`T-COMP-SCOPE-01` 仍为 planned/部分覆盖。

### Whole-Branch Review（2026-12-31）

- 评审范围 `0862f94..01b423f`，fresh 只读评审员；复核 CTest 18/18、ASan/UBSan 18/18、Python 45、run_all 5/5、12 色 WCAG 比例、5 个 8bpp/kerning 字体（223 字形/相对 Opts）、gallery 行高/安全圆计算、设备日志、无 TTF/日志/sdkconfig 入库、Today 设计未改。
- 结论：**With fixes — 0 Critical / 1 Important / 4 Minor**；实现、字体、测试与设备证据一致。
- **Important（已修复）**：`README.md` 开头“当前状态”仍把 3d Classic/`4993e51`/Python 44/`0xc1520` 当作现状。已重写为 3e Nocturne/`075b1ce`/Python 45/`0xf2460`/余量 84.23% 的当前摘要，3d 仅以历史基线出现在 07/计划列表。
- **Minor（已处理）**：`AGENTS.md` 当前阶段 bullet 将 3d Classic/4bpp 标为已被 3e 精修取代的初版基线；`docs/CONTEXT_HANDOFF.md` 主机测试计数 Python 44→45；`07` 修订行补上 3e 条目；gallery card 因 1px border 实际内容区为 294×90，已把 gallery card `pad_all` 覆盖为 19 得到 296×92（92 环+20 间距+184 文本列完整适配），并修正计划/11/01 的内容区算术；目标固件在修复后重建、重刷并复验。
- **记录为后续（不阻塞）**：评审建议进一步为每个字体断言 `--size`/源字重变体、主机枚举数值断言、生成器自动清理非 ROLES 旧字体；当前测试已覆盖新字体名/8bpp/kerning/无旧文件/相对路径/单 EOF，README 摘要已缩短避免历史与现状混排。OFL 上游空白保持原样。

## Verification Notes

- 本计划只改变视觉表现与追加枚举；不新增依赖、不引入第二个主题系统、不修改 APP SDK/Shell/存储/控制面。
- 若用户希望更暖的方向（如香槟金/暖白）或更强烈的强调色，先调整 Scope §1 色表与对比度、Task 1 测试，再确认并执行；不要在执行中静默偏离已确认的 Nocturne 方向。
- “字体更精细”不能只以大字号宣称：必须同时交付 8bpp/kerning、字重层级、真机用户目视确认；若用户仍认为不够，继续调整字号、字重或字体后重新验证。
- 8bpp/kerning 的资源代价以实测为准；若目标构建/PSRAM/UI 稳定性出现异常，先修复再刷机，不得删减对比度/字形覆盖测试来通过。
- 完成声明必须对应最终设备上实际运行、用户实际确认的提交；文档提交后如固件未再改动，设备可保持该固件提交。
