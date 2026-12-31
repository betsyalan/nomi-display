# 11 共享 UI Kit 规范（v1）

> 状态：v1.0（随 3d 落地，2026-12-31；主题/字体/颜色/v1 控件已实现并真机验证）
> 相关：[01-系统架构与线程模型](01-系统架构与线程模型.md) ARC-01/11/12/29、[02-App框架与SDK规范](02-App框架与SDK规范.md) §2/§7、[03-Core服务接口规范](03-Core服务接口规范.md) §2.1/§2.2、[07-测试与验收规范](07-测试与验收规范.md) §3/§4、[Today UI 设计](../apps/today/UI设计.md) §2-§4

## 1. 范围与边界

`core_ui` 的主题/字体/颜色/安全区与 v1 共享控件，供 APP/Shell 组合使用，不负责 APP 业务布局。首期使用**固定 Classic AMOLED 主题**；不含运行时主题切换、四套 Today 样式、Today 专用数字字体/天气图标、图片/图标资源系统、通用数据绑定、动作/控制面或产品 APP。所有控件只能在 UI 任务创建/更新，只能操作传入的 parent 子树，不创建任务/定时器、不修改全局 screen/主题/系统对象。

## 2. 公共头与 LVGL 边界

| 头 | 内容 | 是否包含 LVGL |
| --- | --- | --- |
| `nomi/ui.h` | 作用域/屏幕信息/UI 任务查询；`core_ui_font_role_t`/`core_ui_color_role_t` 枚举；`lv_obj_t` 前置声明 | **否**（主机测试包含它保持 LVGL-free） |
| `nomi/ui_theme.h` | `#include "lvgl.h"` + `nomi/ui.h`；`const lv_font_t *core_ui_font(core_ui_font_role_t role);`、`lv_color_t core_ui_color(core_ui_color_role_t role);` | 是（仅目标/APP） |
| `nomi/ui_widgets.h` | `#include "nomi/ui_theme.h"`；v1 控件与 `nomi_button_cb_t`/`nomi_status_kind_t` | 是（仅目标/APP） |

- `app_sdk.h` 仍只包含 `nomi/ui.h`（不包含 LVGL）；APP 使用主题/控件时显式 include `nomi/ui_theme.h`/`nomi/ui_widgets.h`。主机 CTest/Python 测试不得包含这两个头或编译字体/控件/目标源。
- 主题/字体/颜色/控件的查询与创建/更新函数必须在 UI 任务调用；目标实现以 `assert(core_ui_is_ui_task())` 校验（Debug）。`core_ui_screen_info()` 可任意任务查询（3c 既有约定）。

## 3. 主题与字体（固定 Classic）

**颜色角色**（`nomi/ui_theme.h` 的 `core_ui_color()`；纯 C 表 `src/ui_theme_table.c` 供主机测试）：

| 角色 | RGB | 用途 |
| --- | --- | --- |
| `CORE_UI_COLOR_BG` | `#000000` | 全屏背景（真黑 AMOLED） |
| `CORE_UI_COLOR_TEXT` | `#F2F7FA` | 主文字/时钟数值 |
| `CORE_UI_COLOR_TEXT_MUTED` | `#97A9B8` | 辅助文字/占位 |
| `CORE_UI_COLOR_ACCENT` | `#5DA9FF` | 强调/进度指示/按钮强调 |
| `CORE_UI_COLOR_SURFACE` | `#0E2233` | 卡片/按钮表面/进度轨道 |
| `CORE_UI_COLOR_DANGER` | `#FF6B6B` | 危险/错误语义 |
| `CORE_UI_COLOR_SUCCESS` | `#7EE787` | 成功语义 |
| `CORE_UI_COLOR_WARNING` | `#FFB86B` | 警告/离线状态 |

**字体角色**（`core_ui_font()`，5 个生成字体）：

| 角色 | 字体符号 | 字号/字重 | 用途 |
| --- | --- | --- | --- |
| `CORE_UI_FONT_CAPTION` | `nomi_font_caption_14` | 14 / Regular 400 | 辅助/状态文字 |
| `CORE_UI_FONT_BODY` | `nomi_font_body_16` | 16 / Regular 400 | 正文 |
| `CORE_UI_FONT_LABEL_BOLD` | `nomi_font_label_bold_16` | 16 / SemiBold 600 | 按钮/标签强调 |
| `CORE_UI_FONT_TITLE` | `nomi_font_title_20` | 20 / SemiBold 600 | 标题/卡片主文字 |
| `CORE_UI_FONT_H1` | `nomi_font_h1_32` | 32 / SemiBold 600 | 页面大标题 |

