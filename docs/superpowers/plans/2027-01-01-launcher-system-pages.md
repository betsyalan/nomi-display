# 启动器、系统页面与本地控制首期 Implementation Plan

> 评审/执行状态：**已获用户确认（2027-01-01）**。设计 v1.0 已确认并提交于 `1ddd5ff`；本计划按用户既定方式 `executing-plans` 在独立 worktree（`shell-local-controls`）本地内联执行；实现、Task 6、文档同步、fresh review、ff-only 合并与 CI 记录均已完成（提交 `c900188` 合并至 `main` 并推送）；见 Execution Results。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 在 ESP32-S3 产品固件中交付 Shell 启动器与系统页面、左右边缘手势、当前 APP 恢复/返回，以及真实可用的亮度、熄屏/触摸唤醒、语言、APP 启停/排序和重启/关机（设计 [12](../../design/12-启动器与系统页面与本地控制设计.md) SHELL-01..10）。

**Architecture:** `app_shell` 扩展为 APP/LAUNCHER/SYSTEM 三态并独占返回目标与系统来源；Shell UI 在 `main/app_shell` 内用 LVGL/共享 UI Kit 管理页面、边缘手势层和熄屏唤醒层。`core_board` 统一持有共享 I²C master bus；`core_ui` 暴露仅 UI 任务可用的亮度/显示开关/触摸活动 API；`core_power` 封装最小 AXP2101 软关机与重启适配；核心配置升 v3 增加亮度与自动熄屏设置。主机测试覆盖状态机、电源服务、控制动作与纯 UI 模型；真机用临时未提交的多 APP/自测固件验证视觉、触摸、电源、稳定性和重启恢复，再刷回干净固件。

**Tech Stack:** C11、LVGL 9.4、ESP-IDF 6.0.2（ESP32-S3）、CO5300 QSPI AMOLED、CST9217 触摸、AXP2101、CMake/CTest、ASan/UBSan、Python unittest、Noto Sans SC 8bpp 生成字体、临时 framebuffer dump（仅 `/tmp`）。

**Spec:** [12-启动器与系统页面与本地控制设计](../../design/12-启动器与系统页面与本地控制设计.md)（SHELL-01..10，权威）；[ADR-0004](../../design/adr/0004-系统页面与APP回退.md)、[ADR-0005](../../design/adr/0005-系统页面与本地显示电源控制.md)；[01](../../design/01-系统架构与线程模型.md)、[02](../../design/02-App框架与SDK规范.md) SDK-31/32、[03](../../design/03-Core服务接口规范.md) API-38/39、[05](../../design/05-数据与存储格式规范.md) §4.2、[07](../../design/07-测试与验收规范.md)（T-INT-SHELL-01）、[11](../../design/11-共享UI-Kit规范.md)。相关已完成计划：[Today 验收收口](2027-01-01-today-acceptance-closure.md)。

## Scope and Decisions

| 事项 | 本计划决定 |
| --- | --- |
| 份额与手势 | 方案 B + 左右边缘手势。左边缘向内滑→启动器；右边缘向内滑→系统首页；页面有「系统」「返回」按钮。Shell 边缘输入层位于安全圆外并始终在 APP 根之上；唤醒层在最上层。 |
| Shell 状态 | `APP_SHELL_FOREGROUND_SYSTEM` 新增；`return_app_id`（RAM only，离开 APP 时记录）与 `system_origin`（APP/LAUNCHER）；系统子页由 UI 维护；`current_app` 保留规则沿用 ADR-0004。 |
| 启动/返回 | 移除 `main/app_main.c` 中“无 current 自动激活首可见 APP”的临时 bring-up；无有效 current 显示启动器。系统首页返回 APP 时尝试重新激活目标；目标缺失/禁用/激活失败回启动器并返回错误供 UI 提示。卡片激活失败停留启动器。 |
| 页面 | 启动器、系统首页、控制中心、设置、语言、自动熄屏、应用管理、电源、确认重启、确认关机。全部为 Shell 状态，不进入 Registry；无 Today 特判。语言/APP 名称按当前 `language`/Descriptor 显示。 |
| 亮度 | 核心配置 `display_brightness` enum 值：`percent_20`/`percent_40`/`percent_60`/`percent_80`/`percent_100`，默认 `percent_100`；显示为 20..100%；UI `-`/`+` 升降一档，边界停止。写入成功后应用 CO5300；应用失败或持久化失败按 `shell_control` 规则回滚并报错。 |
| 熄屏 | 核心配置 `screen_off_timeout` enum 值：`off`/`seconds_60`/`seconds_120`/`seconds_300`，默认 `off`；UI `+`/`-` 四档循环。显示关闭态保留前台/APP 生命周期，停 flush + 面板 off；首次触摸仅唤醒并整次消费；不是深睡。 |
| 电源 | 确认页后重启走 `core_power_restart`；关机通过 AXP2101 REG 0x10 bit0（先读后改，保留其他位）软关机；`core_power_init` 失败非致命，关机不可用/失败显示错误；PWR 硬件重新上电。 |
| 配置 | 核心配置 schema v2→v3；现有 v2 数据缺失字段取默认。APP 启用/顺序仍由 `nomi.apps-state` 管理；`return_app_id` 不持久化。 |
| 总线/电源归属 | 新增 `core_board`（GPIO14/15 共享 I2C master 唯一所有者）与 `core_power`（AXP2101 0x34，最小关机/重启适配）；`core_power` 不由 `app_sdk` 转出。 |
| 不做 | 深睡/CPU 降功耗、电量/充电显示、AXP 充电/电源轨配置、物理按键 indev/导航、APP 图标体系、设备端 APP schema 编辑、控制面/管理中心、OTA、旋转。 |
| 真机与状态 | 临时自测/多 APP 注册/截图不提交；验证后删除并恢复配置、重建干净固件。用户确认页面视觉、真实手势、熄屏/唤醒与干净固件；未确认则相关用例保持 planned/部分。`T-INT-SHELL-01` 目标 implemented；`T-INT-APPSWITCH-01`/`T-TODAY-09` 仅在各自全部门槛满足时更新，否则保持部分并记明缺口。 |

### Shell UI 固定布局与文案（实现依据）

- 屏幕 466×466，圆心 (233,233)，安全圆 r=190。页面根为全屏黑色、不可滚动；头部标题 `CORE_UI_FONT_TITLE`/`TEXT`、内容宽度、`LV_ALIGN_TOP_MID`、y=80。页面通知行（可选）`CORE_UI_FONT_BODY`/`DANGER`、内容宽度、居中、y=114；每次成功导航/动作后清除。
- 常规页面按钮用共享 `nomi_button_create`（160×52），内容栈宽度 220、`LV_SIZE_CONTENT` 高、透明无滚动、纵向 flex、gap 10、`LV_ALIGN_CENTER` 偏移 y=+31（4 按钮时 y≈145..383）。仅 2 个按钮的确认/选择页也使用同一内容栈；需要在标题下放说明的确认页把说明作为栈内首项（宽度 220、自动换行、居中）。
- 启动器：单 APP 时卡片 300×88 居中；多 APP 时 `nomi_list_create` 300×182、顶部 y=136、可纵向滚动，卡片 300×84、row gap 14（`nomi_list_create` 默认）。卡片 `SURFACE`/`BORDER` 圆角、可点击，名称 `BODY`/`LABEL_BOLD`，返回目标卡片追加「继续 / Continue」次级标签。错误行在通知位置；「系统」按钮 `LV_ALIGN_BOTTOM_MID` y 偏移 -80。空状态在列表区域居中显示「没有已启用的应用 / No apps enabled」及「请在系统设置中启用应用 / Enable apps in Settings」。
- 系统/设置/电源/语言/自动熄屏/控制中心按上述固定布局；控制中心的亮度在栈内显示「亮度 N% / Brightness N%」+ `-`/`+`（100×52，两按钮同排）+「立即熄屏 / Screen Off」+「返回 / Back」。语言页显示当前语言（`当前语言：简体中文` / `Language: English`）和切换按钮。自动熄屏页显示当前值（`自动熄屏：关闭/1 分钟/2 分钟/5 分钟`）与 `-`/`+`。
- 应用管理：列表 300×186、顶部 y=136、可滚动；行卡片 300×92、内边距覆盖为 10、纵向 flex gap 4；首行显示「名称 · 已启用/已停用」（当前语言名称），底行按钮高 42：启用/停用按钮 104×42，上移/下移按钮各 68×42，按钮 `pad_all` 覆盖为 6；仅已启用且可见项多于 1 时显示上移/下移。空 Registry 显示「没有应用 / No apps」。底部「返回」`LV_ALIGN_BOTTOM_MID` y 偏移 -80。
- 确认页：标题「重启设备？」/「Restart device?」或「关闭设备？」/「Power off device?」；说明分别为「设备将重新启动并恢复当前应用。」/「The device will restart and reopen the current app.」、「按 PWR 键重新开机。」/「Press PWR to power on again.」；按钮「取消 / Cancel」与「重启 / Restart」或「关机 / Power Off」上下排列。
- 其它文案：标题「应用/Apps」「系统/System」「控制中心/Control Center」「设置/Settings」「语言/Language」「自动熄屏/Auto Screen Off」「应用管理/App Management」「电源/Power」；按钮「系统/System」「返回/Back」「控制中心/Control Center」「设置/Settings」「电源/Power」「语言/Language」「自动熄屏/Auto Screen Off」「应用管理/App Management」「重启/Restart」「关机/Power Off」「取消/Cancel」「上移/Up」「下移/Down」「停用/Disable」「启用/Enable」；语言切换按钮「切换到 English」/「Switch to 简体中文」；错误「无法打开应用/Could not open app」「无法保存设置/Could not save setting」「无法调节亮度/Could not change brightness」「无法重启/Could not restart」「无法关机/Could not power off」。所有文字用当前语言；`shell_ui.c` 注释用 ASCII，避免无谓扩字形。
- 手势条：左右各 32px 宽、全高、透明可点击，位于安全圆外；按下记录 `lv_indev_get_point`，释放时若水平位移 ≥60px 且 `|dx| ≥ 2|dy|` 方向正确则调用 Shell 导航（左→启动器、右→系统）；普通点击/垂直滑动不触发。唤醒层为全屏黑色可点击，位于最上层；按下设置唤醒请求，释放或 `LV_EVENT_PRESS_LOST` 后允许移除；唤醒层存在期间每 tick 不抬高手势层。

