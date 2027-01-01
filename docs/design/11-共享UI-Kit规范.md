# 11 共享 UI Kit 规范（v1）

> 状态：v1.1（Nocturne 主题/字体/控件视觉精修，随 3e 落地，2026-12-31；v1.0 为 3d 初版）
> 相关：[01-系统架构与线程模型](01-系统架构与线程模型.md) ARC-01/11/12/29、[02-App框架与SDK规范](02-App框架与SDK规范.md) §2/§7、[03-Core服务接口规范](03-Core服务接口规范.md) §2.1/§2.2、[07-测试与验收规范](07-测试与验收规范.md) §3/§4、[Today UI 设计](../apps/today/UI设计.md) §2-§4、[12-启动器与系统页面与本地控制设计](12-启动器与系统页面与本地控制设计.md)

## 1. 范围与边界

`core_ui` 的主题/字体/颜色/安全区与 v1 共享控件，供 APP/Shell 组合使用，不负责 APP 业务布局。系统固定主题自 3e 起为 **Nocturne 深色主题**（真黑 AMOLED 底、蓝黑表面、细描边、低饱和冰蓝强调）；不含运行时主题切换、Today 四套样式、Today 专用数字字体/天气图标、图片/图标资源系统、通用数据绑定、动作/控制面。Today 已按独立设计实现（`docs/apps/today/`，2026-12-31）；其四种风格、8 个私有字体、14 种矢量天气图标由 Today 私有实现，不进入共享 UI Kit，也不修改 `core_ui` 字体/主题。所有控件只能在 UI 任务创建/更新，只能操作传入的 parent 子树，不创建任务/定时器、不修改全局 screen/主题/系统对象。

## 2. 公共头与 LVGL 边界

| 头 | 内容 | 是否包含 LVGL |
| --- | --- | --- |
| `nomi/ui.h` | 作用域/屏幕信息/UI 任务查询；`core_ui_font_role_t`/`core_ui_color_role_t` 枚举；`lv_obj_t` 前置声明 | **否**（主机测试包含它保持 LVGL-free） |
| `nomi/ui_theme.h` | `#include "lvgl.h"` + `nomi/ui.h`；`const lv_font_t *core_ui_font(core_ui_font_role_t role);`、`lv_color_t core_ui_color(core_ui_color_role_t role);` | 是（仅目标/APP） |
| `nomi/ui_widgets.h` | `#include "nomi/ui_theme.h"`；v1 控件与 `nomi_button_cb_t`/`nomi_status_kind_t` | 是（仅目标/APP） |

- `app_sdk.h` 仍只包含 `nomi/ui.h`（不包含 LVGL）；APP 使用主题/控件时显式 include `nomi/ui_theme.h`/`nomi/ui_widgets.h`。主机 CTest/Python 测试不得包含这两个头或编译字体/控件/目标源。
- 主题/字体/颜色/控件的查询与创建/更新函数必须在 UI 任务调用；目标实现以 `assert(core_ui_is_ui_task())` 校验（Debug）。`core_ui_screen_info()` 可任意任务查询（3c 既有约定）。
- 头文件线程/所有权契约（3e 补齐注释）：创建对象归父对象树所有（删除父对象或 `lv_obj_delete`）；按钮回调在 UI 任务执行；`user_ctx` 为借用指针，需在按钮存活期间有效；库只释放内部回调上下文包装。

## 3. 主题与字体（固定 Nocturne）

**颜色角色**（`nomi/ui_theme.h` 的 `core_ui_color()`；纯 C 表 `src/ui_theme_table.c` 供主机测试）。前 8 项顺序与 3d 相同，后 4 项在枚举末尾追加；共 12 色。

| 角色 | RGB | 用途 | 在 BG / SURFACE / SURFACE_RAISED 上对比度 |
| --- | --- | --- | --- |
| `CORE_UI_COLOR_BG` | `#000000` | 全屏背景（真黑 AMOLED） | — |
| `CORE_UI_COLOR_TEXT` | `#F2F6FA` | 主文字/标题/关键数值 | 19.34 / 17.60 / 16.17 |
| `CORE_UI_COLOR_TEXT_MUTED` | `#7F8C9A` | 辅助文字/占位 | 6.12 / 5.57 / 5.12 |
| `CORE_UI_COLOR_ACCENT` | `#8FC7F5` | 主按钮填充、进度指示、强调 | 11.66 / 10.61 / 9.75 |
| `CORE_UI_COLOR_SURFACE` | `#0A1016` | 卡片/面板表面 | — |
| `CORE_UI_COLOR_DANGER` | `#E88A8A` | 错误/危险语义 | 8.43 / 7.68 / 7.05 |
| `CORE_UI_COLOR_SUCCESS` | `#86CFA8` | 成功/就绪语义 | 11.50 / 10.47 / 9.62 |
| `CORE_UI_COLOR_WARNING` | `#E8BE82` | 警告语义 | 12.12 / 11.03 / 10.13 |
| `CORE_UI_COLOR_SURFACE_RAISED` | `#111A23` | 抬升表面（后续悬浮层/选中态基色） | — |
| `CORE_UI_COLOR_BORDER` | `#1D2A36` | 1px 卡片/容器描边与分隔（非文本） | — |
| `CORE_UI_COLOR_TEXT_SECONDARY` | `#B8C4D0` | 次级正文/说明 | 11.84 / 10.78 / 9.90 |
| `CORE_UI_COLOR_ACCENT_SOFT` | `#2E4457` | 进度环轨道、强调的柔和底 | — |