- 无效颜色角色在目标 `core_ui_color()` 回落 `CORE_UI_COLOR_TEXT`；无效字体角色 `core_ui_font()` 返回 NULL，控件回落 `CORE_UI_FONT_BODY`。纯 C 表的无效角色返回 0（主机测试断言）。
- 字体为 Noto Sans SC（OFL-1.1，Google Fonts 可变字体，源 SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`），由 `scripts/tools/generate_ui_fonts.py` 实例化 400/600 后用 `lv_font_conv@1.5.3` 生成 4bpp/`--no-compress`/`--no-kerning` 的 C 字体并提交；**不提交源 TTF、不运行期下载字体**。许可证/来源见 `components/core_ui/fonts/OFL.txt`、`README.md`。
- 字形覆盖：ASCII 0x20-0x7E 始终包含；非 ASCII 字符由 `components/core_ui/fonts/ui_glyphs.txt` 管理（当前为基础 UI Kit/smoke gallery 的 128 个非 ASCII 字符（108 汉字 + 20 标点；每个字体 223 字形，含 ASCII））。`scripts/tests/test_ui_font_glyphs.py` 检查 `ui_widgets.c`/`smoke_app.c` 中每个非 ASCII 字符都在清单且 5 个生成字体都包含所有必需码点。新增 UI 字符串须先更新清单并重新生成字体；Today 的完整字号数字/天气图标/更多汉字由后续 Today/主题计划扩展。
- 安全区固定沿用 3c 的 `466×466 round, safe rectangle (43,43,380,380)`（Today 设计安全圆半径 190px 的初始基线；主题切换/校准留后续）。3d `smoke` gallery 的 list 360×360 居中，card 320×140 位于 380×380 安全矩形内；卡片顶部角点距圆心约 193.6px，略超 Today 半径 190 圆约 3.6px（用户目视确认无裁切）。3d 交付边界以 380×380 安全矩形为准，Today 圆半径 190 的逐像素约束留待 Today UI 实现校准。

## 4. v1 控件契约（冻结签名）

```c
/* nomi/ui_widgets.h */
typedef void (*nomi_button_cb_t)(void *user_ctx);
typedef enum {
    NOMI_STATUS_LOADING = 0,
    NOMI_STATUS_EMPTY,
    NOMI_STATUS_ERROR,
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
- **button**：parent 为 NULL 返回 NULL；默认 160×56、SURFACE 背景、TEXT 文字、圆角 16、无边框/阴影、LABEL_BOLD 字体，标签为子对象并居中；点击在 UI 任务调用 `cb(user_ctx)`（`cb` 可 NULL）；回调上下文由控件分配并在 `LV_EVENT_DELETE` 释放；标签/上下文分配失败时删除按钮并返回 NULL。设置 `LV_OBJ_FLAG_CLICK_FOCUSABLE`，但 v1 无硬件按键 indev（触摸点击已验证）。
- **card**：SURFACE 背景、圆角 16、无边框/阴影、内边距 16、不可滚动；尺寸由调用方设置。
- **list**：透明背景、无边框、内边距 0、纵向滚动、纵向 flex、行间距 8；尺寸由调用方设置；不自动添加子项。
- **progress ring**：基于 LVGL `lv_arc`，size 24..466、width 2..size/2（否则返回 NULL），无旋钮/不可点击；范围 0..100，初始 0；`set_value` 夹紧 0..100 且 NULL 安全；指示 ACCENT、轨道 SURFACE。
- **status**：`LOADING`（`LV_SYMBOL_REFRESH` + `"加载中…"` + TEXT_MUTED）、`EMPTY`（`LV_SYMBOL_LIST` + `"暂无内容"` + TEXT_MUTED）、`ERROR`（`LV_SYMBOL_WARNING` + `"出错了"` + WARNING）；图标使用内置 Montserrat 20，文本 CAPTION；容器纵向 flex 居中、内容自适应；无效 kind 回落 EMPTY；`nomi_status_set_text` 更新第二个子标签（NULL 安全）；无动画/定时器。
- **线程/所有权**：所有函数断言 UI 任务；仅操作传入 parent 的子树，不删除 parent/根；不创建任务/定时器、不使用全局 UI 状态；parent 销毁时子对象由 LVGL 一起删除；控件不保存调用方指针除按钮的 `cb`/`user_ctx`（在按钮销毁时释放）。APP 仍可直接使用 LVGL 做自定义布局（`FR-APP-17`），但样式应优先引用 `core_ui_color`/`core_ui_font` 角色。

## 5. 测试、资源与验收

- 主机：`test_core_ui_theme`（8 色 RGB、5 字体像素、无效角色；CTest 18/18）；`scripts/tests/test_ui_font_glyphs.py`（OFL/README、源字符串字形子集、5 个字体码点覆盖；Python 44）。
- 目标设备（T-COMP-UI-02）：`smoke` 中文主题/控件 gallery 在安全圆内显示 `诺米`/`框架自检`/`进度`/`62%`/`Nomi online`/`点我`/`点击: 0`/`组件就绪`，黑色背景、主题色/卡片/进度环/状态图标正确、无缺字/重叠/溢出；点击 `点我` 后计数更新并记录 `tap count`；重启恢复 `smoke` 与既有配置；无 panic/WDT/错误。设备验收需用户目视/触摸确认。
- 3d 实测（ESP32-S3，固件 `4993e51`）：镜像 `0xc1520` 字节（factory 余量 0x53eae0/87%），DIRAM 206405/341760（60.39%）；5 个字体对象约 158KB rodata；`ui stats`：`stack_hwm=1300`、`heap_free=7383432`、`psram_free=7205692`（较 3c 少约 96KB，因字体/rodata 经 `SPIRAM_RODATA` 映射到 PSRAM，属预期）、`flushes` 随触摸增长；`tap count=1..4`；重启 `restored current=smoke`、`greeting already applied`。原始日志仅本机 `/tmp`，用户确认中文/显示/触摸正常。
- 未实现/后续：运行时主题切换与 Today 四风格、Today 专用 98px/26px 数字字体与天气图标、完整 Today 汉字集、启动器/系统页面 UI、多 APP 切换、按键 indev/手势系统、动画/滚动性能优化、网络/时间/天气、动作/控制面、`core_log`、完整并发压力、2d-b 断电注入。本规范不声称 Today 或 Step 3 全量完成。