## Global Constraints

- 系统页面/启动器属于 Shell，不是 App Registry；Shell 不得包含具体 APP 特判。进入启动器/系统页面必须先记录 RAM 返回目标、调用当前 APP `deactivate`、销毁其作用域与根；返回目标激活失败或禁用统一回启动器；`current_app` 仅在规定时机写空/更新。
- 所有 LVGL 与页面回调、显示开关/亮度、配置 patch、Shell 状态切换、电源动作必须在 UI 任务；APP 控件只允许安全圆内，不得占用 Shell 边缘输入层/系统页面/唤醒层。
- 屏幕关闭只关闭显示与暂停 flush，不等于深睡；首触摸完整消费（含释放），不触发按钮/手势；自动熄屏默认 `off`，四档 0/60/120/300 秒；按压期间不熄屏。亮度固定 20..100 五档；不得引入 0% 可见亮度档。
- 共享 I²C：`core_board` 是 GPIO14/15（I2C port 1、400 kHz 设备时钟）唯一 master 所有者；触摸与 AXP2101 共用，不得有第二条占用同引脚的 I²C bus。AXP2101 改动只限 0x10 bit0 软关机；不得改充电电流/截止电压/电源轨/ADC；PMIC 初始化失败不阻塞启动。
- `core_power` 不进入 App SDK；`core_board` 不承载业务。核心配置升 v3 且旧 v2 数据可加载补齐；不得删除/放宽既有测试断言，不把部分通过写成通过。
- 每个行为先写失败测试并观察 RED，再实现到 GREEN；纯逻辑/主机适配（配置、状态机、电源服务、Shell 控制动作/时间模型）必须主机测试。硬件适配层以目标构建 + Task 6 设备证据验证。临时自测/诊断/测试 APP/截图/日志/凭据/真实位置不入库；测试结束还原临时文件与 NVS 产品配置，不整体擦除 NVS/data。
- 全量验证目标：CTest **34/34**（新增 `test_core_power`、`test_app_shell_navigation`、`test_shell_control`）、ASan/UBSan **34/34**、Python **47**、`run_all.py --base <设计提交> --head HEAD` **5/5**、`git diff --check`；目标干净构建无 warning/error。实际数字以最终输出为准并据实报告。
- 设计/文档同步范围：`docs/design/{01,02,03,05,07,11,12,README}.md`、ADR-0004/0005、`docs/design/traceability/{today.csv,apps.csv,README.md}`、根 `README.md`/`AGENTS.md`/`docs/CONTEXT_HANDOFF.md` 与计划本身。UI 无新增图标资产；共享字体字形清单/生成文件会更新，源 TTF 不提交。
- 真机验证必须包含用户视觉/手势/熄屏/电源确认；用户未确认或硬件不可用时如实保持 planned/部分，并以证据说明。

## Review Focus

1. **返回目标失效或所有 APP 被禁用**：系统页面/启动器必须回到启动器且不激活被禁用目标，空启动器仍可用右边缘手势和「系统」按钮进入设置重新启用。Task 4 用假 APP 断言无 activate 调用、无残留根/作用域、当前记录清理；Task 6 在临时多 APP 固件上禁用 Today/Smoke 全部应用验证。
2. **自动熄屏与唤醒触摸边界**：手指保持按压跨过超时不得熄屏；熄屏后第一次触摸只能唤醒，释放前不得穿透手势条/按钮，并回到原前台页面；熄屏期间不重复触发。Task 5 `test_shell_control` 覆盖时间/按压/关闭/回绕谓词与回滚；Task 6 真机用户验证并记录日志。
3. **亮度设置应用/持久化失败**：应用失败不得写入配置；配置写入失败必须恢复旧亮度并返回错误，不显示未生效值。Task 5 `test_shell_control` 用假显示端口与 fake NVS 失败注入断言调用序列和配置保持；Task 3 覆盖关机失败返回。
4. **页面/前台反复切换与长期运行**：Today 保持激活时反复熄屏/唤醒、重建启动器/系统页、返回 APP，不得泄漏/panic/WDT；过渡不得超时或丢触摸。Task 4 增加 host 重复导航循环；Task 6 运行临时循环并记录 `ui stack_hwm`、heap/PSRAM、对象数/日志与无 WDT/panic。
5. **多 APP 列表、启用/禁用、排序与语言**：同时存在 3 个 APP（含禁用/失败）时列表/顺序/启用状态正确，重新排序持久化；切换语言即时更新 Shell 全部文案与 APP 名称，不依赖 Today 名称。Task 4 用多假 APP host 测试；Task 5 更新字形覆盖测试并由 Python 强制；Task 6 临时注册 Today/Smoke/失败测试 APP 做视觉与交互验证。

---

## File Structure

- `components/core_config/private_include/nomi/config_internal.h`：`CORE_CONFIG_CORE_SCHEMA_VERSION` 2→3。
- `components/core_config/src/config_core_schema.c`：新增 `display_brightness`（5 选项）、`screen_off_timeout`（4 选项）核心字段。
- `tests/host/test_core_config_engine.c`（+ 如有需要 `test_core_config_json.c`）：v3 默认/patch/旧 v2 加载/高版本只读测试；更新硬编码当前 schema 的断言。
- `components/core_board/{CMakeLists.txt,include/nomi/board.h,src/board_i2c.c}`（新增）：GPIO14/15 I²C port 1 bus 唯一所有者，幂等提供共享 handle。
- `components/core_ui/CMakeLists.txt`、`target/ui_touch_esp.c`、`target/ui_display_esp.c`、`private_include/nomi/ui_internal.h`：改用 `core_board` 总线；亮度/显示开关/触摸活动 API 与 flush 暂停/恢复。
- `components/core_power/{CMakeLists.txt,include/nomi/power.h,private_include/nomi/power_port.h,src/power_service.c,target/power_port_esp.c}`（新增）：电源服务与 AXP2101 适配。
- `tests/host/{test_core_power.c,fake_power_port.c,fake_power_port.h}`（新增）。
- `main/app_shell/include/nomi/app_shell.h`、`src/app_shell.c`：SYSTEM 前景、返回目标/系统来源、导航/返回 API、启动恢复语义；`main/app_main.c` 移除 bring-up 自动激活。
- `tests/host/test_app_shell_navigation.c`（新增）与既有 `test_app_shell_lifecycle.c`/`test_app_shell_state.c`：导航/回退/失败/禁用/current 断言；更新期望 SYSTEM 的旧断言。
- `main/app_shell/include/nomi/shell_control.h`、`src/shell_control.c`（新增，无 LVGL）：页面/枚举/时间模型、配置读写、亮度应用/持久化回滚、语言/自动熄屏动作、电源错误辅助。
- `tests/host/test_shell_control.c`（新增）：纯控制模型/回滚/失败/回绕/页面返回断言。
- `main/app_shell/include/nomi/shell_ui.h`、`src/shell_ui.c`（新增，target LVGL）：页面树、共享控件、手势条、唤醒层、Shell 页面同步与动作回调；`main/app_main.c`/`main/CMakeLists.txt` 接入；`target_shell_frame` 调 `app_shell_process_ui` 后调 `shell_ui_tick`。
- `scripts/tests/test_ui_font_glyphs.py`：扫描 `main/app_shell/src/shell_ui.c`；`components/core_ui/fonts/ui_glyphs.txt` 与 5 个生成字体、fonts README 更新（源 TTF 不提交）。
- 临时真机文件（Task 6 用后全部删除/还原，不提交）：临时多 APP 注册（Today+Smoke+失败测试 APP）、临时 selftest/framebuffer dump 钩子、临时配置恢复辅助。
- 文档：上述 design/ADR/traceability/root 文档；本计划加入 README/CONTEXT 计划清单（在用户确认计划后的版本点提交时同步）。

---

### Task 1: 核心配置 schema v3（亮度 + 自动熄屏）

**Files:**
- Modify: `components/core_config/private_include/nomi/config_internal.h`
- Modify: `components/core_config/src/config_core_schema.c`
- Test: `tests/host/test_core_config_engine.c`, `tests/host/test_core_config_json.c`（仅必要处）

**Interfaces:**
- Produces: `CORE_CONFIG_CORE_SCHEMA_VERSION 3u`；核心字段 `display_brightness`（`CORE_CFG_TYPE_ENUM`，默认 `"percent_100"`，选项 `"percent_20"`/`"percent_40"`/`"percent_60"`/`"percent_80"`/`"percent_100"`）与 `screen_off_timeout`（`CORE_CFG_TYPE_ENUM`，默认 `"off"`，选项 `"off"`/`"seconds_60"`/`"seconds_120"`/`"seconds_300"`）。
- Consumes: existing `core_config_get_core_enum`/`core_config_core_patch` APIs and `core_cfg_option_t` schema shape.

