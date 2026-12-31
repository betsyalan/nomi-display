# 主题/字体/颜色与共享 UI Kit（v1）（3d） Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），已按 `executing-plans` 本地内联完成 Task 1–4 实现、字体生成、构建与设备真机验证（2026-12-31）；fresh whole-branch 评审/合并/远端状态见最终报告与账本。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 完成 Step 3 剩余的主题/字体/颜色/安全区与共享 UI Kit 基础：固定 Classic AMOLED 主题、`core_ui_font`/`core_ui_color` 角色、OFL 中文字体子集、v1 共享控件（label/button/card/list/progress ring/status placeholder），把 `smoke` 测试 APP 更新为中文主题/组件 gallery，并在 ESP32-S3 设备上验证字体/颜色/控件显示与触摸。

**Architecture:** `nomi/ui.h` 保持 LVGL-free（仅新增纯 C 的字体/颜色角色枚举、屏幕信息/作用域）；新增公开 `nomi/ui_theme.h`（包含 `lvgl.h`，声明 `core_ui_font`/`core_ui_color`）与 `nomi/ui_widgets.h`（包含 `lvgl.h`，声明 v1 控件）。纯 C 的角色数值表 `ui_theme_table.c` 供主机测试，目标 `ui_theme.c` 映射生成的字体与颜色，`ui_widgets.c` 仅用公开主题/角色和传入 parent 创建控件。字体由 Noto Sans SC（OFL-1.1）可变字体离线生成子集 C 文件并随固件编译，不提交源 TTF、不在运行期下载。`smoke` 改为使用主题/控件的中文 gallery，保留配置 `greeting`/`on_config`/点击计数与既有 APP 生命周期。