- 固定配对：`BG` 文字在 `ACCENT` 上 11.66:1；`ACCENT` 在 `ACCENT_SOFT` 上 5.60:1；`TEXT_MUTED` 在 `ACCENT_SOFT` 上仅 2.94:1，**禁止**用于文字。`scripts/tests/test_ui_theme_contrast.py` 从纯 C 表解析 12 色，校验所有正文/语义色在三种深色表面上的对比度 ≥ 4.5:1、`BG`/`ACCENT` ≥ 4.5:1、`ACCENT`/`ACCENT_SOFT` ≥ 3:1。
- 无效颜色角色：纯 C 表返回 0；目标 `core_ui_color()` 回落 `CORE_UI_COLOR_TEXT`（有效范围到 `CORE_UI_COLOR_ACCENT_SOFT`）。

**字体角色**（`core_ui_font()`，5 个 Noto Sans SC 生成字体，8bpp、`--no-compress`、开启 kerning）：

| 角色 | 字体符号 | 字号/字重 | 用途 |
| --- | --- | --- | --- |
| `CORE_UI_FONT_CAPTION` | `nomi_font_caption_14` | 14 / Medium 500 | eyebrow、辅助标签、状态文字 |
| `CORE_UI_FONT_BODY` | `nomi_font_body_16` | 16 / Regular 400 | 正文 |
| `CORE_UI_FONT_LABEL_BOLD` | `nomi_font_label_bold_16` | 16 / SemiBold 600 | 按钮/关键小标签（62%） |
| `CORE_UI_FONT_TITLE` | `nomi_font_title_22` | 22 / SemiBold 600 | 标题/卡片主文字/greeting |
| `CORE_UI_FONT_H1` | `nomi_font_h1_36` | 36 / Medium 500 | 页面大标题 |

- 无效字体角色 `core_ui_font()` 返回 NULL；控件回落 `CORE_UI_FONT_BODY`；纯 C 表的无效角色返回 0。
- 字体为 Noto Sans SC（OFL-1.1，Google Fonts 可变字体，源 SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`，17,772,300 字节）。`scripts/tools/generate_ui_fonts.py` 用 fontTools 实例化 Regular(400)/Medium(500)/SemiBold(600)，再由 `lv_font_conv@1.5.3` 生成 8bpp/kerning 子集；生成时在临时目录使用相对 `-o` 并规范单个结尾换行，生成文件不含本机绝对输出路径/多余 EOF 空行。**不提交源 TTF、不运行期下载字体**；许可证/来源见 `components/core_ui/fonts/OFL.txt`、`README.md`。`OFL.txt` 保持上游原样。
- 字形覆盖：ASCII 0x20-0x7E 始终包含；非 ASCII 由 `components/core_ui/fonts/ui_glyphs.txt` 管理（当前 180 个非 ASCII 字符；每个生成字体 **275** 字形，含 ASCII；较 3e 的 223 字形新增 52 个中文字符，R1 亮度/熄屏中文标签等 Shell 页面用字）。`scripts/tests/test_ui_font_glyphs.py` 检查 `ui_widgets.c`/`smoke_app.c`/`main/app_shell/src/shell_ui.c` 中每个非 ASCII 字符都在清单且 5 个生成字体包含所有必需码点，并断言 8bpp/kerning、新字体名、无旧字体、相对输出路径与单个 EOF 换行。新增 UI 字符串须先更新清单并重新生成字体；Today 的完整字号数字/天气图标/更多汉字按其设计后续扩展。
- 安全区固定沿用 3c 的 `466×466 round, safe rectangle (43,43,380,380)`（Today 设计安全圆半径 190px 的初始基线；主题切换/校准留后续）。3e `smoke` gallery 的 list 380×380 居中，card 336×132；gallery 将 card 的 `pad_all` 覆盖为 19 以抵消 1px 边框，内容区为 296×92（92×92 进度环 + 20 间距 + 184 文本列、高 92 贴合）；按当前行高/间距估算卡片顶角距圆心约 189px，在 190px 安全圆内（用户选择保留当前视觉继续下一轮，未报告裁切/显示异常）。3e 交付边界以 380×380 安全矩形为准；Today 的逐像素约束按 Today UI 设计实现时校准。

## 4. v1 控件契约（冻结签名）

```c
/* nomi/ui_widgets.h */
typedef void (*nomi_button_cb_t)(void *user_ctx);
typedef enum {
    NOMI_STATUS_LOADING = 0,
    NOMI_STATUS_EMPTY,
    NOMI_STATUS_ERROR,
    NOMI_STATUS_READY,
} nomi_status_kind_t;