- [x] **Step 1: Write failing tests for schema v3**

In `tests/host/test_core_config_engine.c` add `test_core_schema_v3_shell_display_settings` (register in `main`):
- fresh configured engine: both getters return `ESP_OK` with values `"percent_100"`/`"off"`;
- patch enum values `"percent_40"` and `"seconds_300"` returns `ESP_OK`, `result.schema_version == CORE_CONFIG_CORE_SCHEMA_VERSION`, and getters read back new values; persisted blob contains both keys and `"schema_version":3`;
- patch invalid `"55"`/`"90"` returns `ESP_ERR_NOMI_VALIDATION` and does not increment generation or change getters;
- seed a schema v2 core blob (existing `test_schema_v2_location_mode` style with `language`/`weather_enabled`), configure: old values preserved, new fields default, patch succeeds with schema 3 and after configure/reload from NVS new values persist.
- Update existing core schema tests: any assertion/fixture that expects current valid core schema 2 becomes `CORE_CONFIG_CORE_SCHEMA_VERSION`/3; migration fixtures intentionally stay v1/v2; future-schema fixtures for core become schema 4 (not 3 now). Keep app-schema fixtures at their own versions.

- [x] **Step 2: Run RED**

Run: `ctest --test-dir build/host -R test_core_config_engine --output-on-failure`
Expected: FAIL/compile because new fields/version are absent (e.g., `"percent_100"` not found or schema mismatch); observe actual failure and record.

- [x] **Step 3: Implement schema v3**

- In `config_internal.h` define `CORE_CONFIG_CORE_SCHEMA_VERSION 3u`.
- In `config_core_schema.c` add option arrays with exact `value` strings above and label/help fields in zh/en; append schema entries with defaults and `label_zh`/`label_en` (`亮度`/`Brightness`、`自动熄屏`/`Auto screen off`). Keep all existing fields and order.
- Do not add cross-field logic; options and type validation give the contract.

- [x] **Step 4: Run GREEN**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
Expected: 31/31 currently (or new total if other tests already added); new fields/persistence tests PASS. Record counts.

- [x] **Step 5: Commit**

```bash
git add components/core_config tests/host/test_core_config_engine.c tests/host/test_core_config_json.c
git commit -m "feat: add shell display settings to core config"
```

---

### Task 2: 共享 I²C 总线、显示亮度/电源与触摸活动 API（目标基础）

**Files:**
- Create: `components/core_board/CMakeLists.txt`, `components/core_board/include/nomi/board.h`, `components/core_board/src/board_i2c.c`
- Modify: `components/core_ui/CMakeLists.txt`, `components/core_ui/target/ui_touch_esp.c`, `components/core_ui/target/ui_display_esp.c`, `components/core_ui/private_include/nomi/ui_internal.h`
- No host test for target driver; target build + Task 6 device evidence.

**Interfaces:**
- Produces:
  - `esp_err_t core_board_i2c_bus(i2c_master_bus_handle_t *out)` (`nomi/board.h`, target-only): lazily creates once and returns the single I2C_NUM_1 master bus for SCL=GPIO14/SDA=GPIO15 (400 kHz device clock is set by clients); idempotent; returns same handle; NULL/out validation and init error propagation; never creates a second bus.
  - `esp_err_t core_ui_display_set_brightness(uint8_t percent)` / `uint8_t core_ui_display_brightness(void)` (UI task; 0..100 accepted at core layer, Shell uses 20..100) → Co5300 brightness command + stored value; validates >100; returns error on panel failure.
  - `esp_err_t core_ui_display_set_powered(bool on)` / `bool core_ui_display_is_powered(void)` (UI task): off = `esp_lcd_panel_disp_on_off(false)` + pause flush; on = panel on + restore saved brightness + full invalidation/flush; failure leaves state unchanged or restores panel off and returns error. Initial state on, brightness 100.
  - `uint32_t core_ui_touch_last_activity_ms(void)` / `bool core_ui_touch_is_pressed(void)` (UI task): monotonic ms since boot updated on press and press→release; pressed flag true while touch held.
- Consumes: existing CO5300 panel handle/driver in `ui_display_esp.c`, existing CST9217 init in `ui_touch_esp.c`, `nomi/ui_internal.h` host-visible declarations are not called by host existing tests.

- [x] **Step 1: RED before touching driver code**

Create the declarations in `ui_internal.h` and have `ui_touch_esp.c` call `core_board_i2c_bus(&s_i2c)` (replacing only bus creation); build target without implementing `core_board`/display APIs:
Run: `source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"` (use installed activation script; discovery via `ls ~/.espressif/tools/activate_idf_v*.sh`), then `idf.py -B build/target build`
Expected: FAIL with undefined `core_board_i2c_bus`/new display API link errors. This is the compile-level RED for a target-only adapter; record output. (If the plan is executed in a fresh worktree, set target first with `idf.py -B build/target set-target esp32s3` once.)

- [x] **Step 2: Implement `core_board`**

- `board_i2c.c`: static handle + mutex/init flag; create `i2c_master_bus_config_t` port `I2C_NUM_1`, SCL=14, SDA=15, clk_source default, glitch_ignore_cnt=7, internal pull-up enabled; call `i2c_new_master_bus` once; return `ESP_OK`/error; log `nomi.board: shared i2c bus ready` or error; no LVGL/APP/Shell dependencies. `board.h` includes `driver/i2c_master.h`, `esp_err.h`; CMake `REQUIRES core_common esp_driver_i2c` (add `PRIV_REQUIRES` as needed by IDF; keep target build clean).
- `ui_touch_esp.c`: replace `i2c_new_master_bus` with `core_board_i2c_bus(&s_i2c)`; keep I²C device creation via `esp_lcd_new_panel_io_i2c` and existing touch config; update GPIO/config only if target error says dependency missing. Add `esp_timer` include for activity timestamp; initialize `s_last_activity_ms` at touch init and update in `touch_read_cb` on pressed samples and on release transition. Do not create a second bus.
- `ui_display_esp.c`: track `s_brightness` and `s_powered`; implement display APIs; in `display_flush_cb`, when `!s_powered`, call `lv_display_flush_ready(disp)` and return without panel draw; `set_powered(true)` restores brightness, calls `esp_lcd_panel_disp_on_off(true)`, sets powered, and invalidates active screen; `set_powered(false)` only marks off after panel accepted off; on failures log and return error without lying. Declare APIs in `ui_internal.h`.
- `components/core_ui/CMakeLists.txt`: add `core_board` to PRIV_REQUIRES (keep esp_driver_i2c for touch driver includes; target build decides exact dependency names).

- [x] **Step 3: Target GREEN build**

Run: `idf.py -B build/target build`
Expected: build succeeds with no `warning:`/`error:` lines from project sources. Capture log; if IDF warns from managed components, distinguish in evidence but do not claim project-warning-free without inspecting.
Run host regression: `cmake --build build/host && ctest --test-dir build/host --output-on-failure` → expected current count all pass.

- [x] **Step 4: Commit**

```bash
git add components/core_board components/core_ui/CMakeLists.txt components/core_ui/target/ui_touch_esp.c components/core_ui/target/ui_display_esp.c components/core_ui/private_include/nomi/ui_internal.h
git commit -m "feat: share board I2C and expose display power controls"
```

---

### Task 3: `core_power` 服务与最小 AXP2101 软关机

**Files:**
- Create: `components/core_power/CMakeLists.txt`, `components/core_power/include/nomi/power.h`, `components/core_power/private_include/nomi/power_port.h`, `components/core_power/src/power_service.c`, `components/core_power/target/power_port_esp.c`
- Modify: `main/CMakeLists.txt`, `main/app_main.c` (nonfatal init call)
- Test: `tests/host/test_core_power.c`, `tests/host/fake_power_port.c`, `tests/host/fake_power_port.h`; modify `tests/host/CMakeLists.txt`.

**Interfaces:**
- Produces:
  - `esp_err_t core_power_init(void)`, `bool core_power_shutdown_available(void)`, `esp_err_t core_power_shutdown(void)`, `esp_err_t core_power_restart(void)` in `nomi/power.h`.
  - Port functions in `nomi/power_port.h`: `esp_err_t core_power_port_init(void)`, `bool core_power_port_shutdown_available(void)`, `esp_err_t core_power_port_shutdown(void)`, `esp_err_t core_power_port_restart(void)`.
  - Semantics: init failure → ready=false, return error, shutdown unavailable, `core_power_shutdown()` returns `ESP_ERR_NOMI_NOT_READY`; restart always delegates to port (does not depend on PMIC init) and returns port error if it returns; shutdown when unavailable returns `ESP_ERR_NOMI_NOT_READY`; target port restart calls `esp_restart()` then returns `ESP_FAIL` if it ever returns. `core_power` is not exported by `app_sdk`.
- Consumes: `core_board_i2c_bus` handle (target only); `i2c_master_bus_add_device`, I²C transmit API (target).

- [x] **Step 1: Write failing host tests and fake port**

`fake_power_port.h`: `void fake_power_port_reset(void); void fake_power_port_set_init(esp_err_t); void fake_power_port_set_available(bool); void fake_power_port_set_shutdown_result(esp_err_t); void fake_power_port_set_restart_result(esp_err_t); size_t fake_power_port_shutdown_calls(void); size_t fake_power_port_restart_calls(void);` Implement in `fake_power_port.c` with static state.