**Tech Stack:** C11、ESP-IDF 6.0.2、LVGL 9.4.0、`lv_font_conv` 1.5.3（Node 22/npx，仅生成期）、fontTools 4.62（静态权重实例化，仅生成期）、Noto Sans SC（OFL-1.1）、CMake/CTest、Python unittest、ESP32-S3 设备。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §2.1（API-10/11）、§2.2；[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §3.1/§3.5/§5.1/§5.2/§6（ARC-01/04/11/12/29）；[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §2/§3.1/§7/§9；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3（T-UNIT-UI-*）、§4（T-COMP-UI-*）；[Today UI 设计](../../apps/today/UI设计.md) §2/§3/§4（Classic 调色板、安全圆、字体用途为初始基线；Today 产品 APP 不在本切片）。

## Global Constraints

- 不修改 3a/3b/3c 已有关键语义与断言（作用域/根容器/App Shell 生命周期/设备验证结论）；不改变 `smoke` 的 id、settings schema、`on_config`/点击计数/当前 APP 恢复行为。
- `nomi/ui.h` 必须保持 LVGL-free，主机测试不得引入 LVGL；LVGL 类型只出现在 `nomi/ui_theme.h`/`nomi/ui_widgets.h` 与目标源文件。`app_sdk.h` 仍只包含 `nomi/ui.h`；APP 需要主题/控件时显式 include `nomi/ui_theme.h`/`nomi/ui_widgets.h`（目标构建）。
- 所有 LVGL 操作（主题/字体/颜色查询与控件创建/更新）必须在 UI 任务；主题/控件创建函数使用 `assert(core_ui_is_ui_task())`。控件不得创建任务/定时器、不得修改全局 screen/主题/系统对象、不得把对象挂到 parent 之外。
- 不引入 `esp_lvgl_adapter`、不复制旧项目实现/字体文件、不提交源 TTF（仅提交生成后的字体 C、OFL 许可证、字形清单/生成脚本/说明）；不在运行期下载字体/引用外部字体路径。
- 固定主题只实现 Classic（Today 的 classic 色板）为初始主题；四种 Today 样式切换、Today 私有数字时钟/温度/天气图标、深色/浅色切换不在本计划。
- 本计划只做 Step 3 的主题/字体/颜色/UI Kit 与 gallery；**不含**启动器/系统页面 UI、多 APP 切换、Today、网络/时间/天气、动作/控制面、`core_log`、旋转/局部刷新/PPA 优化、2d-b 断电注入、`app_post_ui` 非 UI→APP 设备路径或完整并发压力。
- 目标端主题/控件/字体代码无法在主机运行；以主机主题表/字形覆盖测试 + 目标构建 + 真机 gallery 验收验证（记录 TDD 例外）。设备视觉/中文缺字/布局/触摸需用户目视确认；设备刷写不执行擦除，保留 NVS/data。
- 每次代码修复若改变固件行为，必须重新构建、刷写并至少复验启动/屏幕/触摸日志与用户确认；不得声称未验证代码已运行。目标构建环境与 3c 相同：`set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u`，构建目录 `build/target`；主机构建 `build/host`、ASan/UBSan `build/host-asan`。
- 已知 2c 远端 `host-tests` Linux CI 失败按用户指示保持未处理；`design-guards` 应通过。所有完成声明前在本轮实际运行并读取命令输出/退出码。

## Review Focus

- **LVGL 头边界**：`nomi/ui.h`/`app_sdk.h` 仍不含 `lvgl.h`；`nomi/ui_theme.h`/`nomi/ui_widgets.h` 只在目标 APP/目标源文件包含；主机 CTest/Python 不依赖 LVGL 或字体 C；`smoke` 通过 app_sdk 公开依赖获得 core_ui 头，不引入私有头。
- **字体/字形与授权**：5 个角色字体全部由同一 OFL 字体生成、4bpp/`--no-compress`、包含 ASCII 0x21-0x7E 与 `ui_glyphs.txt` 全部非 ASCII 字符；`ui_widgets.c`/`smoke_app.c` 中每个非 ASCII 字符都在字形清单与每个生成字体中；`OFL.txt`、生成脚本、来源 URL/SHA256、README 齐全；源 TTF 不提交、运行期不下载。
- **主题/控件视觉与安全区**：颜色/字号只用 `core_ui_color`/`core_ui_font` 角色，不在 gallery 中写死颜色/字号；gallery 内容全部在 380×380 安全圆内、无缺字/溢出/重叠/花屏；按钮“点我”触摸点击计数增长、progress ring 可见、card/list/status 布局合理；用户目视确认不可由日志替代。
- **UI 任务/所有权**：主题/字体/颜色/控件创建/更新只在 UI 任务；控件只操作传入 parent 子树，不创建任务/定时器、不修改 screen/全局主题、不使用全局可变 UI 状态；`smoke` 回调在 UI 任务执行、删除根由 Shell 完成；无 panic/WDT/错误。
- **构建/资源与兼容**：字体/控件新增代码与常量只编译进目标；`core_ui` CMake 源列表/字体符号名与 `ui_theme.c` 一致；`sdkconfig.defaults` 显式包含 `CONFIG_LV_USE_ARC=y`/`CONFIG_LV_USE_FLEX=y` 并重新生成验证；目标镜像/堆/PSRAM/栈高水位记录更新；`smoke` 既有配置/`on_config`/恢复与 3c 设备数据保持；不擦除设备。

## Scope and Decisions

- **字体**：Noto Sans SC（OFL-1.1）可变字体（Google Fonts，`https://cdn.jsdelivr.net/gh/google/fonts@main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf`，下载文件 SHA256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`，17,772,300 字节）在实现阶段下载到 `/tmp`（不入库），用 fontTools 实例化 `wght=400`（Regular）与 `wght=600`（SemiBold），再用 `npx --yes lv_font_conv@1.5.3` 生成以下 5 个 C 字体（4bpp、`--no-compress`、`--no-kerning`、`--lv-include lvgl.h`）：
  - `nomi_font_caption_14`（Regular 14，`CORE_UI_FONT_CAPTION`）
  - `nomi_font_body_16`（Regular 16，`CORE_UI_FONT_BODY`）
  - `nomi_font_label_bold_16`（SemiBold 16，`CORE_UI_FONT_LABEL_BOLD`）
  - `nomi_font_title_20`（SemiBold 20，`CORE_UI_FONT_TITLE`）
  - `nomi_font_h1_32`（SemiBold 32，`CORE_UI_FONT_H1`）
- **字形清单** `components/core_ui/fonts/ui_glyphs.txt`：ASCII 0x20-0x7E 始终包含；非 ASCII 至少包含下列基础字符（生成脚本会扫描 `ui_widgets.c`/`smoke_app.c`，新增字符串时须同步加入并重新生成）：
  ```text
  诺米框架自检点我点击次数加载中暂无内容出错了成功警告错误在线离线进度主题字体卡片按钮状态正常欢迎组件演示中文英文设置返回确认取消开始完成空列表页面颜色背景表面危险信息就绪未就绪重试失败网络连接时钟日期星期天气温度湿度风速今天年月日时分秒农历问候语首页
  ，。！？：；、（）【】《》“”‘’…—·
  ```
- **主题值（固定 Classic）**：颜色 `BG=0x000000`、`TEXT=0xF2F7FA`、`TEXT_MUTED=0x97A9B8`、`ACCENT=0x5DA9FF`、`SURFACE=0x0E2233`、`DANGER=0xFF6B6B`、`SUCCESS=0x7EE787`、`WARNING=0xFFB86B`；字体像素 `BODY=16`、`TITLE=20`、`H1=32`、`CAPTION=14`、`LABEL_BOLD=16`。无效枚举的纯 C 表返回 0；目标 `core_ui_font` 返回 NULL，`core_ui_color` 回落 `TEXT`（控件对无效字体角色回落 `BODY`）。
- **公共头拆分**：`nomi/ui.h` 定义角色枚举与既有 scope/screen info；`nomi/ui_theme.h`（`#include "lvgl.h"` + `nomi/ui.h`）声明 `const lv_font_t *core_ui_font(core_ui_font_role_t role);` 与 `lv_color_t core_ui_color(core_ui_color_role_t role);`；`nomi/ui_widgets.h`（`#include "nomi/ui_theme.h"`）声明 v1 控件。此为保持主机测试 LVGL-free 的 3d API 决定，实施时同步 03/02 的公开头清单。
- **v1 控件 API（冻结）**：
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
  - label：parent/text 为空返回 NULL；字体/颜色角色无效分别回落 BODY/TEXT；`set_text` 对 NULL 安全。
  - button：默认 160×56、SURFACE 背景、TEXT 文字、圆角 16、无边框/阴影、LABEL_BOLD 字体；点击在 UI 任务调用 `cb(user_ctx)`；`cb` 可为 NULL；parent 为空返回 NULL，子标签创建失败删除按钮并返回 NULL。保留触摸点击；按键焦点仅设置 LVGL 可聚焦标志，不实现硬件按键 indev。
  - card：SURFACE 背景、圆角 16、无边框/阴影、内边距 16、不可滚动；尺寸由调用方设置。
  - list：透明背景、无边框、内边距 0、纵向滚动、纵向 flex、行间距 8；尺寸由调用方设置。
  - progress ring：基于 LVGL `lv_arc`，无旋钮、不可点击；`size` 范围 24..466、`width` 范围 2..size/2，否则 NULL；初始 0，`set_value` 夹紧 0..100（NULL 安全）；指示色 ACCENT、轨道色 SURFACE。
  - status：加载中/空/错误三种占位；图标用内置 Montserrat 20（`LV_SYMBOL_REFRESH`/`LV_SYMBOL_LIST`/`LV_SYMBOL_WARNING`），文本用 CAPTION + TEXT_MUTED（错误用 WARNING），默认文本分别为 `"加载中…"`/`"暂无内容"`/`"出错了"`；`set_text` 更新第二个子标签（NULL 安全）；无效 kind 回落 EMPTY。
  - 所有创建/更新函数断言 `core_ui_is_ui_task()`，不创建任务/定时器、不操作全局 screen/系统对象。
- **`smoke` gallery**：`smoke_app.c` 改用 `nomi_list_create` 作为根内滚动容器（360×360 居中/安全区内），内含 `nomi_label_create` 标题 `"诺米"`（H1/TEXT）与副标题 `"框架自检"`（CAPTION/TEXT_MUTED）、`nomi_card_create` 卡片（含 `nomi_progress_ring_create(84,8)` 值 62、`"进度"` 标签与配置 greeting 标签）、`nomi_button_create("点我", smoke_tap_cb, NULL)`、点击计数标签 `"点击: 0"`（BODY/TEXT）、`nomi_status_create(NOMI_STATUS_LOADING)`；greeting 仍来自 `smoke.greeting`（默认 `Nomi`，先由 3c 数据/自检为 `Nomi online`），`on_config` 用 `nomi_label_set_text` 更新；点击回调记录 `nomi.app.smoke: tap count=<n>` 并更新计数标签；不改变 descriptor id/settings/version 或 `target_selfcheck.c`；不创建任务/定时器、不删除根。具体坐标在实现中调整但全部内容须位于安全圆内、无缺字/溢出。
- **测试与资源**：新增主机 CTest `test_core_ui_theme`（CTest 17→18；主题 RGB/字体像素/无效角色）；新增 Python `scripts/tests/test_ui_font_glyphs.py`（字体文件/字形覆盖/源字符串子集，Python 43→44）；目标设备新增 `T-COMP-UI-02`（主题/中文/字重/UI Kit gallery），更新 07/追溯。目标镜像/堆/PSRAM/栈高水位重新记录（字体常量与控件会增大镜像与 UI 栈使用，不得沿用 3c 数值作为最终预算）。
- **设备**：沿用 `/dev/cu.usbmodem101`、`idf.py -B build/target -p /dev/cu.usbmodem101 flash`、不执行擦除；设备已有 3c 的 `current=smoke`/`greeting=Nomi online` 数据保留，3d 新固件启动应恢复 smoke 并显示 gallery。

---

### Task 1: 主题角色表与主机测试

**Files:**
- Modify: `components/core_ui/include/nomi/ui.h`
- Create: `components/core_ui/private_include/nomi/ui_theme_table.h`
- Create: `components/core_ui/src/ui_theme_table.c`
- Create: `tests/host/test_core_ui_theme.c`
- Modify: `tests/host/CMakeLists.txt`
- Modify: `components/core_ui/CMakeLists.txt`（SRCS 加 `src/ui_theme_table.c`）

**Interfaces:**
- `core_ui_font_role_t`：`CORE_UI_FONT_BODY=0, TITLE, H1, CAPTION, LABEL_BOLD`；`core_ui_color_role_t`：`CORE_UI_COLOR_BG=0, TEXT, TEXT_MUTED, ACCENT, SURFACE, DANGER, SUCCESS, WARNING`（定义在 `nomi/ui.h`）。
- 私有表 API：`uint32_t core_ui_theme_rgb(core_ui_color_role_t role);`、`uint16_t core_ui_theme_font_size(core_ui_font_role_t role);`。
- 数值：颜色/字体像素取 Scope 中固定值；无效枚举返回 0。

- [ ] **Step 1: Write failing test** — `tests/host/test_core_ui_theme.c` 定义 `test_color_roles`（逐项断言 8 个 RGB 值 + 无效角色 0）与 `test_font_sizes`（BODY 16/TITLE 20/H1 32/CAPTION 14/LABEL_BOLD 16 + 无效角色 0），在 `tests/host/CMakeLists.txt` 增加：
  ```cmake
  nomi_add_host_test(test_core_ui_theme
    test_core_ui_theme.c
    ../../components/core_ui/src/ui_theme_table.c)
  ```
- [ ] **Step 2: Run test to verify RED** — `cmake -S tests/host -B build/host && cmake --build build/host` 应因角色枚举/表函数缺失失败；记录 RED。
- [ ] **Step 3: Implement** — 在 `nomi/ui.h` 加角色枚举；新建 `private_include/nomi/ui_theme_table.h` 与 `src/ui_theme_table.c`（仅包含 `nomi/ui.h` 的纯 C switch 表）；加入 `core_ui/CMakeLists.txt` SRCS。
- [ ] **Step 4: Run GREEN** — CTest **18/18**；ASan/UBSan **18/18**；主机仍不包含 LVGL/字体头；`git diff --check` 干净。
- [ ] **Step 5: Commit**
  ```bash
  git add components/core_ui/include/nomi/ui.h components/core_ui/private_include/nomi/ui_theme_table.h components/core_ui/src/ui_theme_table.c components/core_ui/CMakeLists.txt tests/host/test_core_ui_theme.c tests/host/CMakeLists.txt
  git commit -m "feat: add core ui theme role tables"
  ```

---

### Task 2: Noto Sans SC 字体子集、许可证与字形覆盖测试

**Files:**
- Create: `components/core_ui/fonts/ui_glyphs.txt`
- Create: `components/core_ui/fonts/OFL.txt`
- Create: `components/core_ui/fonts/README.md`
- Create: `components/core_ui/fonts/nomi_font_caption_14.c`
- Create: `components/core_ui/fonts/nomi_font_body_16.c`
- Create: `components/core_ui/fonts/nomi_font_label_bold_16.c`
- Create: `components/core_ui/fonts/nomi_font_title_20.c`
- Create: `components/core_ui/fonts/nomi_font_h1_32.c`
- Create: `scripts/tools/generate_ui_fonts.py`
- Create: `scripts/tests/test_ui_font_glyphs.py`
- Modify: `components/core_ui/CMakeLists.txt`（SRCS 加 5 个字体 C 文件）

**Interfaces:**
- 5 个字体符号名固定为 `nomi_font_caption_14`、`nomi_font_body_16`、`nomi_font_label_bold_16`、`nomi_font_title_20`、`nomi_font_h1_32`（`const lv_font_t` 定义，由 `ui_theme.c` 引用）。
- 生成脚本：`python3 scripts/tools/generate_ui_fonts.py --font /tmp/NotoSansSC-var.ttf [--out components/core_ui/fonts]`；校验源字体 SHA256（`a3041811...`），用 fontTools 实例化 wght 400/600，再用 `npx --yes lv_font_conv@1.5.3` 为 5 个角色生成；脚本与 README 记录来源 URL/许可证/命令，不把源 TTF 写入仓库。

- [ ] **Step 1: Write glyph coverage test first** — `scripts/tests/test_ui_font_glyphs.py`：读取 `components/core_ui/fonts/ui_glyphs.txt`（忽略 `#` 注释/空白/换行，ASCII 0x21-0x7E 固定包含；空格不要求字形），扫描 `components/core_ui/src/ui_widgets.c` 与 `components/apps/smoke/src/smoke_app.c` 的非 ASCII 字符必须全部在字形清单；解析五个字体 C 文件中 `/* U+XXXX` 注释的码点，断言每个字体都包含所有必需字符；断言 `OFL.txt` 存在且来源说明含 Noto Sans SC/OFL。运行 `python3 -m unittest discover -s scripts/tests` 应因字体/清单缺失失败（RED）。
- [ ] **Step 2: Generate and commit assets** — 下载/使用已验证的 Noto Sans SC 可变字体（sha256 见 Scope），用 fontTools 实例化 400/600；运行 `python3 scripts/tools/generate_ui_fonts.py --font <variable.ttf>` 生成 5 个 `.c` 字体；创建 `ui_glyphs.txt`（Scope 中基础字符，可追加 `ui_widgets.c`/`smoke_app.c` 实际用到的字符）；从 Google Fonts 取 Noto Sans SC `OFL.txt` 放入 `components/core_ui/fonts/OFL.txt`；写 `README.md`（来源 URL/SHA256、许可证、字形清单、生成命令、5 个字体角色、不得提交源 TTF/运行期不下载）；把 5 个字体 C 加入 `core_ui/CMakeLists.txt` SRCS。不得复制旧项目字体 C 文件。
- [ ] **Step 3: Run glyph test GREEN** — `python3 -m unittest discover -s scripts/tests` 通过（新增 1 测试，43→44）；主机 CTest 18/18（字体不进入主机编译）；`git diff --check` 干净。
- [ ] **Step 4: Commit**
  ```bash
  git add components/core_ui/fonts components/core_ui/CMakeLists.txt scripts/tools/generate_ui_fonts.py scripts/tests/test_ui_font_glyphs.py
  git commit -m "feat: add noto sans sc ui fonts and glyph coverage"
  ```

---

### Task 3: `core_ui_font`/`core_ui_color` 与 v1 共享 UI Kit 目标实现

**Files:**
- Create: `components/core_ui/include/nomi/ui_theme.h`
- Create: `components/core_ui/include/nomi/ui_widgets.h`
- Create: `components/core_ui/src/ui_theme.c`
- Create: `components/core_ui/src/ui_widgets.c`
- Modify: `components/core_ui/CMakeLists.txt`（SRCS 加 4 个目标/主题源；字体源已在 Task 2 加入）
- Modify: `sdkconfig.defaults`（若未显式：加 `CONFIG_LV_USE_ARC=y`、`CONFIG_LV_USE_FLEX=y`；`CONFIG_LV_FONT_MONTSERRAT_20=y` 已有）

**Interfaces:**
- 公开 `nomi/ui_theme.h`：`#include "lvgl.h"` + `#include "nomi/ui.h"`；声明 `const lv_font_t *core_ui_font(core_ui_font_role_t role);` 与 `lv_color_t core_ui_color(core_ui_color_role_t role);`。
- 公开 `nomi/ui_widgets.h`：`#include "nomi/ui_theme.h"`；Scope 中冻结的 `nomi_button_cb_t`/`nomi_status_kind_t` 与 8 个控件函数签名。
- 目标实现：`ui_theme.c` 使用 `LV_FONT_DECLARE` 引用 5 个字体符号；`core_ui_color` 用 `core_ui_theme_rgb` 转 `lv_color_hex`（无效角色回落 TEXT）；两个查询断言 UI 任务；`ui_widgets.c` 按 Scope 行为实现，字体无效回落 BODY，回调只在 UI 任务执行，所有对象仅创建于 parent 子树。

- [ ] **Step 1: Implement headers/theme/widgets** — 新建 4 个文件；`ui_widgets.c` 按 Scope 的尺寸/颜色/默认文本/边界实现；确保 `nomi/ui_widgets.h` 不暴露未冻结的额外签名；`ui_theme.c` 只依赖 `ui_theme_table.h`/字体符号/公开头。
- [ ] **Step 2: Regenerate target config & build** — 确认本地 `sdkconfig` 为生成/忽略文件后删除（如存在），运行：
  ```bash
  set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u
  rm -f sdkconfig sdkconfig.old
  idf.py -B build/target set-target esp32s3
  idf.py -B build/target build
  ```
  Expected: `ui_theme_table.c.obj`、`ui_theme.c.obj`、`ui_widgets.c.obj`、5 个字体 `.c.obj` 编译，无 warning/error；生成的 `sdkconfig` 含 `CONFIG_LV_USE_ARC=y`/`CONFIG_LV_USE_FLEX=y`/`CONFIG_LV_FONT_MONTSERRAT_20=y`；记录 `idf.py -B build/target size` 与镜像大小。
- [ ] **Step 3: Host regression** — CTest 18/18、ASan/UBSan 18/18、Python 44；主机目标不编译任何 LVGL/字体/控件文件。
- [ ] **Step 4: Commit**
  ```bash
  git add components/core_ui/include/nomi/ui_theme.h components/core_ui/include/nomi/ui_widgets.h components/core_ui/src/ui_theme.c components/core_ui/src/ui_widgets.c components/core_ui/CMakeLists.txt sdkconfig.defaults dependencies.lock
  git commit -m "feat: add core ui theme and shared widgets"
  ```
  （仅当 `dependencies.lock` 因组件清单变化更新时纳入；否则不提交未变文件。）

---

### Task 4: `smoke` 更新为主题/UI Kit 中文 gallery

**Files:**
- Modify: `components/apps/smoke/src/smoke_app.c`（必要时 `components/apps/smoke/CMakeLists.txt` 显式加 `core_ui` 到 REQUIRES；不改变 `smoke_app.h`）
- Verify: `scripts/tests/test_ui_font_glyphs.py` 扫描新字符串；`components/core_ui/fonts/ui_glyphs.txt` 如需新增字符同步更新并重新生成字体

**Interfaces:**
- 保留 `smoke_app` 的 `id="smoke"`、`version="0.1.0"`、名称、`settings_version=1`、`greeting` 设置、默认值 `Nomi`/max_length 32、`activate/deactivate/on_config` 语义与日志 `nomi.app.smoke: activate root=... ui_task=1`/`tap count=<n>`/`on_config greeting=<s>`。
- 使用 Task 3 的 `nomi_label_create`/`nomi_button_create`/`nomi_card_create`/`nomi_list_create`/`nomi_progress_ring_create`/`nomi_status_create` 与 `core_ui_font/color`；不再写死颜色/字号，不直接创建裸 LVGL 控件（除必要的布局/对齐/尺寸设置与控件属性设置）。
- 布局：list 360×360 居中（安全圆内）作为滚动容器；内容包含标题 `"诺米"`（H1/TEXT）、副标题 `"框架自检"`（CAPTION/TEXT_MUTED）、card（内含 84×84/宽 8 的 progress ring 值 62、`"进度"` 标签与配置 greeting 标签）、button `"点我"`、点击标签 `"点击: 0"`、status `NOMI_STATUS_LOADING`；所有中文字符必须来自字形清单；卡/环/按钮/状态/列表均可见、不溢出/不重叠（坐标在实现/真机确认中调整）。

- [ ] **Step 1: Update gallery implementation** — 修改 `smoke_app.c`：引入 `nomi/ui_theme.h`/`nomi/ui_widgets.h`；`smoke_tap_cb(void *user_ctx)` 更新计数标签并记录日志；`smoke_activate` 创建 list/card/ring/labels/button/status，保存 greeting/tap/status 指针；`on_config` 用 `nomi_label_set_text` 更新 greeting；`deactivate` 清空状态不删除根；不创建任务/定时器。如字体清单缺字符，先更新 `ui_glyphs.txt` 并重新生成字体（Task 2 脚本），再跑 Python 字形测试。
- [ ] **Step 2: Build + host/Python tests** — `idf.py -B build/target build` 无 warning/error，`smoke_app.c.obj` 编译；主机 CTest 18/18、ASan 18/18、Python 44；`git diff --check` 干净；记录镜像/DIRAM。
- [ ] **Step 3: Commit**
  ```bash
  git add components/apps/smoke components/core_ui/fonts scripts/tests/test_ui_font_glyphs.py
  git commit -m "feat: render theme gallery in smoke app"
  ```

---

### Task 5: 刷写设备并验收中文主题/UI Kit gallery

**Files:** 无源码改动（若发现问题按 Task 1–4 的 TDD/构建流程修复并重跑）；证据记录到计划 Execution Results/07/账本。

- [ ] **Step 1: Preconditions** — Task 1–4 已提交；主机 18/18、ASan 18/18、Python 44、目标构建成功；`/dev/cu.usbmodem101` 可用且未被占用；确认不使用擦除命令；设备保留 3c 数据（`current=smoke`、`greeting=Nomi online`）。
- [ ] **Step 2: Build & flash** — 在最终 Task 4 提交上构建 `build/target`，记录 `nomi_display.bin` 大小/余量/DIRAM；运行：
  ```bash
  set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u
  idf.py -B build/target -p /dev/cu.usbmodem101 flash
  ```
  Expected: bootloader/partition/app 写入成功、`Hash of data verified`，不擦除。保存输出 `/tmp/nomi-3d-flash.log`。
- [ ] **Step 3: Boot log** — 后台运行 `idf.py -B build/target -p /dev/cu.usbmodem101 monitor` 捕获 `/tmp/nomi-3d-device-1.log` ≥20 秒；Expected：8 MB PSRAM、`CO5300 panel ready`、`CST9217 touch ready`、`smoke activate root=... ui_task=1`、`shell ready active=smoke (restored current)`、`greeting already applied`（数据保留）、无 panic/WDT/错误；记录 `ui stats`（新增字体/控件后的 stack_hwm/heap_free/psram_free/flushes，更新 01/07 资源基线）。
- [ ] **Step 4: User visual/touch acceptance** — 保持监控，请用户确认：屏幕显示中文 `诺米`/`框架自检`/`进度`/`点我`/`点击: 0` 与 `Nomi online`/`加载中…` 等无缺字（无方框）、无溢出/重叠/花屏；背景黑色、卡片 surface/accent/文字颜色符合主题；progress ring 清晰可见；点击 `点我` 后 `点击: 1` 且日志 `nomi.app.smoke: tap count=1`；列表/卡片/状态布局在圆屏安全区。若有缺字/布局/颜色/触摸问题，按 `systematic-debugging` 修复、重建、重刷并复验；不得带失败合并。
- [ ] **Step 5: Reboot/persistence** — 重启后捕获 `/tmp/nomi-3d-device-2.log`：`restored current=smoke`、`greeting already applied`、无存储/挂载错误、无 panic/WDT；记录最终设备固件提交/版本。设备最终运行 3d 固件（替换 3c），NVS/data 未擦除。
- [ ] **Step 6: Evidence** — 保存关键日志（本地 `/tmp`，不提交）、记录用户确认、镜像/资源、无擦除。若 Task 1–4 后有代码修复，重复 Step 2–5。

---

### Task 6: UI Kit 规范/设计/追溯同步、完整回归与 fresh 评审合并

**Files:**
- Create: `docs/design/11-共享UI-Kit规范.md`（主题/字体/颜色角色值、公共头拆分、v1 控件签名与行为/边界/线程、字体来源/授权/字形/生成方式、资源与测试）
- Modify: `docs/design/README.md`（文档地图加 11；Phase 0 校准项更新字体/任务栈/主题/控件）
- Modify: `docs/design/01-系统架构与线程模型.md`（§3.2 目标结构增加 `components/core_ui/fonts`、`ui_theme.c`、`ui_widgets.c`、`ui_theme_table.c`、`nomi/ui_theme.h`/`ui_widgets.h`；§3.6 3d 现状/设备证据；§5.1 新资源实测；ARC-01 允许依赖：`core_ui` 字体 OFL 资产/控件只依赖 core_common/LVGL；APP 可 include `ui_theme.h`/`ui_widgets.h`；不改变 LVGL 任务归属）
- Modify: `docs/design/02-App框架与SDK规范.md`（§2 头清单加 `nomi/ui_theme.h`/`ui_widgets.h`；§9.4 3d 状态：固定 Classic 主题/字体/控件、`smoke` gallery、仍无 Today/launcher/产品 APP；`app_sdk.h` 仍 LVGL-free）
- Modify: `docs/design/03-Core服务接口规范.md`（§2.1/§2.2 实现状态与头拆分；主题值/控件签名以 11 为准；字体/控件资源/未实现项）
- Modify: `docs/design/07-测试与验收规范.md`（新增 **T-UNIT-UI-02**：主题角色表 + 字形覆盖主机/Python测试；新增 **T-COMP-UI-02**：目标中文主题/UI Kit gallery 设备验收含用户确认；更新 T-COMP-UI-01/T-INT-UI-01/T-INT-UI-THREAD-01 状态不夸大；测试计数 CTest 18/18、Python 44、目标镜像/资源/设备证据）
- Modify: `docs/design/traceability/ui.csv`（T-UNIT-UI-02 implemented、T-COMP-UI-02 implemented、更新 T-UNIT-UI-01/T-COMP-UI-01/T-INT-UI-THREAD-01/T-INT-UI-01 说明）及必要时 README
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划（状态/Execution Results/Whole-Branch Review）

- [ ] **Step 1: Sync docs** — 新建 11 规范并更新 01/02/03/07/README/AGENTS/CONTEXT/计划；记录实际 CTest/Python 计数、目标镜像/DIRAM/字体文件大小/字体来源授权/字形覆盖、设备日志/用户确认/资源；明确未实现（Today/launcher/normal theme switching/weather icons 等）与字体为初始子集/后续可扩展；检查链接与追溯。
- [ ] **Step 2: Full verification** — 主机 CTest 18/18、ASan/UBSan 18/18、Python 44、`run_all.py --base <base> --head HEAD` 5/5、目标构建 + size、`git diff --check`（排除 cjson）、`check_links.py`/`check_traceability.py`/字形测试；若设备验收后改代码须重建重刷复验。
- [ ] **Step 3: Fresh whole-branch review** — 只读评审范围从 main 基线到 HEAD，核对 Review Focus 全部条目（LVGL 头边界、字形/授权/覆盖、主题/控件行为/线程/所有权、设备证据与文档如实性、构建/资源）；Critical/Important TDD 修复并回归（必要时重刷）；Minor 记录。
- [ ] **Step 4: Merge/push/CI** — `git merge --ff-only` 到 `main`，在 main 复跑全量验证；推送 `origin/main`；轮询 GitHub API 记录 `design-guards`（期望 success）与 `host-tests`（已知 2c Linux 构建失败按用户指示不调查，记录 run 链接）；更新账本与最终报告。

## Execution Results（2026-12-31）

- **提交**：`2cd7cee`（Task 1 主题角色枚举/纯 C 表/`test_core_ui_theme`）、`70faf67`（Task 2 Noto Sans SC 字体子集/OFL/字形测试/生成脚本）、`cd56732`（Task 3 `nomi/ui_theme.h`/`nomi/ui_widgets.h` 与目标实现）、`4993e51`（Task 4 `smoke` 中文主题/UI Kit gallery）；文档同步与评审修复提交见分支后续提交。
- **主机/工具验证**：CTest **18/18**（新增 `test_core_ui_theme` 2 函数：8 色 RGB/5 字号/无效角色）；ASan/UBSan **18/18**；Python **44**（新增 `test_ui_font_glyphs`：OFL/README、源字符串字形子集、5 个生成字体码点覆盖）；`check_links.py`/`check_traceability.py` 通过；工作树 `git diff --check -- . ':(exclude)components/cjson'` 干净。提交范围 `git diff --check base..HEAD` 仅命中上游 `OFL.txt` 一行行尾空白与 5 个 `lv_font_conv` 生成字体末尾空行（许可证/生成产物按原样提交，未改字体/许可证；Minor 记录）。
- **字体/授权**：Noto Sans SC（OFL-1.1，Google Fonts 可变字体，下载 SHA-256 `a3041811a78c361b1de50f953c805e0244951c21c5bd412f7232ef0d899af0da`，17,772,300 字节）仅在本机 `/tmp` 使用、不提交；`scripts/tools/generate_ui_fonts.py` 用 fontTools 实例化 400/600 后经 `npx lv_font_conv@1.5.3` 生成 5 个 4bpp/no-compress 字体（caption 14 111K、body 16 134K、label_bold 16 139K、title 20 200K、h1 32 436K 源文件；编译对象约 158KB rodata；每个 223 字形）；`components/core_ui/fonts/{OFL.txt,README.md,ui_glyphs.txt,5 字体 .c}` 已提交。
- **目标构建**：`nomi_display.bin` **0xc1520** 字节，factory 0x600000，余量 **0x53eae0（87%）**；DIRAM **206405/341760（60.39%）**；无 warning/error；`CONFIG_LV_USE_ARC=y`/`CONFIG_LV_USE_FLEX=y`/Montserrat 20 已生成确认；`nomi/ui.h` 保持 LVGL-free，`nomi/ui_theme.h`/`ui_widgets.h` 仅目标/APP 使用。
- **设备验证**（`/dev/cu.usbmodem101`，**未擦除 NVS/data**；最终固件 `4993e51`）：`idf.py -B build/target -p /dev/cu.usbmodem101 flash` 写入 bootloader/partition/app 并 `Hash of data verified`。启动 `/tmp/nomi-3d-device-1.log`：App version `4993e51`、8 MB PSRAM、`CO5300/CST9217 ready`、`smoke activate root=... ui_task=1`、`shell ready active=smoke (restored current)`、`greeting already applied`、`tap count=1..4`、无 panic/WDT/错误；用户确认中文 `诺米/框架自检/进度/62%/Nomi online/点我/点击: 0/组件就绪` 无缺字/重叠/溢出，黑底主题/卡片/进度环/状态/按钮触摸正常；重启 `/tmp/nomi-3d-device-2.log`：`restored current=smoke`、`greeting already applied`、无错误。资源：`stack_hwm=1300`（字节口径）、`heap_free=7383432`、`psram_free=7205692`（较 3c 少约 96KB，因字体/rodata 经 `SPIRAM_RODATA` 映射到 PSRAM，属预期）、`flushes=1`（静态）/触摸后 22。原始串口日志仅本机 `/tmp`，不提交。
- **执行裁决/边界**：`nomi/ui.h` 仅加纯 C 角色枚举并保持 LVGL-free，LVGL 类型函数放入 `nomi/ui_theme.h`，控件放入 `nomi/ui_widgets.h`（更新 03/02/11）；固定 Classic 主题，不做四风格运行时切换；字体采用 Google Fonts Noto Sans SC OFL，子集化、不提交源 TTF；`nomi_button_create` 的 `cb/user_ctx` 上下文随按钮 `LV_EVENT_DELETE` 释放，v1 只验证触摸（焦点标志保留但无硬件按键 indev）；状态占位无动画/定时器；`smoke` 仅替换 UI 渲染，descriptor/config/logs 不变；未删除/复制旧实现。
- **未完成/后续**：Today/四风格/专用 98/26px 数字字体/天气图标/完整汉字、启动器/系统页面 UI、多 APP 切换、按键 indev/手势、动画/滚动性能、网络/时间/天气、动作/控制面、管理中心、`core_log`、完整并发压力、旋转/局部刷新/PPA、2d-b 断电注入。新增 `T-UNIT-UI-02`/`T-COMP-UI-02` 已覆盖本切片；`T-INT-UI-01`、`T-INT-APPSWITCH-01`、`T-INT-UI-THREAD-01`、`T-COMP-SCOPE-01` 仍 planned（部分覆盖）。3d 不声称 Step 3/Today/首期全量完成。

### Whole-Branch Review（2026-12-31）

- 评审范围 `33659d0..fb9ed00`，fresh 只读评审员；复查 CTest 18/18、ASan/UBSan 18/18、Python 44、`run_all` 5/5、源字体 SHA-256/脚本重新生成（除嵌入输出路径外逐字节一致）、目标 0xc1520/87%、DIRAM 60.39%、设备日志/触摸/恢复、flash 无擦除、头文件边界、控件 NULL/所有权/清理、LVGL 9.4 API（含 arc knob 处理）、CMake/sdkconfig、提交内容（无 TTF/日志/秘密/sdkconfig/managed_components）。
- 结论：**With fixes — 0 Critical / 1 Important / 6 Minor**。实现/主题/字体/授权/设备证据与计划/规范一致。
- **Important（已修复，docs-only 提交）**：主状态文档仍残留 3d 前状态/计数——`README.md` 状态横幅把“主题/字体/颜色/共享 UI Kit”列为未完成且“本地主机测试 17/17”；`docs/CONTEXT_HANDOFF.md` 同一句仍写“ASan/UBSan 17/17；Python 43”；`docs/design/traceability/README.md` apps.csv 说明把“主题/字体/UI Kit”列为后续。已分别改为 3d 完成/18/18/Python 44，并从待办列表移除已完成项（历史 3a/3b/3c 记录保留）。
- **Minor（已处理）**：11 规范字形数改为实际 128 个非 ASCII（108 汉字+20 标点；每字体 223 字形）；澄清 3d 交付安全区为 380×380 矩形，smoke 卡片顶角距圆心约 193.6px（略超 Today 半径 190 约 3.6px，用户目视确认无裁切），Today 圆半径逐像素约束留给 Today UI；`test_ui_font_glyphs.py` 改为断言源文件存在（不再缺失时跳过）；计划中 `git diff --check` 说明区分工作树与提交范围（提交范围仅命中原样 OFL 行尾空白与 5 个生成字体末尾空行）。
- **Minor（记录为后续，不改已验证固件）**：生成字体 `Opts` 注释含本机绝对输出路径且末尾有空行（仅注释/空白；生成脚本未来可改为相对 `-o` 并清理，许可证 `OFL.txt` 保持原样）；公开 `nomi/ui_widgets.h` 尚缺线程/所有权注释（完整契约已在 11 规范，后续补头注释）；按钮事件回调未额外加 UI 任务断言（LVGL 事件本就在 UI 任务；可选加固）；`smoke.greeting` 为最长 32 字节动态配置，超出当前字形子集的字符会缺字（本切片明确排除完整 CJK，后续 Today/字体计划扩展）。
- **评审未判断/范围外**：用户目视确认仅来自用户本人（评审员无法看屏）；旧项目未在仓库内不可检查（分支无旧标识，字体可由固定源重建）；远端 CI 未由评审员查询；长时稳定性/性能/CJK 渲染吞吐未测，属 3d 范围外。`T-INT-UI-01`/`T-INT-APPSWITCH-01`/`T-INT-UI-THREAD-01`/`T-COMP-SCOPE-01` 仍 planned（部分覆盖）；3d 不声称 Today/首期完成。
- 评审修复为文档/测试与计划说明，**未修改固件源文件**；设备仍运行已验证固件 `4993e51`，无需重刷。最终合并/推送/CI 状态见最终报告与账本。

---

## Verification Notes

- 本计划只做 Step 3 的主题/字体/颜色/UI Kit 切片；不声称 Step 3 全量完成（真实 UI 任务/显示触摸/作用域/根容器已由 3c 完成，主题/控件由 3d 完成；launcher/系统页面、Today、网络/时间/天气、动作/控制面、`core_log`、旋转/局部刷新/PPA、完整并发压力/2d-b 仍待后续）。
- 新行为优先 TDD：主题表与字形覆盖先写失败测试；LLVGL 字体/控件/硬件显示代码以目标构建 + 真机验收为验证并记录例外；不得通过放宽/删除断言通过。
- 不提交源 TTF、不复制旧项目字体/实现、不引入运行期字体下载/外部字体路径；OFL 许可证与来源说明必须在同一提交内；字体生成脚本/字形清单可复现。
- 不在 Core/Shell 写死具体 APP id；`smoke` 仍是测试 APP，不是产品；`nomi/ui.h`/`app_sdk.h` 保持 LVGL-free；私有头不进入公开 include。
- 设备刷写不擦除 NVS/data；目视/触摸验收需用户确认；串口日志不替代视觉确认；原始日志仅本机 `/tmp`，不提交。
- 已知 2c 远端 `host-tests` CI 失败按用户指示保持未处理；`design-guards` 应通过。完成前必须在本轮实际运行全量验证并读取输出/退出码。