lv_obj_t *nomi_label_create(lv_obj_t *parent, const char *text,
                            core_ui_font_role_t font,
                            core_ui_color_role_t color);
void nomi_label_set_text(lv_obj_t *label, const char *text);

lv_obj_t *nomi_button_create(lv_obj_t *parent, const char *text,
                             nomi_button_cb_t cb, void *user_ctx);

lv_obj_t *nomi_card_create(lv_obj_t *parent);
lv_obj_t *nomi_list_create(lv_obj_t *parent);

lv_obj_t *nomi_progress_ring_create(lv_obj_t *parent, int32_t size,
                                    int32_t width);
void nomi_progress_ring_set_value(lv_obj_t *ring, int32_t value);

lv_obj_t *nomi_status_create(lv_obj_t *parent, nomi_status_kind_t kind);
void nomi_status_set_text(lv_obj_t *status, const char *text);
```

- **label**：parent/text 为 NULL 返回 NULL；font/color 使用主题角色（无效字体回落 BODY、无效颜色回落 TEXT）；`nomi_label_set_text` 对 NULL 安全。
- **button**：parent 为 NULL 返回 NULL；默认 **160×52**、`ACCENT` 填充、`BG` 深色文字、全圆角胶囊（radius 26）、无边框/阴影、`LABEL_BOLD` 字体，标签为子对象并居中；按下态背景 `LV_OPA_80`；点击在 UI 任务调用 `cb(user_ctx)`（`cb` 可 NULL）；回调上下文由控件分配并在 `LV_EVENT_DELETE` 释放；标签/上下文分配失败时删除按钮并返回 NULL。设置 `LV_OBJ_FLAG_CLICK_FOCUSABLE`，但 v1 无硬件按键 indev（触摸点击已验证）。
- **card**：`SURFACE` 背景、1px `BORDER` 描边、圆角 24、无阴影、内边距 20、不可滚动；尺寸由调用方设置。
- **list**：透明背景、无边框、内边距 0、纵向滚动、纵向 flex、行间距 14、交叉轴居中；尺寸由调用方设置；不自动添加子项。
- **progress ring**：基于 LVGL `lv_arc`（`LV_ARC_MODE_NORMAL`），size 24..466、width 2..size/2（否则返回 NULL），无旋钮/不可点击；范围 0..100，初始 0；`set_value` 夹紧 0..100 且 NULL 安全；指示 `ACCENT`、轨道 `ACCENT_SOFT`，track/indicator 均圆头。
- **status**：`LOADING`（`LV_SYMBOL_REFRESH` + `"加载中…"` + `TEXT_MUTED`）、`EMPTY`（`LV_SYMBOL_LIST` + `"暂无内容"` + `TEXT_MUTED`）、`ERROR`（`LV_SYMBOL_WARNING` + `"出错了"` + `DANGER`）、`READY`（`LV_SYMBOL_OK` + `"就绪"` + `SUCCESS`）；图标使用内置 Montserrat 20，文本 `CAPTION`；容器纵向 flex 居中、内容自适应；无效 kind 回落 EMPTY；`nomi_status_set_text` 更新第二个子标签（NULL 安全）；无动画/定时器。
- **线程/所有权**：所有函数断言 UI 任务；仅操作传入 parent 的子树，不删除 parent/根；不创建任务/定时器、不使用全局 UI 状态；parent 销毁时子对象由 LVGL 一起删除；控件不保存调用方指针除按钮的 `cb`/`user_ctx`（按钮销毁时释放包装，不释放 `user_ctx`）。APP 仍可直接使用 LVGL 做自定义布局（`FR-APP-17`），但样式应优先引用 `core_ui_color`/`core_ui_font` 角色。

## 5. 测试、资源与验收

- 主机/工具：`test_core_ui_theme`（12 色 RGB、5 字体像素 14/16/16/22/36、无效角色；CTest **18/18**，ASan/UBSan 18/18）；`scripts/tests/test_ui_font_glyphs.py`（OFL/README、源字符串字形子集、5 个 8bpp/kerning 字体码点/新字体名/无旧文件/无绝对输出路径；Python 计数含此 1 项）；`scripts/tests/test_ui_theme_contrast.py`（12 色 WCAG 对比度配对，1 项）；Python **45**；门禁 `run_all.py` 5/5。对比度测试直接解析 `ui_theme_table.c`，与主机 RGB 断言互补。
- 目标设备（T-COMP-UI-02）：`smoke` Nocturne gallery 在安全圆内显示 eyebrow `框架自检 · UI KIT`、`诺米`、卡片内 `62%` 圆头进度环/`问候语`/`Nomi online`、冰蓝胶囊 `点我` + `点击: 0`、READY 图标 + `组件就绪`；真黑背景、蓝黑卡片 + 1px 描边、冰蓝强调、无缺字/重叠/溢出/花屏；点击 `点我` 后计数更新并记录 `tap count`；重启恢复 `smoke` 与既有配置；无 panic/WDT/错误。设备验收由用户目视/触摸确认；用户未接受视觉时不得合并。3e 用户反馈为“先目前这样……继续下一轮计划”，即保留当前 Nocturne 视觉并继续后续计划，同时保留已完成的 Today 设计供后续按其设计实现。
- 3d 实测（ESP32-S3，固件 `4993e51`，历史）：镜像 `0xc1520`（余量 0x53eae0/87%），DIRAM 206405/341760（60.39%）；5 个 4bpp 字体对象约 158KB rodata；`stack_hwm=1300`、`heap_free=7383432`、`psram_free=7205692`（较 3c 少约 96KB，字体/rodata 经 `SPIRAM_RODATA` 映射）、`tap count=1..4`；重启恢复。原始日志仅本机 `/tmp`。
- 3e 实测（ESP32-S3；初始验证固件 `326545b`，评审修复后最终固件 `075b1ce`）：镜像 **992352 字节 / 0xf2460**（factory 余量 `0x50dba0`/84.23%），DIRAM 206405/341760（60.39%）；5 个 8bpp/kerning 字体对象合计 **357533 字节**（body 39493、caption 31977、h1 173172、label 40759、title 72132）；`ui stats`：`stack_hwm=1300`、`heap_free=7183592`、`psram_free=7005852`（较 3d 少 199840 字节，因 8bpp 字体经 `SPIRAM_RODATA` 映射）、`flushes` 2→6、`tap count=1`（`326545b`）；初始重启恢复 `restored current=smoke`、`greeting already applied`、无 panic/WDT/错误；最终 `075b1ce` 仅修正 gallery card `pad_all` 1px，重新刷写后 `/tmp/nomi-3e-device-3.log`/`-4.log` 确认启动/重启恢复、资源相同，触摸路径未改；未擦除 NVS/data。原始日志仅本机 `/tmp`。
- Shell 首期（2027-01-01）：启动器/系统页面/控制中心/设置/语言/自动熄屏/应用管理/电源/确认页已使用本规范现有主题/字体/UI Kit 与安全圆实现（`main/app_shell/src/shell_ui.c`）；无新增共享图标集，未修改 Nocturne 12 色板；新增 Shell 页面中文字符 52 个已加入 `ui_glyphs.txt` 并重新生成 5 个共享字体（223→275 字形），字形覆盖测试将 `shell_ui.c` 纳入源字符串扫描；用户确认 16 张视觉矩阵可读性/安全圆/无缺字/无重叠/对比度正常。
- 字体资源影响（Shell 首期）：生成字体源文件相对 3e 增量 `caption_14 +67,203`、`body_16 +81,935`、`label_bold_16 +85,076`、`title_22 +150,099`、`h1_36 +366,681` 字节；最终干净固件 2,315,488 字节/`0x2354e0`（factory 余量 63%）、DIRAM `261297/341760`（76.46%），见 07 §4 与计划 Execution Results。
- 未实现/后续：运行时主题切换与共享四风格（Today 已以私有资源实现四风格/98px/26px 等专用字体/天气图标，见 `docs/apps/today/`）、按键 indev、动画/滚动性能优化、动作/控制面、`core_log`、完整并发压力、2d-b 断电注入。启动器/系统页面 UI、左右边缘 Shell 手势与多 APP 切换已由 2027-01-01 Shell 首期实现并通过用户确认（多 APP 为临时未提交固件验证）；Today 实现/部分真机验证状态见其设计目录与 07 §4；本规范不声称 Today 或 Step 3 全量完成。


- **实现状态（2027-01-01）**：启动器/系统页面已使用本规范的主题/字体/UI Kit 与安全圆实现；页面内容/控件见 [12](12-启动器与系统页面与本地控制设计.md) SHELL-04。Shell 页面新增的 52 个中文字符已加入 `components/core_ui/fonts/ui_glyphs.txt` 并重新生成 5 个共享字体（当前各 275 字形；`test_ui_font_glyphs.py` 的源文件列表已包含 `shell_ui.c`，字形覆盖强制通过）。本期未新增共享图标集，未修改 Nocturne 色板；控件签名/行为未变，Shell 页面使用 label/button/card 等现有共享控件。