`test_core_power.c` tests:
- `test_init_failure_disables_shutdown_but_restart_works`: init error → `shutdown_available()==false`, `core_power_shutdown()==ESP_ERR_NOMI_NOT_READY`, shutdown_calls==0; restart returns OK and calls port restart once.
- `test_shutdown_success_and_error_propagation`: init OK + available → shutdown returns OK with one call; port shutdown error `ESP_ERR_NOMI_TIMEOUT` returned unchanged; unavailable → NOT_READY/no call.
- `test_restart_error_propagation`: port restart error returned; init failure does not block restart.
- Add target to `tests/host/CMakeLists.txt` with `power_service.c` + fake port; public/private include paths.

- [x] **Step 2: Run RED**

Run: `cmake --build build/host --target test_core_power` (configure may be needed after editing CMake)
Expected: target configure/build fails because `core_power` sources/API are missing. Record RED.

- [x] **Step 3: Implement service + host compile**

`power_service.c`: static `g_ready`; `core_power_init` calls port init and sets ready; shutdown checks ready + port availability; restart directly delegates. No target code in host build. `CMakeLists.txt` for core_power: sources both service and target port; `REQUIRES core_common core_board`; private includes with `power_port.h`; `PRIV_REQUIRES` for I²C/restart (use installed IDF component names, verify target build).

- [x] **Step 4: Run host GREEN**

Run: `cmake --build build/host --target test_core_power && ctest --test-dir build/host -R test_core_power --output-on-failure`
Expected: test_core_power PASS (3 tests).

- [x] **Step 5: Target AXP2101 adapter + main init**

`power_port_esp.c`: obtain shared bus via `core_board_i2c_bus`; add device 0x34, 7-bit, 400 kHz; probe read of register 0x03 (any successful read means device present; do not depend on a specific ID value); on success available=true and log `nomi.power: AXP2101 ready`; log warning and return error on failure. `shutdown`: read 0x10, if OK read-modify-write with bit0=1 to 0x10 but return error if read/write fails; do not configure charging, rails, ADC, IRQs, or watchdog. `restart`: call `esp_restart()`, then return `ESP_FAIL`.
`main/app_main.c`: after `core_weather_target_start()` call `core_power_init()`; if error, `ESP_LOGW` and continue (nonfatal). `main/CMakeLists.txt` add core_power dependency. Include `nomi/power.h`.

- [x] **Step 6: Target build and host regression**

Run: `idf.py -B build/target build`; host: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`.
Expected: target builds without project warnings/errors; host tests including new power test pass.

- [x] **Step 7: Commit**

```bash
git add components/core_power main/CMakeLists.txt main/app_main.c tests/host/CMakeLists.txt tests/host/test_core_power.c tests/host/fake_power_port.c tests/host/fake_power_port.h
git commit -m "feat: add core power service with AXP2101 shutdown"
```

---

### Task 4: App Shell 三态、返回目标与启动/回退语义

**Files:**
- Modify: `main/app_shell/include/nomi/app_shell.h`, `main/app_shell/src/app_shell.c`
- Modify: `main/app_main.c` (remove bring-up auto-activate of first visible app; launcher log)
- Test: `tests/host/test_app_shell_navigation.c` (new); modify `tests/host/test_app_shell_lifecycle.c`, `tests/host/test_app_shell_state.c`, `tests/host/CMakeLists.txt`.

**Interfaces:**
- Produces:
  - `app_shell_foreground_kind_t` adds `APP_SHELL_FOREGROUND_SYSTEM`.
  - `typedef enum { APP_SHELL_SYSTEM_ORIGIN_NONE = 0, APP_SHELL_SYSTEM_ORIGIN_LAUNCHER, APP_SHELL_SYSTEM_ORIGIN_APP } app_shell_system_origin_t;`
  - `const char *app_shell_return_app_id(void);` (RAM target id or NULL)
  - `app_shell_system_origin_t app_shell_system_origin(void);` (NONE outside SYSTEM)
  - `esp_err_t app_shell_system_back(void);`
  - Semantics:
    - `app_shell_show_launcher()` from APP: set return target=active, deactivate, LAUNCHER; from SYSTEM: LAUNCHER, origin NONE, keep target; from LAUNCHER: no-op OK; not started: NOT_READY.
    - `app_shell_show_system_page()` from APP: set target=active, origin APP, deactivate, SYSTEM; from LAUNCHER: origin LAUNCHER, keep target, SYSTEM; from SYSTEM: no-op OK; not started: NOT_READY.
    - `app_shell_system_back()` only when started+SYSTEM (else NOT_READY): if origin APP and target valid/enabled → `app_shell_activate(target)`; on success foreground APP, target/origin cleared; on error/missing/disabled → LAUNCHER, target cleared, origin NONE, return error (underlying activation error or NOT_FOUND). If origin LAUNCHER → LAUNCHER, origin NONE, keep target, return OK.
    - Successful `app_shell_activate()` sets foreground APP and clears return target/origin (target cleared on failure as well; current cleared on failure per existing rule); active app deactivation/root lifecycle unchanged. `set_enabled(false)` clears return target if it names that APP (in addition to current clearing rule); disabling all apps leaves foreground LAUNCHER/SYSTEM as applicable. `configure`/reset clears target/origin. `current_app` behavior unchanged.
- Consumes: existing `g_active`, `g_apps_state`, `activate/deactivate/destroy_ui_objects`, persistence helpers.

- [x] **Step 1: Write RED tests with 2+ fake apps**

In `test_app_shell_navigation.c` (reuse fixture helpers from `test_app_shell_lifecycle.c`; 2 apps Alpha/Beta with activate/deactivate counters and on_config maybe):
- `test_start_without_current_shows_launcher_and_no_auto_activation`: configure/start with no current → foreground LAUNCHER, active NULL, both activate counts 0.
- `test_show_system_page_deactivates_and_records_origin`: activate Alpha; show_system_page → SYSTEM, active NULL, Alpha deactivate count 1, root destroyed, return_app_id `"alpha"`, origin APP; call show_launcher → LAUNCHER, target still `"alpha"`, origin NONE; show_system_page from LAUNCHER → SYSTEM origin LAUNCHER.
- `test_system_back_reactivates_target_or_falls_back`: from system origin APP target Alpha → system_back OK, foreground APP, active Alpha, Alpha activate count 2, target NULL, origin NONE; with origin LAUNCHER → system_back OK → LAUNCHER and no activation; calling system_back outside system returns NOT_READY.
- `test_launcher_and_system_keep_current_and_return_target_in_ram`: activate Alpha (current persisted), show_launcher/system, load `core_config_apps_state_t` → current remains `"alpha"`; target not in persisted state; return target cleared after successful activation of Beta via `app_shell_activate`.
- `test_disable_return_target_or_all_apps`: from system origin APP target Alpha, `app_shell_set_enabled("alpha", false)` clears target and current; system_back → LAUNCHER, no activation call, return error; show system/launcher and disable both apps then visible_count 0 and show_system_page still OK.
- `test_repeated_launcher_system_navigation_cycles`: with two fake apps, loop 50 times through app→system→back, app→launcher→system→launcher→card activate; assert every cycle ends with expected foreground/active, root creation/destruction counts balance, no target/origin leaks, and no activation beyond expected.
- Update old tests that asserted show_system_page yields `LAUNCHER`: now expect `SYSTEM` (e.g., `test_app_shell_lifecycle.c` repeated cycle; do not delete assertions, extend to system_back after).
- Ensure a test uses non-Today ids proving no Today special-case.

- [x] **Step 2: Run RED**

Run: `cmake --build build/host && ctest --test-dir build/host -R 'test_app_shell' --output-on-failure`
Expected: compile failure for new enum/API or old assertions failing because SYSTEM not implemented. Record RED.

- [x] **Step 3: Implement state machine**

In `app_shell.c` add static `const app_descriptor_t *g_return_target; app_shell_system_origin_t g_origin = NONE;` reset in `shell_reset`. Implement API per Interfaces with existing lifecycle helpers; set `g_foreground` correctly; make `deactivate_active()` not clear target (caller decides). For system_back save target id pointer, clear g_return_target/g_origin after attempting; call existing activation path; return error appropriately. On activation success, clear target/origin; on activation failure, existing path sets LAUNCHER/current null, and function clears target/origin. Ensure `app_shell_show_launcher` from SYSTEM does not clear target. Add `system_back` guard. `set_enabled` target clearing: if `!enabled && g_return_target != NULL && strcmp(g_return_target->id, app_id)==0` clear it; rollback on save failure should restore previous target (save old pointer and restore if candidate commit fails). Keep current clearing behavior.
`main/app_main.c`: in `target_shell_start`, after shell start, delete the `visible_count > 0` auto-activate block entirely; log `shell ready active=(launcher)` if no active; keep restored-current log. `main/app_main.c` will also be modified later for shell UI; compile with current code if no shell UI yet.

- [x] **Step 4: Run GREEN host**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`.
Expected: all host tests pass including new navigation tests (current count +1). Run target build optionally if app_main change compiles: `idf.py -B build/target build` → success. If any old test's expected lifecycle conflicts, resolve by checking spec, never by removing assertion.

- [x] **Step 5: Commit**

```bash
git add main/app_shell/include/nomi/app_shell.h main/app_shell/src/app_shell.c main/app_main.c tests/host
git commit -m "feat: add shell system-page state and return semantics"
```

---

### Task 5: Shell UI、手势、熄屏唤醒与本地控制

**Files:**
- Create: `main/app_shell/include/nomi/shell_control.h`, `main/app_shell/src/shell_control.c`; `main/app_shell/include/nomi/shell_ui.h`, `main/app_shell/src/shell_ui.c`; `tests/host/test_shell_control.c`
- Modify: `main/app_shell/src/app_shell.c` only if a UI sync hook is needed (prefer target main polling; no app_shell UI calls); `main/app_main.c` (`shell_ui_start`/`shell_ui_tick`), `main/CMakeLists.txt` (sources/deps)
- Modify: `scripts/tests/test_ui_font_glyphs.py`, `components/core_ui/fonts/ui_glyphs.txt`, 5 generated font C files, `components/core_ui/fonts/README.md`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Produces `shell_control.h`:
  ```c
  typedef enum { SHELL_BRIGHTNESS_20=0, SHELL_BRIGHTNESS_40, SHELL_BRIGHTNESS_60, SHELL_BRIGHTNESS_80, SHELL_BRIGHTNESS_100 } shell_brightness_t;
  typedef enum { SHELL_SCREEN_OFF_NEVER=0, SHELL_SCREEN_OFF_60, SHELL_SCREEN_OFF_120, SHELL_SCREEN_OFF_300 } shell_screen_off_t;
  typedef enum { SHELL_LANGUAGE_ZH_CN=0, SHELL_LANGUAGE_EN_US } shell_language_t;
  typedef enum { SHELL_PAGE_ROOT=0, SHELL_PAGE_CONTROL, SHELL_PAGE_SETTINGS, SHELL_PAGE_LANGUAGE, SHELL_PAGE_SCREEN_OFF, SHELL_PAGE_APPS, SHELL_PAGE_POWER, SHELL_PAGE_CONFIRM_RESTART, SHELL_PAGE_CONFIRM_SHUTDOWN } shell_system_page_t;
  typedef struct { esp_err_t (*set_brightness)(uint8_t percent, void *ctx); void *ctx; } shell_display_port_t;
  ```
  Pure functions: `shell_brightness_from_config(const char*)`, `shell_brightness_config_value(shell_brightness_t)`, `shell_brightness_percent(shell_brightness_t)`, `shell_brightness_adjust(shell_brightness_t,int)`, `shell_screen_off_from_config`, `shell_screen_off_config_value`, `shell_screen_off_seconds`, `shell_screen_off_adjust`, `shell_language_from_config`, `shell_language_config_value`, `shell_language_toggle`, `shell_page_back(shell_system_page_t)`.
  Config/action functions: `shell_control_read_brightness(shell_brightness_t*)`, `shell_control_read_screen_off(shell_screen_off_t*)`, `shell_control_read_language(shell_language_t*)`, `shell_control_set_brightness(const shell_display_port_t*, shell_brightness_t next, shell_brightness_t *out_applied)`, `shell_control_set_screen_off(shell_screen_off_t next, shell_screen_off_t *out_applied)`, `shell_control_set_language(shell_language_t next, shell_language_t *out_applied)`, `bool shell_control_should_sleep(uint32_t now_ms, uint32_t last_activity_ms, uint32_t timeout_seconds, bool touch_pressed, bool display_on)`.
  - Mapping values: brightness percent 20/40/60/80/100 and config strings `"percent_20"`..`"percent_100"`; unknown → fallback `"percent_100"`. Screen off seconds 0/60/120/300 and config strings `"off"`/`"seconds_60"`/`"seconds_120"`/`"seconds_300"`; unknown → `"off"`. Language `zh-CN`/`en-US`, unknown → `zh-CN`. `adjust` clamps brightness boundaries; screen-off wraps modulo 4. `page_back`: ROOT→ROOT; CONTROL/SETTINGS/POWER→ROOT; LANGUAGE/SCREEN_OFF/APPS→SETTINGS; CONFIRM_RESTART/CONFIRM_SHUTDOWN→POWER. `should_sleep`: true iff display_on && timeout_seconds>0 && !touch_pressed && `(uint32_t)(now_ms - last_activity_ms) >= timeout_seconds*1000u`.
  - `shell_control_set_brightness`: validate port; read current config; apply new via port; if apply fails return error and `out_applied=current` (no config write); patch core config using `core_config_core_patch(CORE_CONFIG_CORE_SCHEMA_VERSION, false, 0, ...)` with enum value; if patch fails, best-effort reapply old brightness via port, set out_applied=current, return patch error; on success out_applied=next. `set_screen_off`/`set_language`: read current, patch new; on failure out=current and return error. `read_*` use core config getters.
- Produces `shell_ui.h`: `void shell_ui_start(void); void shell_ui_tick(void);` (target-only; called by `main/app_main.c`).
- Consumes: `app_shell_*` state API; `app_registry_*`; `core_config_get_core_enum`/`core_config_core_patch` (private header); `core_ui_display_*`/touch APIs (private `ui_internal.h`); `core_power_*`; shared UI Kit/theme/fonts.

- [x] **Step 1: Write failing `shell_control` host tests**

Create `tests/host/test_shell_control.c` with fake NVS + core_config engine (same setup/source list pattern as `test_core_config_engine`, plus `main/app_shell/src/shell_control.c`) and a fake display port recording calls/results. Tests:
- `test_shell_enums_map_to_config_and_cycle`: all brightness/timeout/language config strings/percents/seconds; unknown fallbacks; brightness adjust at 20 and 100 stays; screen-off + at 300→off and - at off→300; language toggle.
- `test_page_back_targets`: full mapping table.
- `test_brightness_apply_persist_and_rollback`: happy path (apply new, config readback new, persist, out new); apply failure (no patch, old config/out); NVS set failure (apply called new then old, config old, out old, error returned); fake port call count/sequence exact.
- `test_language_and_timeout_persist_failures_keep_old`: successful patch/readback; `fake.fail_set` failure leaves previous value in config and out=current for both.
- `test_auto_off_predicate_handles_pressed_disabled_and_wrap`: timeout 0, display off, pressed true, exactly below threshold, at/above threshold, `now` wrap (e.g., last=0xFFFFFF00, now=0x00000100) true; timeout seconds*1000.
Add target to tests CMake with `fake_nvs_backend.c`, config sources, `shell_control.c`, include paths.

- [x] **Step 2: Run RED**

Run: `cmake --build build/host --target test_shell_control` → FAIL missing header/functions. Record.

- [x] **Step 3: Implement `shell_control.c` to GREEN**

Implement mappings, config reads/patches, apply/persist/rollback per Interfaces; keep code LVGL-free and no Chinese strings. Use `nomi/config_internal.h` for `CORE_CONFIG_CORE_SCHEMA_VERSION`/patch; use `core_config_get_core_enum` for reads. Run:
`cmake --build build/host --target test_shell_control && ctest --test-dir build/host -R test_shell_control --output-on-failure` → PASS.

- [x] **Step 4: Write `shell_ui.c` + glyph coverage RED**

Implement target UI file per layout/copy in "Shell UI 固定布局与文案" with states: `s_ui.page`, `s_ui.started`, page-root pointer, gesture-layer root/strips, wake-overlay pointer, notice enum, cached brightness/timeout/language, `shell_control` calls, `s_ui.port`. Implement page building, callbacks, gestures, foreground sync, wake/sleep overlay, error handling per spec.
- Before font regeneration, add `ROOT / "main" / "app_shell" / "src" / "shell_ui.c"` to `SOURCES` in `scripts/tests/test_ui_font_glyphs.py`; run `python3 -m unittest discover -s scripts/tests -p 'test_ui_font_glyphs.py'` → expected FAIL listing non-ASCII chars used in shell_ui.c missing from ui_glyphs.txt (RED for generated fonts).
- Keep source comments ASCII; only UI-visible strings contain Chinese.

- [x] **Step 5: Add missing glyphs and regenerate shared fonts**

Add all reported non-ASCII chars (plus current strings' chars) to `components/core_ui/fonts/ui_glyphs.txt`; ensure existing glyph lines remain (append new chars to a new line or same; script treats each line minus comments). Download source TTF with verified SHA per `fonts/README.md`, run `python3 scripts/tools/generate_ui_fonts.py --font /tmp/NotoSansSC-var.ttf`; do not commit TTF. Update fonts README glyph count/size note. Re-run font glyph Python test → PASS. Record old/new source C sizes and linked impact later; do not manually edit generated font C files.

- [x] **Step 6: Integrate main & build**

- `main/CMakeLists.txt`: add `app_shell/src/shell_control.c`, `app_shell/src/shell_ui.c`, require `core_power` (and `core_board` only if directly included). Add shell_ui.h/shell_control.h include path already under app_shell/include.
- `main/app_main.c`: include `nomi/shell_ui.h`; after `app_shell_start` success call `shell_ui_start()` (after log or before; do not alter APP activation semantics); in `target_shell_frame`, call `app_shell_process_ui()` then `shell_ui_tick()`; if shell start failed leave UI unstarted (tick no-op).
- `shell_ui_start`: if already started return; set display port `{core_ui_display_set_brightness, NULL}`; read config via shell_control; apply saved brightness best-effort (on failure log/notice, fallback 100); create gesture layer (strips added to screen, above normal layer); set last_activity from core_ui; page ROOT; call sync; raise gesture layer. Do not block; do not log secrets.
- `shell_ui_tick`: sync foreground: if `APP`, destroy page root, no notice changes, keep gesture layer raised (unless wake overlay); if `LAUNCHER`, build/rebuild launcher when foreground changed or `s_ui.dirty`; if `SYSTEM`, build/rebuild page for `s_ui.page`; `dirty` set by callbacks/rebuilds. Raise gesture layer whenever no wake overlay. Process pending sleep/wake flags; compute auto-off with `shell_control_should_sleep(now, core_ui_touch_last_activity_ms(), cached_timeout_seconds, core_ui_touch_is_pressed(), screen_on)`; use `esp_timer_get_time()/1000` for now; on sleep failure log, set notice, back off retry (e.g., 5 s) and keep screen on; on success set screen_on=false and create/show black wake overlay on top (with press/release/press-lost callbacks; press sets wake request, release sets release flag; tick sets display on via `core_ui_display_set_powered(true)` and keeps overlay until release; then deletes overlay; wake touch never reaches gestures/buttons). Clear notice on successful navigation/action.
- Gesture strips callbacks: PRESSED records point, RELEASED/PRESS_LOST classify dx/dy (>=60 px, |dx|>=2|dy|, correct sign); on valid left call `app_shell_show_launcher` (from SYSTEM too); right call `app_shell_show_system_page` only if foreground LAUNCHER/APP and set page ROOT; callbacks should not delete objects; `s_ui.dirty=true`; on errors set notice. System button callback opens system page root. System root Back calls `app_shell_system_back`; if error set notice and page ROOT; subpage Back sets `page=shell_page_back(page)` and `dirty`; nav/actions clear notice at start.
- Page callbacks: launcher card → `app_shell_activate(id)`; on error notice OPEN_FAILED; apps rows → enable/disable via `app_shell_set_enabled`; up/down → build current visible-id array, swap, `app_shell_set_order`; errors notice SAVE_FAILED; language → `shell_control_set_language`; timeout adjust → `shell_control_set_screen_off`; brightness ± → `shell_control_set_brightness`; on success update cache and (for timeout) reset nothing in core activity; on failure notice BRIGHTNESS_FAILED/SAVE_FAILED; immediate off → pending sleep; power confirm → call `core_power_restart()` / `core_power_shutdown()`, on any returned error set POWER_RESTART_FAILED/POWER_OFF_FAILED and rebuild; on shutdown success no return; do not show success. Confirm pages use Cancel/Confirm buttons.
- In app management, enabled order buttons only when >1 visible; all registry apps shown with status; app names use descriptor name_zh/en based on current language; no hardcoded "today".
- `shell_ui_tick` rebuild should not run inside LVGL callbacks; callbacks only set state/call core and `dirty=true`; tick next frame rebuilds. Avoid delete-inside-callback.
- Handle allocation failures minimally: if page creation fails, log and leave gesture layer; no crash. Use helper wrappers with NULL checks akin Today UI patterns; if `nomi_button_create` returns NULL skip.

- [x] **Step 7: Host + target builds**

Run `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure` → expected CTest 34/34. Run ASan/UBSan: `cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g' && cmake --build build/host-asan && ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure` → expected 34/34. Run Python tests → 47. Run target: `idf.py -B build/target build` → no project warnings/errors. Record counts. If target fails, fix only within task scope; do not weaken tests.
Note: `shell_ui.c` target-only cannot compile in host; gate is host success + target build; real UI verification follows Task 6.

- [x] **Step 8: Commit**

```bash
git add main/app_shell main/app_main.c main/CMakeLists.txt tests/host scripts/tests/test_ui_font_glyphs.py components/core_ui/fonts
git commit -m "feat: add launcher, system pages and local shell controls"
```

---

### Task 6: 真机验证（临时多 APP 自测固件）与干净固件

**Files (temporary, uncommitted; restore before end):**
- Temporary: `main/app_registry.c`/`main/CMakeLists.txt` (register `smoke_app` + minimal failing test APP; compile dependency), temporary `main/shell_selftest.*` or equivalent test hook, temporary framebuffer dump access in `components/core_ui/target/ui_display_esp.c` if needed, temporary page-driving accessors in `shell_ui.c` (uncommitted).
- Deliverable: evidence in `/tmp` only (logs, screenshots, captured config values); no committed temp files.

**Interfaces/entry:** use the implemented shell UI and product entry; temporary test hooks may call existing Shell/core APIs and UI page setters, but must not bypass the code paths under test for feature claims (gesture/wake/touch user checks use real touch).

- [x] **Step 1: Pre-device checks**

Ensure worktree clean besides no temp files; record baseline image size/DIRAM and UI stack/heap; capture previous known good Today config (language, brightness, screen_off, current app, enabled/order) via temp log or system page; do not print WiFi credentials/secrets. Confirm device port (`/dev/cu.usbmodem*`) and current firmware; do not erase NVS/data.

- [x] **Step 2: Temporary multi-app registry + selftest firmware**

Temporarily add `smoke_app` and a minimal test APP descriptor whose `activate` can be made to fail on demand (or a dedicated failing APP) to `main/app_registry.c`; add needed target dependencies; add temporary selftest/hook for screen capture/page driving. Build and flash temporary firmware **without erasing NVS/data**. Do not commit these files. Log app registry count and foreground transitions.
- Verify on device: launcher shows Today + Smoke + failing test app (and possibly disabled ones); activation success/failure; return target flow; system page entries; all pages render. Capture a visual matrix (≥14 PNG 466×466 in `/tmp`): launcher zh single app, launcher en single, launcher multi (Continue), empty launcher, system root zh/en, control center zh/en, settings, language page, auto screen-off, app management with enabled/disabled rows, power, confirm restart, confirm shutdown, and at least one error notice. Use existing temporary framebuffer dump method; no screenshots committed.
- User confirmation: ask user to inspect the matrix and confirm readability/safe circle/missing glyph/overlap/contrast. Record exact result; if user does not confirm, keep visual-related traceability partial.

- [x] **Step 3: Real touch / user interaction verification**

Ask user (or perform if direct touch instrumentation available) to verify on the device:
1. In Today left edge inward swipe → launcher; right edge → system page; in launcher right edge → system page; in system left edge → launcher; system/settings subpage Back and root Back; button taps work; ordinary taps/vertical scroll do not trigger gestures.
2. Launcher card opens Today; return via system back reopens target; disable target in system page then root Back → launcher/error; disable all apps → empty launcher with system entry; re-enable.
3. Control Center brightness 20/40/60/80/100 visibly differs; `立即熄屏` works; touch wakes to same page; first wake touch does not activate a button/gesture; enable auto-off 1 minute, verify on launcher/system/Today and during a held touch (no sleep while held); re-enable off after test.
4. Language switch updates launcher/system pages; Today updates within ~1s; persistence after reboot.
5. Temporary multi-app: reorder Today/Smoke, disable/re-enable, current restore; failing APP from launcher → stays launcher with notice; attempt return to disabled target → launcher.
6. Power page: Cancel/confirm restart → reboots and restores startup rule; confirm shutdown → device off by AXP2101; user presses PWR to power on; record USB vs battery conditions and whether power-off actually happens. If shutdown fails or USB behavior differs, stop and report; don't mark success.
Record logs/user confirmations in `/tmp` evidence. No credentials/log secrets.

- [x] **Step 4: Loop/resource evidence (temporary selftest)**

With temporary selftest, run bounded loops on device: e.g., 50 screen-off/on cycles and 50 page rebuild/foreground transitions (Today active / launcher / system) while Today timer runs; log before/after `objects`, `ui stack_hwm`, `heap_free`, `psram_free`, flushes, no WDT/panic. Use no arbitrary long run; report actual counts and any trend. Also capture `core_power` init result and AXP readiness logs. Do not claim CPU/hardware power savings.

- [x] **Step 5: Restore temporary code/config and clean firmware**

- Remove all temporary selftest/page-hook/framebuffer/registry/CMake/source modifications; use `git status`/diff to prove only planned Task 1–5 code remains, `main/app_registry.c` back to only `&today_app`, and no temporary symbols remain.
- Restore product NVS config to recorded state (language, brightness, screen_off, Today enabled/order/current; remove temporary app state as Shell pruning would or via temp harness—ensure final clean boot restores Today if current was Today). Do not erase NVS/data or WiFi credentials. Record before/after values.
- Rebuild clean target firmware from `sdkconfig.defaults` (clean if needed); flash; capture boot and reboot logs: AXP/power and board bus logs, `shell ready active=today (restored current)` or launcher as applicable (if current Today restored), CO5300/CST9217 ready, SNTP sync (if network), no panic/WDT/errors; user confirms clean launcher/system pages and Today default page still normal. Record sha256, image size/factory free, DIRAM, UI stack/heap, objects, font/glyph impact.
- If user cannot confirm clean behavior, mark remaining acceptance partial; do not claim full completion.

- [x] **Step 6: Fix defects TDD if any**

If device/tests reveal defects, stop, write a failing host test where possible, implement minimal fix, rerun full host+target tests and redo affected device checks; record rulings in plan/ledger. Do not hide failures or weaken tests. (No commit for this step unless code fixes; follow task commit pattern.)

---

### Task 7: 文档/追溯同步、全量验证、fresh review、合并与 CI

**Files:**
- Modify: `docs/design/{01-系统架构与线程模型.md,02-App框架与SDK规范.md,03-Core服务接口规范.md,05-数据与存储格式规范.md,07-测试与验收规范.md,11-共享UI-Kit规范.md,12-启动器与系统页面与本地控制设计.md,README.md}`, `docs/design/adr/0004...`, `docs/design/adr/0005...`, `docs/design/traceability/{today.csv,apps.csv,README.md}`, root `README.md`, `AGENTS.md`, `docs/CONTEXT_HANDOFF.md`, this plan.
- Test/verify commands no file changes except docs.

- [x] **Step 1: Sync docs with actual implementation**

- 01: mark `core_board`/`core_power` and Shell UI actually implemented; record actual dependency edges, API status, startup order (`core_power_init`, shell UI start/tick), and the removed bring-up behavior; update device evidence/status only from Task 6.
- 02: update SDK-31/32 §9.9 from pending to implemented with verification notes; keep Today/other apps unaffected.
- 03: replace "待实现" notes for API-38/39 with actual signatures/semantics and tested status; document core_ui display/touch activity APIs and `core_board`/`core_power` interfaces; update config schema current to v3; traceability rows.
- 05: change core schema current to v3, JSON example include new keys, note v2 migration; keep data rules truthful.
- 07: set T-INT-SHELL-01 status (implemented only if all host/device/user checks pass, otherwise planned/partial with exact gaps); update T-INT-APPSWITCH-01 and T-TODAY-09 status/notes per evidence; add final evidence summary (host counts, target size/DIRAM, resource stats, visual matrix and user confirmations, temp harness removal, clean firmware sha256); update revision line and traceability matrix.
- 11: record font glyph count/size impact and Shell pages usage; no theme change.
- 12/ADR-0004/0005/design README: record implementation status/deviations/rulings; ADR-0005 sync checklist all applicable boxes checked; no behavior change without user approval.
- Traceability CSVs: update IDs/status/notes accurately; new T-INT-SHELL-01 stays planned unless fully verified; don't mark T-TODAY-10/11/13 or T-INT-UI-01 complete.
- Root README/AGENTS/CONTEXT: current status implemented/verified with honest gaps; plan list entry; link to plan + design. Do not overwrite prior history; mark older status as previous stage.

- [x] **Step 2: Full verification before claiming completion**

Run in worktree:
- `cmake --build build/host`; `ctest --test-dir build/host --output-on-failure` → expect **34/34**.
- ASan/UBSan: configure/build `build/host-asan` as needed; `ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure` → expect **34/34**.
- `python3 -m unittest discover -s scripts/tests` → expect **47** tests OK.
- `python3 scripts/checks/run_all.py --base 1ddd5ff --head HEAD` → expect **5 checks passed** (after all docs/commits).
- `git diff --check 1ddd5ff..HEAD` → no output.
- Target clean build with installed IDF activation → no warning/error from project sources; record size/factory/DIRAM; confirm no temp strings (`grep` for temp selftest/registry/test dump), Registry count=1, clean `git status`.
- Any failure: investigate, fix with TDD and rerun all; report actual counts, not expected.

- [x] **Step 3: Fresh whole-branch review**

Generate review package from base `1ddd5ff` to HEAD; dispatch fresh independent reviewer (read-only). Include design 12/ADR-0005, plan, Review Focus, and ledger rulings. Reviewer must re-run host/ASan/Python/gates read-only, not rebuild target/flash; must check device-only evidence as recorded. Categorize Critical/Important/Minor and verdict. Address Critical/Important with TDD and rerun; record Minor as deferred with justification. Save review outcome in plan Execution Results and 07/ledger, but don't claim review before it occurs.

- [x] **Step 4: Merge, push, CI, final plan record**

- Verify worktree clean, branch ahead of `main`; `git merge-base --is-ancestor main <branch>` and ff-only merge to `main`; push `origin main`. Re-run host/ASan/Python/run_all/diff-check on `main` after merge and record target build result if rebuilt.
- Poll GitHub Actions for the pushed SHA(s); record `design-guards` and `host-tests` statuses. Known existing `host-tests` failure is recorded as known (user direction: do not investigate in this task); do not report it as passing. If new failure caused by this branch, stop and fix.
- Update plan checkboxes/Execution Results/Rulings/fresh review/merge/CI evidence; commit and push docs version point; poll CI for final SHA. Clean up this plan's scratch ledger workspace only after verifications. Do not remove other worktrees.
- Final report in Chinese: what was built, exact verification counts/evidence, user confirmations, deferred minors, known CI failure, remaining gaps. Do not claim unverified things.

---

## Rulings（执行期）

- **Task 1 / R1**：核心 `core_config` 的 enum 选项值必须以 ASCII 字母开头（现有 `valid_option_value` 契约及测试）。设计草案中的纯数字 enum 值无法通过 schema 校验，因此改用 `percent_20`/`percent_40`/`percent_60`/`percent_80`/`percent_100`（默认 `percent_100`）与 `off`/`seconds_60`/`seconds_120`/`seconds_300`（默认 `off`）；用户可见档位/行为不变。已同步设计 12/03/05、ADR-0005、计划与本任务测试。代价：控制面 schema 的 value 字符串必须使用字母前缀形式，不能使用早期草案的纯数字字符串。
- **Task 5 / R2**：计划/brief 的自动熄屏回绕测试示例 `last=0xFFFFFF00, now=0x00000100, timeout=1` 的 elapsed 为 512ms，小于 `timeout_seconds*1000=1000ms`，应为 false；测试使用该值断言 false，并用 `now=0x00000400`（elapsed 1280ms）断言 true。公式仍为 `timeout_seconds*1000`，不改变行为。
- **Task 6 / R3**：临时 framebuffer 采集将 466×466 RGB565 以 107 个 4096 字节分块写入产品 `/data` 分区；该分区此前已因历史临时测试遗留约 630 个孤儿簇，仅约 107 空闲簇。逐阶段采集占满剩余空间，期间语言/配置写入失败，并最终造成 `/data` 根目录 131 个无效项、APPS/WEATHER/SYSTEM 目录为空、仅剩 6–11 空闲簇。第 15 阶段采集因此失败；改用临时 RLE 压缩采集（未提交，已删除）补采阶段 14/15。诊断固件确认真实天气抓取成功但缓存写入失败 `CORE_WEATHER_ERROR_STORAGE`，Today 显示“离线 · 更新于…”。`components/apps/today` 与 `components/core_weather` 在本分支自 `1ddd5ff` 起无改动，不是 Task 1–5 代码回归。经用户明确批准，仅擦除并重新格式化 data 分区（`0xD00000`, `0x300000`），保留 NVS/WiFi/核心配置；格式化后 748/751 簇空闲，天气缓存 `CACHE~1.JSO` 写入成功（404 字节，provider=tencent，fetched_at=1798815616），用户确认 Today 恢复且干净固件页面正常。教训：后续临时真机图像采集应避免占用产品 data 分区，或在采集前确认分区有充足空闲空间。
- **Task 7 / R4**：fresh review 的 3 项 Important（根 README 旧尾句、README/AGENTS 提前声称合并、CONTEXT 旧状态）均在 `c900188` 以文档修复；6 项 Minor 中字体计数口径（实际生成字体 223→275、`ui_glyphs.txt` 非 ASCII 128→180/+52）、设计 01 旧句、`ui.csv` 旧状态、错字与计划跟踪已在 `c900188` 修复；仅 `shell_ui.c` 的 `make_app_row` 未使用 `language` 参数（无害代码卫生）deferred，原因：不改产品代码以保持已验证的最终固件 sha256/设备证据，后续清理。

## Execution Method

用户此前选择的执行方式为 **`executing-plans`（本地内联）**。计划确认后：在当前 `main` 提交并推送计划确认版本点 → 创建独立 worktree/分支（建议名 `shell-local-controls`，基于设计提交 `1ddd5ff` 或计划确认提交）→ 按 Task 1–7 执行、每任务先 RED 后 GREEN、每任务提交 → Task 6 临时固件验证与用户确认 → Task 7 全量验证/评审/ff-only 合并/推送/CI 记录。

新 worktree 若没有构建目录，先按以下方式配置：

```bash
cmake -S tests/host -B build/host
cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
# 目标构建脚本：bash -c 'set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh" >/dev/null 2>&1; set -u; idf.py -B build/target set-target esp32s3'
```

Task 1–5 主机测试前确保 `build/host` 已按最新 CMake 重新配置（`cmake -S tests/host -B build/host`）；Task 7 的 ASan/UBSan 使用 `build/host-asan`（若不存在则按上面方式配置）。

## Verification Notes / Execution Results

- **Task 1–5 实现与提交**：`cf8afbc`（核心配置 v3: `display_brightness`/`screen_off_timeout`，R1）；`96dd71c`（`core_board` 共享 I²C、触摸活动、显示亮度/开关）；`6950496`（`core_power` + AXP2101 最小关机适配）；`ce4b7e0`（App Shell SYSTEM 三态/返回目标/来源/启动语义）；`2bad24c`（Shell UI、手势、熄屏唤醒、本地控制、共享字体）。每个任务先观察 RED 后 GREEN；计划 Task 1–5 复选框均已勾选。
- **Task 6 真机验证（2027-01-01，ESP32-S3 `/dev/cu.usbmodem101`，未擦除 NVS/WiFi；data 分区按 R3 经用户批准格式化）**：
  - 临时多 APP 固件（Today + 框架自检 Smoke + 会激活失败的 Fail Test；全部未提交并已删除）配合临时 framebuffer/RLE 采集，取得 16 张 466×466 视觉矩阵（`/private/tmp/shell-visual/00…15_*.png`）：多/单/空启动器（中/英）、系统首页（中/英）、控制中心（中/英）、设置、语言、自动熄屏、应用管理（启用/停用行）、电源、重启确认、关机确认、英文启动器错误提示（`Could not open app`）。用户确认视觉正常（可读性、安全圆、缺字、重叠、对比度无问题）。
  - 真实触摸（用户逐项操作并确认全部通过）：Today 左右边缘手势、启动器/系统页手势与返回、普通点击/纵向滑动不误触、亮度五档、立即熄屏与触摸唤醒（唤醒手势不触发按钮）、自动熄屏 1 分钟与按住不熄屏、语言切换与 Today 约 1s 更新、临时多 APP 排序/启停/当前恢复、Fail Test 失败停留启动器并显示提示、权限/禁用目标回退、空启动器与系统入口。电源页：用户确认重启成功、USB 供电下关机成功断电并按 PWR 上电；串口仅捕获到一次重启序列（22:30:06，`AXP2101 ready`、`active=smoke (restored current)`；关机断电期间串口自然中断，无法留下启动日志）。重启后 `restored current` 与语言/APP 状态持久化按用户确认记录。
  - 有界资源压力（临时 selftest，未提交并已删除，日志 `/private/tmp/nomi-shell-task6-stress.log`）：50 次熄屏/唤醒（`screen off`/`screen on` 各 50），50 个 Today→启动器→系统→Today 循环 = 150 次前台切换（Today `activate` 51 次含恢复、每次 `objects=42`）；`STRESS_BEGIN objects=47 heap_free=5707296 psram_free=5655908 flushes=7`；`OFF_DONE objects=47 heap_free=5706368 psram_free=5655908 flushes=64`；`FG_DONE objects=15 heap_free=5713292 psram_free=5655908 flushes=263`；`END objects=15 heap_free=5713300 psram_free=5655908 flushes=263`；`RESTORED objects=47 heap_free=5711772 psram_free=5655908 flushes=267`；`ui stats stack_hwm=3400`（开始/中间/结束），天气任务 `weather stats stack_hwm=3224–3492`；全程无 ERROR/panic/WDT。未声称 CPU/硬件功耗下降。
  - 临时诊断确认天气抓取成功但缓存写入失败源于 `/data` 损坏（R3）；仅格式化 data 分区后天气缓存写入成功，`/data` 748/751 簇空闲。`Today`/`core_weather` 代码未在本分支改动。
  - 临时代码全部移除（`git status` 干净，HEAD `2bad24c`；无 `shell_selftest`/`shell_stress`/`shell_diag`/`shellfail`/`shell_ui_test_`/临时分块残留）。最终干净固件 `build/target/nomi_display.bin` sha256 `ba67db252f35b148092295309625f68680db1eeb0d3d1e63ebdb8ee9c30ca0cf`，2,315,488 字节 / `0x2354e0`，factory 余量 `0x3cab20`（63%），bootloader `0x5240`（36% free），DIRAM `261297/341760`（76.46%），未擦除 NVS；干净构建无项目 warning/error。
  - 格式化后最终干净启动/重启（日志 `/private/tmp/nomi-shell-task6-clean-boot-formatted.log`、`clean-boot.log`、`clean-reboot.log`、`clean-boot2.log`）：`nomi.board: shared i2c bus ready`、`nomi.power: AXP2101 ready`、`CO5300 panel ready 466x466`、`CST9217 touch ready`、`shell ready active=today (restored current)`、`nomi.app.today: activate ... objects=42`、`nomi.shell: shell ui started`；格式化后首启 `ui stats stack_hwm=3420 heap_free=5730168 psram_free=5678704 flushes=6`、`weather stats stack_hwm=3224 heap_free=5734460 psram_free=5678704`；SNTP 首轮超时后 `SNTP sync ok`；重启日志 `ui stack_hwm=3480–3488`；全程无 panic/WDT/ERROR。用户最终确认：Today 天气正常且不再显示“离线”，默认页、启动器/系统页面正常，干净固件通过。
  - 共享字体影响：字形需求 223→275（新增 52 字符），5 个生成字体源文件字节增量：`caption_14 +67,203`、`body_16 +81,935`、`label_bold_16 +85,076`、`title_22 +150,099`、`h1_36 +366,681`。
- **Task 7 文档同步（提交 `aaf8958`，随后评审批次 `c900188`）**：同步设计 01/02/03/05/07/11/12 与 README、ADR-0004/0005、`docs/design/traceability/{apps.csv,today.csv,ui.csv,README.md}`、`docs/apps/today/验收与测试.md`、根 `README.md`/`AGENTS.md`/`docs/CONTEXT_HANDOFF.md` 与计划：核心 schema v3/12 字段（`display_brightness`/`screen_off_timeout`，R1）；`core_board`/`core_power` 实际 API 签名/状态与启动顺序；`core_ui` 私有显示/触摸 API；Shell 三态/返回/启动语义、Shell UI/手势/唤醒层/本地控制；共享字体字形实测 **223→275**（`ui_glyphs.txt` 非 ASCII 128→180，+52 字符；评审纠正此前 274/50 口径）；`T-INT-SHELL-01`/`T-INT-APPSWITCH-01` implemented，`T-TODAY-09` 保持部分（Today 内容点击/长按、实体侧键未逐项验证），`T-TODAY-10/11/13`、`T-INT-UI-01` 未完成；R3（临时采集致 `/data` 损坏，经用户批准仅格式化 data 分区，NVS/WiFi 保留）写入计划/设计/ADR/追溯/状态文档；无临时截图/日志/凭据入库。
- **Task 7 全量验证（worktree 与合并后 `main` 均复跑）**：主机 CTest **34/34**、ASan/UBSan **34/34**（`build/host`、`build/host-asan`）、Python **47**、`python3 scripts/checks/run_all.py --base 1ddd5ff --head HEAD` **5/5**、`git diff --check 1ddd5ff..HEAD` 无输出；目标干净构建无项目 warning/error（`/tmp/nomi-shell-task6-clean-build2.log` 中 `error:`/`warning:` 计数 0），`build/target/nomi_display.bin` sha256 `ba67db252f35b148092295309625f68680db1eeb0d3d1e63ebdb8ee9c30ca0cf`、2,315,488 字节/`0x2354e0`、factory 余量 `0x3cab20`（63%）、bootloader `0x5240`（36% free）、DIRAM `261297/341760`（76.46%）；`git status` 干净、无临时符号（`grep` 无 `shell_selftest`/`shell_stress`/`shell_diag`/`shellfail`/`shell_ui_test_`/临时分块残留）、Registry 仅 `&today_app`（干净启动 `app registry count=1`）。门禁首次失败 `check_traceability.py`（`T-INT-APPSWITCH-01` implemented 缺 `test_ref`）已补 `tests/host/test_app_shell_lifecycle.c;tests/host/test_app_shell_navigation.c` 后 5/5 通过；未弱化任何测试断言。
- **Task 7 fresh whole-branch review（独立只读 reviewer，范围 `1ddd5ff..aaf8958`）**：结论 **With fixes — 0 Critical / 3 Important / 6 Minor**；reviewer 独立复跑主机 **34/34**、ASan/UBSan **34/34**、Python **47**、门禁 **5/5**、diff-check 干净，并核对最终二进制 sha/大小、stress 日志数值、干净启动/重启日志与 registry count=1；无代码缺陷/Critical。Important 均为文档提前/矛盾声明：(1) 根 `README.md` 状态段残留“待实现/尚未有实现或验证结果”旧尾句；(2) 根 `README.md`/`AGENTS.md` 计划条目提前声称“合并”完成；(3) `docs/CONTEXT_HANDOFF.md` 3 处仍称首期未实现/待写计划。三点均在 `c900188` 修复。Minor：字体计数口径错误（实际 275 glyphs/+52 非 ASCII，非 274/50）已在计划/07/11/12/02/traceability/README/AGENTS/CONTEXT/字体 README 纠正；设计 01 树/限制旧句、`ui.csv` T-INT-UI-01 过时 T-TODAY 状态、03 错字“详见过”、计划头/跟踪项已修；**1 项 Minor deferred**：`shell_ui.c` `make_app_row(..., shell_language_t language)` 参数未使用（无害；不改产品代码以保持已验证固件 sha/设备证据，后续清理）。Residual risks/未自动化：`shell_ui.c` 目标端手势/醒眠/页面重建排序无主机单测（Task 6 用户确认 + bounded stress 覆盖）；`core_board`/`core_power` 目标端口无主机单测（硬件验证）；`core_ui` 新私有 API 无运行时 UI 任务断言（文档契约）；亮度回滚的 re-apply 为 best-effort（已记录）。评审修复后重跑 Python 47、门禁 5/5、diff-check 干净；主机/ASan 在分支与 `main` 复跑 34/34。
- **Task 7 合并与推送**：worktree `git status` 干净；`main`（`17f27db`）是分支 HEAD 祖先，分支领先 7 个提交；在 `/Users/alan/code/nomi-display` 对 `shell-local-controls` 执行 ff-only 合并，`main` 从 `17f27db` 快进到 `c900188`，推送 `origin main` 成功（`17f27db..c900188`）；合并后 `main` 复跑主机 **34/34**、ASan/UBSan **34/34**、Python **47**、门禁 **5/5**、diff-check 干净、`git status` 干净。
- **Task 7 CI（推送 `c900188c9e133d26f072efbbd301a98e058b1784`）**：`design-guards` **completed/success**（run `53158122234`）；`host-tests` **completed/failure**（run `53158122213`）——按用户既有指示，已知既有失败不在本任务调查、不写成通过。最终文档版本点（本计划/状态收尾提交）推送后另行轮询其 CI 并记录于最终汇报/台账。
