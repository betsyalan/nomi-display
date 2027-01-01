# Today 验收收口（安全圆修复、离线/生命周期/长跑与视觉证据） Implementation Plan

> 评审/执行状态：**已获用户确认（2027-01-01）**；已按 `executing-plans` 在独立 worktree `today-acceptance` 完成实现、设备/视觉/长跑验证、fresh review 与 ff-only 合并 `main`（2027-01-01）。本计划只收口 Today 验收缺口；启动器/系统页面与 APP 切换（下一任务）不在本计划范围。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 修复 Today 底部三栏在极端文本下超出 r=190 安全圆的已知缺口（T-TODAY-08），补主机几何/生命周期回归、真机自动截图/视觉确认、离线/重复生命周期/长跑证据，并如实更新验收与追溯状态。

**Architecture:** 保留底部三栏的两根竖分隔线；将单位从数值移入标签（数值只留数字/温度值），整体上移下半区 20px、收拢左右列并调整标签/数值宽度与分隔线位置，新增 Today 私有温度字体 `today_value_34`（SemiBold 34px）使极端温度在 r=190 内完整显示；几何常量移入共享私有头供视图与 Python 几何回归（解析生成字体的 adv_w/kerning/行高度计算文本/框边界与分隔线间距）同时使用。生命周期/离线/长跑/视觉矩阵通过**临时、不提交**的自测固件与诊断钩子采集，验证后删除并刷回干净固件。最终同步规格/Today 文档/追溯并走全量验证、fresh review、ff-only 合并与 CI。

**Tech Stack:** C11、LVGL 9.4、ESP-IDF 6.0.2（ESP32-S3）、CMake/CTest、ASan/UBSan、Python unittest、临时 framebuffer dump + host PNG 转换（仅 `/tmp`）。

**Spec:** [Today UI设计](../../apps/today/UI设计.md) §2/§3/§9、[功能设计](../../apps/today/功能设计.md) §3.3、[验收与测试](../../apps/today/验收与测试.md)、[配置规范](../../apps/today/配置规范.md)、[07-测试与验收规范](../../design/07-测试与验收规范.md)、[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md)。
**上一相关计划（已完成）:** [2026-12-31-today-app.md](2026-12-31-today-app.md)、[2026-12-31-weather-auto-location.md](2026-12-31-weather-auto-location.md)。

## Scope and Decisions（已确认）

| 事项 | 本计划决定 |
| --- | --- |
| 底部安全圆修复 | 内容安全圆仍为 **r=190**（圆心 233,233）；新增 Today 私有字体 `today_value_34`（SemiBold 34px，仅 `0123456789°CF.-` 子集，由 Noto Sans SC 源 TTF 经生成器生成，源 TTF 不提交）用于中心温度；不改共享 UI Kit、不改 Today 配置 schema；字体数 8→9。 |
| 单位归属 | 湿度/风速单位移入**底部标签**：中文 `湿度 %` / `风速 km/h`（英制 `风速 mph`）；英文 `Humidity %` / `Wind km/h`（英制 `Wind mph`）。底部数值只显示数字（`86`、`16`）或 `--`；温度仍为 `20°C`/`20°F`/`--`。单位/语言变化由模型输出标签并在 1 Hz 更新/配置回调中即时生效，无需重启。 |
| 分隔线 | **保留**底部三栏的两根竖分隔线，移至 `x=178/288`、`y=300–359`（高 60px，仍为 1px、`0x8798A6`、50% 不透明度）；文本/标签框不得跨越或贴住分隔线。对象数保持 **42**。 |
| 新底部几何 | 列中心 `x=121/233/346`；标签基线 `y=317`、宽度 `111/100/104`；数值基线 `y=354`、宽度 `48/107/46`（湿度/温度/风速；温度框位于 x=180..287，与 x=178/288 分隔线各留 1px 空隙且容纳 34px `-100°C` 文本宽 107px）；标签字体 `today_small_20`，数值字体 `today_value_24/34/21`。日期宽度 `190→180`（文字宽最大约 141.7px，四角更远离安全圆边缘）；中文农历宽度保持 280，基线 `114→123`（含“农历”前缀的常见完整文案约 270px，原框四角约 r≈196 超出安全圆；下移后四角 r≈189.7 且常见文案完整显示；长闰月约 290px 按既有单行省略规则省略）；英文农历保持 264、随农历基线；时钟基线 `198→204`（为农历下移让位；与秒组最大 r≈184）；天气图标下移 1px（顶部 205，不碰时钟框底 204）；日期/环/刻度锚点不变；下半区 `condition=232`、`range=272`、`status=296`、`labels=317`、`values=354`。 |
| 几何回归 | 新增私有 `components/apps/today/private_include/today_layout.h`（视图与测试共享常量）；Python 测试解析生成字体 C（含新 `today_value_34`）的 adv_w/cmap/kerning/line_height/base_line，验证极端标签与数值宽度不触发省略、所有内容框角在 r=190 内、不超出 466×466、文本与标签框不跨越 x=178/288 分隔线、分隔线为 2 个对象（总对象数 42）；覆盖 zh/en × metric/imperial × 四样式 × 显隐 × 状态组合的几何不变量。新 Python 测试函数使 Python 计数 46→**47**；CTest 目标数保持 31。 |
| 视觉验收 | 临时未提交固件用合成输入覆盖：四样式正常页、五种状态（正常/离线-过期/不可用/时间未同步/天气关闭）、秒/农历开关、中文/英文/英制、极端数值（`100` 湿度、`-100°C`/`100°C`/`100°F`、`500` 风速、长农历/长位置名）。临时 framebuffer dump 写 `/data` 临时文件后由 host `read_flash` 取回为 PNG（仅 `/tmp`，不提交）；给用户展示后记录确认结论。用户未确认则 `T-TODAY-08/15` 保持 `planned` 并记录待确认。 |
| 生命周期 | 主机 `test_app_shell_lifecycle` 增加重复 activate/deactivate 循环（含 launcher/system page 进入返回）与资源计数断言；`test_core_weather_service` 若缺重复订阅循环则补充。设备用临时自测在 UI 任务循环 `app_shell_show_launcher()`/`app_shell_activate("today")`（如 100 次），并临时注册一个会失败的测试 APP 验证回退启动器/清理；不提交临时代码。 |
| 离线矩阵 | 控制面/管理中心/启动器尚未实现，因此“关闭中心/拔 USB 控制面”为 N/A（无该依赖/无该控制面）；本计划用临时自测**临时清除 WiFi 凭据→重启离线→确认 Today 用 RTC 时间/农历与天气缓存显示可用/过期状态且不阻塞→恢复本地测试 WiFi 凭据并确认重连**；凭据/位置/IP/响应不打印不入库，NVS/data 不整体擦除。`T-TODAY-09/10` 保持 planned（下一任务）；`T-TODAY-11` 仅在其验收门槛可由现有控制面范围满足时更新为 implemented，否则保持 planned 并把剩余依赖写明。 |
| 长跑 | 临时自测最少运行 **30 分钟**：每 30 s 切换 Today 核心/APP 配置（样式、秒、农历、语言、单位、天气开关），期间触发天气刷新；记录 `objects=42`、`ui stack_hwm`、`heap_free`/`psram_free`/`flushes` 的起止与趋势、临时 `today_refresh` 刷新耗时（平均/最大）、无 panic/WDT/错误。CPU 占用/硬件功耗无现成测量手段：`T-TODAY-13` 保持 `planned`/部分并在 notes 写明测量缺口，不把长跑稳定性写成功耗通过。 |
| 状态目标 | `T-TODAY-08/15` 仅在几何回归 + 临时截图矩阵 + 用户确认完成时改为 implemented；`T-TODAY-12` 在主机循环与设备重复激活/失败回退通过后更新；`T-TODAY-11` 按离线证据与剩余控制面依赖如实更新；`T-TODAY-13` 保持 planned/部分；`T-TODAY-09/10` 保持 planned。不得把部分覆盖写成全量通过。 |
| 不做 | 不实现启动器/系统页面/控制面/管理中心（下一任务），不改 App Shell 产品逻辑，不改天气/定位业务，不改 Today 配置 schema，不改共享字体/图标资源，不引入运行时缩放，保留底部两根竖分隔线，不提交临时自测/诊断代码、日志、截图、凭据、真实位置或构建产物。 |

> **执行期几何修订（2027-01-01，Ruling）**：按 LVGL 9 逐字形取整公式实测，`today_small_20` 的 `Humidity %` 宽 111px、`today_value_34` 的 `-100°C` 宽 107px；因此采用 `BASELINE_LABEL=317`、`COL_LEFT=121`、`LABEL_WIDTH_LEFT=111`、`TEMPERATURE_WIDTH=107`（左侧标签框 x=66..177、温度框 x=180..287，均与 x=178/288 分隔线保留 1px 空隙，四角仍在 r=190 内）。其余确认的几何/字体决策不变。

> **执行期几何修订 R2（2027-01-01，Ruling）**：按生成字体实测，中文农历完整文案含 `农历` 前缀后常见宽度为 270px（如 `农历丙午年冬月初十 · 壬辰日`），长闰月为 290px；若按初版把农历宽缩到 260px 会截断常见农历行。为保留常见农历完整显示并满足 r=190，改为：农历宽 280、基线 123（框四角 r≈189.7），时钟基线 204（为农历让位，与秒组 r≈184），天气图标下移 1px 至顶部 205 以避免与时钟框重叠；长闰月仍按单行省略。该修订改变了初版“农历/时钟锚点不变”的表述，所有其他 R1 几何/字体决策保持不变。

## Global Constraints

- 只在 UI 任务操作 LVGL；Today 仍为只读 APP：不创建任务、不直接网络/存储/管理中心、不写配置；1 Hz timer 与天气订阅生命周期保持。
- 所有可见文本/框（含占位 `--`、英文长标签、极端温度、关闭天气后的隐藏）必须在 466×466 圆屏与 r=190 内容安全圆内；允许长位置名/长农历/长状态按既有单行省略规则省略，但不得越界、截断关键数值或出现重叠/缺字。
- 测试先写失败用例并观察 RED，再实现到 GREEN；不得删除/放宽既有断言。新几何测试必须能在旧布局/旧标签/旧数值格式下失败（证明能捕获本次问题）。
- 临时自测/诊断代码只在工作树存在，验证后删除；最终干净固件重建、刷写、启动/重启确认并记录 sha256、镜像/factory 余量、DIRAM、对象数、栈/堆/PSRAM/flush；NVS/data 不整体擦除，临时改动的配置与 WiFi 凭据恢复，真实位置/IP/响应不落库。
- 完整回归目标：CTest **31/31**、ASan/UBSan **31/31**、Python **47**、`run_all.py` **5/5**、`git diff --check`；目标构建无 warning/error。
- 文档/追溯同步范围：`docs/apps/today/{UI设计,功能设计,验收与测试,README,配置规范}.md`、`docs/design/07-测试与验收规范.md`、`docs/design/traceability/today.csv`、`docs/design/01-系统架构与线程模型.md`（资源/对象数当前态）、根 `README.md`/`AGENTS.md`/`docs/CONTEXT_HANDOFF.md`/`docs/design/README.md`、本计划 Execution Results。

## File Structure

- `components/apps/today/private_include/today_layout.h`（新增）：屏幕/圆心/安全半径、所有行基线、列中心与宽度的纯常量宏；视图与 Python 几何测试共同引用。
- `components/apps/today/src/today_view.c`：引用新几何头；下半区锚点上移、底部列中心/宽度、分隔线移至 x=178/288 与 y=300/高 60；从模型读取 `humidity_label`/`wind_label` 并缓存更新；保留分隔线对象（对象数 42）。
- `components/apps/today/private_include/today_model.h` / `src/today_model.c`：`today_view_model_t` 新增 `char humidity_label[24]`、`char wind_label[24]`；湿度/风速数值去掉 `%` 与 `km/h`/`mph`，标签按语言+单位生成；`--` 与缺失/0 语义保持。
- `tests/host/test_today_model.c`：更新湿度/风速期望、占位/0/负数/英制/英文/关闭天气断言；新增标签与语言/单位矩阵断言。
- `components/apps/today/private_include/today_layout.h`（新增）
- `components/apps/today/fonts/today_value_34.c`（新增，生成产物；字体 8→9）、`components/apps/today/fonts/README.md`、`components/apps/today/CMakeLists.txt`、`scripts/tools/generate_today_assets.py`（SYMBOL_FONTS/KERNED_FONTS 增加 `today_value_34`，生成器重新生成全部字体；源 TTF 不提交）
- `scripts/tests/test_today_assets.py`：更新 FONT_SYMBOLS/SMALL_FONTS/KERNED_FONTS 对 `today_value_34` 的检查，并新增几何回归测试方法（解析 `today_layout.h` 与生成字体度量，验证宽度/安全圆/分隔线/不越屏/组合矩阵）；Python 46→47。
- `tests/host/test_app_shell_lifecycle.c`：新增重复 activate/deactivate + launcher/system page 循环资源断言。
- `tests/host/test_core_weather_service.c`（仅当现有重复订阅/取消循环覆盖不足时）：新增订阅/scope 循环回归。
- 临时设备文件（不提交，Task 3 使用后删除）：`main/today_selftest.c`（或等价）、`main/app_main.c`/`main/CMakeLists.txt` 接线、`components/apps/today/src/today_app.c` 合成输入/刷新计时诊断、`components/core_ui/target/ui_display_esp.c` framebuffer dump 诊断。
- 文档：Today 五份文档、07、today.csv、01、根 README/AGENTS/CONTEXT_HANDOFF/design README、本计划。

## Review Focus

- 极端数值与标签：`-100°C`、`100°C`、`-100°F`、`100°F`、湿度 `100`、风速 `500`、占位 `--`、`Humidity %`/`Wind km/h`/`Wind mph` 在 r=190 内不裁切、不省略、不越出圆屏；中心温度框宽 107（x=180..287）不贴/跨 x=178/288 分隔线；旧 `62%`/`9 km/h` 行为在文档/测试中同步。
- 语言/单位即时切换：`weather_units` 或 `language` 改变后标签与数值同步更新（不重启），英制风速标签为 `mph`，温度换算不变；缺失/0 值仍显示 `--`/真实 0。
- 布局回归组合：四样式 × 秒/农历 × 天气开关 × 五种状态 × 中英文/单位 的几何矩阵全部在安全圆；`minimal` 隐藏环/刻度、天气关闭隐藏天气块与三栏（对象仍不泄漏）；长位置名/长农历/长状态允许省略但框不越界。
- 生命周期：重复 Today 激活/停用/系统页返回 100 次后 timer/订阅/scope/view 全释放，对象数稳定 42、堆不持续下降、无 UAF；失败测试 APP 回退启动器且不残留作用域。
- 离线：临时清 WiFi 凭据后离线重启，Today 显示有效/缓存的本地时间、农历与天气状态，不阻塞启动、不 panic/WDT；恢复凭据后自动重连/天气刷新；不泄漏凭据；完整控制面/启动器依赖如实标为后续。
- 长跑：30 分钟配置/天气循环无 panic/WDT/泄漏趋势；刷新耗时/栈高水位/堆/PSRAM/flush 有记录；CPU/硬件功耗未测不得写成通过。
- 证据诚实与仓库卫生：临时自测/诊断/截图/日志/凭据/真实位置/IP 不入库；T-TODAY/T-INT 状态与 notes 与证据一致。

---

### Task 1: 安全圆布局修复与模型单位迁移

**Files:**
- Create: `components/apps/today/private_include/today_layout.h`
- Modify: `components/apps/today/src/today_view.c`
- Modify: `components/apps/today/private_include/today_model.h`
- Modify: `components/apps/today/src/today_model.c`
- Modify: `tests/host/test_today_model.c`
- Modify: `scripts/tests/test_today_assets.py`

**Interfaces:**
- `today_view_model_t` 末尾新增：
  ```c
  char humidity_label[24];
  char wind_label[24];
  ```
- 标签字符串（模型按 `language`/`units` 选择）：
  - zh metric: `湿度 %` / `风速 km/h`；zh imperial: `湿度 %` / `风速 mph`
  - en metric: `Humidity %` / `Wind km/h`；en imperial: `Humidity %` / `Wind mph`
- 数值字符串：湿度 `""`→`--` 或 `%u`（0..100）；风速 `""`→`--` 或四舍五入后的整数数字（无单位）；温度不变（`°C`/`°F`）。
- `today_layout.h` 常量（供视图/测试）：
  ```c
  #define TODAY_LAYOUT_SCREEN_SIZE 466
  #define TODAY_LAYOUT_CENTER_X 233
  #define TODAY_LAYOUT_CENTER_Y 233
  #define TODAY_LAYOUT_SAFE_RADIUS 190
  #define TODAY_LAYOUT_BASELINE_DATE 88
  #define TODAY_LAYOUT_BASELINE_LUNAR 123
  #define TODAY_LAYOUT_BASELINE_CLOCK 204
  #define TODAY_LAYOUT_BASELINE_CONDITION 232
  #define TODAY_LAYOUT_BASELINE_RANGE 272
  #define TODAY_LAYOUT_BASELINE_STATUS 296
  #define TODAY_LAYOUT_BASELINE_LABEL 317
  #define TODAY_LAYOUT_BASELINE_VALUE 354
  #define TODAY_LAYOUT_COL_LEFT 121
  #define TODAY_LAYOUT_COL_CENTER 233
  #define TODAY_LAYOUT_COL_RIGHT 346
  #define TODAY_LAYOUT_LABEL_WIDTH_LEFT 111
  #define TODAY_LAYOUT_LABEL_WIDTH_CENTER 100
  #define TODAY_LAYOUT_LABEL_WIDTH_RIGHT 104
  #define TODAY_LAYOUT_HUMIDITY_WIDTH 48
  #define TODAY_LAYOUT_TEMPERATURE_WIDTH 107
  #define TODAY_LAYOUT_WIND_WIDTH 46
  #define TODAY_LAYOUT_SEPARATOR_LEFT_X 178
  #define TODAY_LAYOUT_SEPARATOR_RIGHT_X 288
  #define TODAY_LAYOUT_SEPARATOR_Y 300
  #define TODAY_LAYOUT_SEPARATOR_HEIGHT 60
  #define TODAY_LAYOUT_DATE_WIDTH 180
  #define TODAY_LAYOUT_LUNAR_WIDTH 280
  #define TODAY_LAYOUT_LUNAR_WIDTH_EN 264
  #define TODAY_LAYOUT_CONDITION_MAX_WIDTH 300
  #define TODAY_LAYOUT_RANGE_WIDTH 300
  #define TODAY_LAYOUT_STATUS_WIDTH 320
  #define TODAY_LAYOUT_ICON_SIZE 44
  #define TODAY_LAYOUT_ICON_GAP 8
  ```

- [x] **Step 1: 写失败测试**
  - `tests/host/test_today_model.c`：更新现有湿度/风速期望（`62%`→`62`、`9 km/h`→`9`、`6 mph`→`6` 等），新增标签断言（zh/en × metric/imperial，`Humidity %`、`Wind mph` 等）；保留 0/缺失/`--`/关闭天气全部断言并补标签为空断言。
  - `scripts/tests/test_today_assets.py` 新增 `test_layout_safe_circle_and_extreme_text`：解析 `today_layout.h` 数值宏与生成字体 C（adv_w、cmap、kerning、line_height、base_line）计算文本宽度与框；断言：
    1. 底部标签/数值宽度能容纳上述极端字符串（zh/en × metric/imperial）；温度框（宽 107，x=180..287）与左侧标签/数值框不跨 x=178/288 分隔线；日期宽 180、中文农历宽 280（基线 123）与时钟基线 204 的四角均在 r=190 内，常见中文农历完整显示；
    2. 所有固定框（date/lunar/range/status/底部标签/数值/天气图标/条件行/时钟+秒）四角半径 ≤190、不超出 466×466；
    3. 对合法极端值文本（`100`、`500`、`-100°C`、`100°C`、`100°F` 等）不触发省略；长位置名/长农历/长状态允许省略但框仍安全；
    4. 保留 2 个分隔线对象（x=178/288、y=300–359），文本与标签框均不跨越/贴住分隔线；对象数 42 由设备日志验证。
- [x] **Step 2: RED**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && python3 -m unittest scripts.tests.test_today_assets`
  Expected: 新模型标签/数值断言失败；旧 `today_view.c`/缺少 `today_layout.h` 使几何测试失败（文件/常量/断言缺失）。
- [x] **Step 3: 实现**
  按 Interfaces 新增 `today_layout.h`、模型标签字段与计算；用 `python3 scripts/tools/generate_today_assets.py --noto-font /tmp/NotoSansSC-var.ttf` 生成含 `today_value_34` 的 9 个字体并更新生成头/README/CMake；`today_view.c` 改用共享常量、按模型更新标签、设置新锚点/宽度/中心/分隔线位置、温度值改用 `today_value_34`；保持所有既有字体/图标/状态隐藏逻辑。Base/对象数：`today_view_create` 后对象数保持 42（分隔线保留）。
- [x] **Step 4: GREEN**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && python3 -m unittest discover -s scripts/tests`
  Expected: CTest **31/31**、Python **47**；ASan/UBSan **31/31**。
- [x] **Step 5: Commit**
  `git commit -m "fix: keep Today metrics inside the safe circle"`（实现/测试提交；文档在 Task 4 同步，若需同步中间 UI 设计可在本任务一并提交）。

---

### Task 2: 主机生命周期重复回归

**Files:**
- Modify: `tests/host/test_app_shell_lifecycle.c`
- Modify: `tests/host/test_core_weather_service.c`（仅补足缺口）

**Interfaces:** 使用现有 `app_shell_activate/show_launcher/show_system_page`、fake UI/weather port 与 `app_weather_subscribe/unsubscribe`，不新增公共 API。

- [x] **Step 1: 写/扩展测试**
  在 `test_app_shell_lifecycle.c` 增加 `test_repeated_activation_cycles`：循环至少 50 次 `show_launcher → activate("alpha") → show_system_page → activate("alpha") → activate("beta")`，断言每次切换后 active/state/foreground 正确、root_create_count == root_destroy_count、scope 全部销毁、无挂起 UI 投递、`nomi.apps-state` generation 只在成功激活新 current 时递增；失败路径再循环若干次。在 `test_core_weather_service.c` 若现有测试未循环，增加 50 次 scope 订阅/取消/销毁循环，断言节点回收、无回调泄漏（ASan/UBSan 验证）。
- [x] **Step 2: 基线运行**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: 现有行为应通过循环回归；若失败按实际缺陷先写 RED 再修复，不修改断言放宽。
- [x] **Step 3: Commit**
  `git commit -m "test: cover repeated Today app shell lifecycles"`

---

### Task 3: 设备验证（临时自测；不提交临时代码）

**Files:** 仅本机临时修改（验证后全部删除/还原，不提交）：`main/today_selftest.c`、`main/app_main.c`、`main/CMakeLists.txt`、`components/apps/today/src/today_app.c`（临时合成输入/刷新计时）、`components/core_ui/target/ui_display_esp.c`（临时 framebuffer dump）；日志/图片/临时闪存 dump 仅 `/tmp`。

**步骤：**

- [x] **Step 1: 视觉矩阵临时固件**
  构建并刷入临时固件（ESP32-S3 `/dev/cu.usbmodem1101`，NVS/data 不整体擦除）。临时自测：对 Today 注入合成输入并循环截图：
  - 四样式（classic/minimal/sunset/mint）正常页各 1 张；
  - classic 下五种状态（正常/离线或过期保留数据/定位失败或不可用/时间未同步/天气关闭）各 1 张；
  - classic 下秒关闭、农历关闭各 1 张；
  - 极端文本页：zh/en × metric/imperial 含 `100` 湿度、`-100°C`/`100°F`、`500` 风速、长农历、长位置名/长状态各 1 张。
  用临时 framebuffer dump 写 `/data` 临时文件，host `read_flash` 取回并在 `/tmp/today-acceptance-visual/` 生成 PNG；检查无越界/裁切/省略异常/缺字，记录图片路径与结果；临时文件删除、干净重建。
  Expected: 所有矩阵页内容在安全圆与 466 圆屏内；`objects=42`；无 panic/WDT/错误。给用户展示图片，记录用户视觉确认（未确认则 T-TODAY-08/15 保持 planned 待确认）。
- [x] **Step 2: 生命周期/离线临时固件**
  使用临时自测任务（UI 任务路径）：循环 `show_launcher → activate("today")` 至少 100 次，记录每次 activate/deactivate、对象数、heap/PSRAM/栈、无 WDT/panic；临时注册一个 `activate` 必然失败的测试 APP 验证回退启动器/清理；日志确认订阅/定时器释放。
  离线矩阵：临时清除 WiFi 凭据→重启→等待离线稳定→记录 Today 使用 RTC 时间/农历与天气缓存（可用/过期/状态）且不阻塞、无 panic/WDT→恢复本地测试 WiFi 凭据→确认重连与天气恢复。凭据不打印/不提交，NVS/data 不整体擦除。
  Expected: 所有循环与离线步骤通过并记录日志；若失败回到对应 Task 先写/改测试再修复。
- [x] **Step 3: 长跑临时固件**
  临时自测任务运行至少 30 分钟：每 30 s 通过 `core_config_core_patch` 切换 Today 样式/秒/农历/语言/单位/天气开关并触发 `core_weather_request_refresh()`；每 30 s 记录 `ui stats`（stack_hwm/heap_free/psram_free/flushes）、对象数、临时 `today_refresh` 耗时（平均/最大，含 model+view，不含 LVGL flush）与最后天气状态。Expected: 无 panic/WDT/错误、无持续堆下降/对象增长；记录起止与趋势；CPU/硬件功耗未测如实标注。
- [x] **Step 4: 清理、干净固件与证据**
  删除全部临时自测/诊断代码并还原临时修改（`git status` 仅应有 Task 1/2 已提交内容）；重建并刷入干净固件；启动/重启各抓日志：`objects=42`、`nomi.app.today: activate`/`deactivate` 正常、`shell ready active=today (restored current)`、`SNTP sync ok`、无 panic/WDT/错误（仅既有 CO5300 警告）；记录最终固件 sha256、镜像/factory 余量、DIRAM、`ui stack_hwm`、heap/PSRAM、flushes、weather 栈高水位；用户确认默认页面。临时自测源码、诊断、日志与真实位置/IP/响应不入库。

---

### Task 4: 文档/追溯、全量验证、fresh 评审与合并

**Files:**
- Modify: `docs/apps/today/{UI设计,功能设计,验收与测试,README,配置规范}.md`
- Modify: `docs/design/07-测试与验收规范.md`、`docs/design/01-系统架构与线程模型.md`、`docs/design/traceability/today.csv`、`docs/design/traceability/README.md`（如需要）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、`docs/design/README.md`
- Modify: 本计划（Tasks checkboxes、Execution Results、Review、合并/CI）

**内容要求：**
- UI设计 §2.1/§9：更新下半区/底部三栏几何（condition 232、range 272、status 296、labels 317、values 354；列中心 121/233/346；标签宽 111/100/104；数值宽 48/107/46；日期宽 180、中文农历宽 280/基线 123、时钟基线 204；分竖线保留于 x=178/288、y=300–359）、新增 34px 温度字体（字体 8→9）、单位迁入标签、对象数保持 42；删除“极端文本超出 r=190 待调整”的当前态措辞并给出几何回归/截图矩阵证据。
- 功能设计：T-FN-11/13/14 相关显示格式更新（数值无单位、标签带单位；占位 `--`；0 合法值；英制 mph）；实现/验证状态更新。
- 验收与测试 / today.csv / 07：按 Task 3 证据更新 T-TODAY-08/11/12/13/15 状态与 notes；未通过的保持 `planned`/部分并列出缺口；明确 T-TODAY-09/10 依赖下一任务；记录最终固件哈希/资源/对象数/日志路径（日志不提交）。
- 资源/对象数当前态保持 42（字体 8→9，记录新字体资源/PSRAM 影响；旧值标为历史记录）。
- 验证：CTest **31/31**、ASan/UBSan **31/31**、Python **47**、`run_all.py --base <基线> --head HEAD` **5/5**、`check_links.py`/`check_traceability.py`、`git diff --check`、目标构建无 warning/error；扫描临时自测/诊断/凭据/真实 IP/位置/构建产物不入库；fresh whole-branch review（Critical/Important 修复回归）；ff-only 合并 `main`，`main` 复跑并推送；轮询 CI（`design-guards` 成功；已知 `host-tests` 失败按用户指示不调查）。
- 提交建议：`fix: keep Today metrics inside the safe circle`（Task 1）、`test: cover repeated Today app shell lifecycles`（Task 2）、`docs: record Today acceptance closure`（Task 4），评审修复与合并/CI 记录按仓库惯例追加。

> **Task 4 执行状态（2027-01-01）**：文档/追溯/设计同步、全量验证、fresh review 与合并/CI 收尾均已完成；评审结果与合并/CI 见下。

---

## Execution Results（2027-01-01）

- **基线/提交**：基线 `ede5623`（计划确认，`main`）；工作分支 `today-acceptance`。Task 1 `736ce64`（安全圆布局、单位标签、34px 温度字体、Python 几何回归）；Task 1 R2 `badb3c8`（保留常见中文农历完整：农历宽 280/基线 123、时钟基线 204、天气图标下移 1px）；Task 2 `20fefd5`（重复生命周期/订阅回归）。Task 4 文档/收尾提交与合并/CI 记录见文末与 Git 历史。
- **主机/门禁/目标构建**：CTest **31/31**、ASan/UBSan **31/31**、Python **47**、`run_all.py --base ede5623 --head HEAD` **5/5**、`check_links.py`/`check_traceability.py`、`git diff --check` 通过；`test_today_model` 8 函数（含语言/单位标签矩阵）、`test_app_shell_lifecycle` 新增重复循环、`test_core_weather_service` 新增订阅/scope 循环、`test_today_assets` 新增 9 字体 + `today_layout.h` 安全圆/极端值/分隔线回归；目标 `idf.py -B build/target build` 无 warning/error（sdkconfig 从 `sdkconfig.defaults` 重新生成，`CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y`）。各任务先 RED 后 GREEN（Task 1 模型测试因字段缺失编译失败、Python 因缺字体/布局头失败；Task 2 现有行为回归先修正测试对共享 `g_ctx` 的错误断言）。
- **Rulings**：R1（实测 LVGL 逐字形宽度 `Humidity %`=111、34px `-100°C`=107，调整 `BASELINE_LABEL=317`、`COL_LEFT=121`、`LABEL_WIDTH_LEFT=111`、`TEMPERATURE_WIDTH=107`，温度框 x=180..287、与 x=178/288 分隔线各留 1px）；R2（实测算上 `农历` 前缀后常见中文农历 270px、长闰月 290px，保留农历宽 280/基线 123、时钟基线 204、天气图标下移 1px，常见农历完整、长闰月单行省略，所有固定框仍在 r=190 内）。两项均更新了计划、几何回归与文档；用户视觉确认基于 R1/R2 结果。
- **设备视觉**：临时未提交固件（ESP32-S3 `/dev/cu.usbmodem101`，NVS/data 未整体擦除）注入合成输入，输出 16 张 466×466 真机矩阵（四样式、离线/过期/定位失败/不可用/时间未同步/天气关闭、秒/农历显隐、zh/en × metric/imperial 极端值与长闰月/长位置/长状态），仅本机 `/tmp/today-acceptance-visual/`，不提交。每张 `objects=42`，分隔线保留、单位在标签、数值不省略、常见农历完整；**用户 2027-01-01 明确“确认视觉验收”**。截图取回仅用 `/tmp` 脚本（单簇 F000..F106.BIN + WL 映射），临时文件/键清理。
- **生命周期/离线**：设备 100 次 `show_launcher → activate("today")` + 10 次临时注册的必失败 APP 回退均通过，`objects=42`、ui stack_hwm 1080–1152、heap/PSRAM 平稳、无 panic；失败 APP 回退启动器并清理（待测 APP 仅临时代码，已删除）。清 WiFi 凭据前仅记录长度；临时凭据备份写入本机 NVS 临时键（`off_ssid`/`off_pass`/`off_flag`，不打印不入库，恢复成功后擦除）；重启后 `wifi started configured=0`、`time_valid=1`/农历有效/天气缓存可用、Today 模型 status=`离线 · 更新于 12:18`、不阻塞；恢复凭据后 GOT_IP/SNTP/天气恢复，`OFFLINE_DONE restored=1`。初次尝试误用 `RTC_DATA_ATTR`（重启被初始化），已从本机备份恢复凭据并改用临时 NVS 备份；最终路径成功，NVS/data 未整体擦除。
- **长跑**：临时固件 60 步/30 分钟（`LONGRUN_DONE steps=60 elapsed_ms=1800004 restored=1`），每 30 s 切换样式/秒/农历/语言/单位/天气开关并触发 `core_weather_request_refresh()`；结束时恢复原配置（app/core rc=0）。`objects=42` 始终；临时自测 UI 栈高水位 152–344（启动 408）；heap 6,190,768–6,213,288；psram 6,159,364；flushes 43→989；`today_refresh` n=1963 avg 722 us max 7638 us；最终运行 WDT/panic/ERROR=0。CPU/硬件功耗与准确帧时间未测，`T-TODAY-13` 保持 planned/部分。**诚实备注**：一次提前中止的预备运行在慢速启动天气抓取时出现一次 `weather` 任务 TWDT 日志（随后恢复）；当时临时日志代码把 UI 栈高水位压到 88 字节，已改为静态缓冲/不内联并重跑；最终运行无 WDT/panic，慢网络 TWDT 余量仍需后续现场验证，本次未修改天气产品代码。
- **清理与最终干净固件**：删除全部临时自测/诊断/凭据头（`today_selftest*`）并还原 7 个临时修改文件后，`git status` 仅文档/计划；删除临时 `build/target`/`sdkconfig`，从 `sdkconfig.defaults` 重新 set-target/build，刷入干净固件。sha256 `f688b05fdebb00edd337aade94e6996e261ab390d23ca9a34f391bceae2d5861`、镜像 **1,819,200 字节 / `0x1bc240`**（factory 余量 71%，`0x443dc0`）、DIRAM **261185/341760（76.42%）**；`objects=42`、UI 栈高水位 1304（完整启动）/1220（后续统计）、`heap_free=6,212,412–6,216,884`、`psram_free=6,160,892`、启动 `flushes=6`（38 s 36）、`weather` 栈高水位 3224–3496；app registry count=1、`shell ready active=today (restored current)`、`SNTP sync ok`、WiFi configured=1；启动/重启无 panic/WDT/错误；NVS/data 未整体擦除。**用户 2027-01-01 确认干净固件默认页面正常。** 最终设备日志仅 `/tmp/nomi-today-acceptance-clean-*.log`，临时 NVS 键/数据文件已清除；真实位置/IP/响应/凭据不入库。
- **状态与后续**：`T-TODAY-08/12/15` 已 implemented；`T-TODAY-09/10` 保持 planned（启动器/系统页面、控制面/管理中心为下一任务）；`T-TODAY-11` 保持 planned/部分（离线重启/恢复路径已验证，控制面/启动器与完整离线矩阵未做）；`T-TODAY-13` 保持 planned/部分（长跑已验证，CPU/硬件功耗未测）。`T-INT-UI-01` 仍 planned/部分；不声称 Phase 1 或产品固件验收完成。

- **Fresh review（2027-01-01）**：独立只读 reviewer（`reviewer-today`）审阅 `ede5623..454d031`（含计划/规格/Review Focus/R1/R2 台账）；结论 **With fixes — 0 Critical / 1 Important / 4 Minor**，并独立复跑 host CTest 31/31、ASan/UBSan 31/31、Python 47、`run_all.py --base ede5623 --head HEAD` 5/5、`git diff --check` 通过。**Important（已修复）**：提交文档在评审实际发生前声称“完成 fresh review”，且计划/07 没有评审结果 → 本记录 + 07 §4 评审段 + `AGENTS.md`/`README.md`/`docs/CONTEXT_HANDOFF.md` 计划条目改为真实评审结论与状态；仅文档修复，随后复跑门禁。**Minor（deferred，未在本轮修复）**：①部分历史段落仍写 Python 46/7 函数/旧 `0%`/`0 km/h` 文案及两处标题日期；②未量化 `today_value_34.c` 的源/链接资源影响，且 `today_value_40.c` 仍在 CMake SRCS 但当前不引用；③几何回归只查框角/分隔线，不检查状态行与三栏标签框的 3px 垂直重叠/文字 ink；④“当前/Now”标签仍由 view 设置，湿度和风速标签由 model 设置，标签所有权分裂。Minor 已记入台账。

- **合并与 CI（2027-01-01）**：`today-acceptance` 以 ff-only 合并到 `main`（`ede5623..70795f4`）并推送；`main` 复跑 CTest **31/31**、ASan/UBSan **31/31**、Python **47**、`run_all.py --base ede5623 --head HEAD` **5/5**、`git diff --check` 通过；`main` 目标增量构建无 warning/error，镜像 `0x1bc240`（1,819,200 字节）/factory 余量 71%/DIRAM 261185/341760（76.42%）（与工作树干净固件尺寸/DIRAM 一致；设备已刷入的工作树干净构建 sha256 为 `f688b05fdebb00edd337aade94e6996e261ab390d23ca9a34f391bceae2d5861`）。CI：`main` `70795f4` 的 `design-guards` run `53092397022` **success**，`host-tests` run `53092397058` 为既有已知 **failure**，按用户此前指示未调查，不写成通过。最终 docs 收尾提交及 CI 轮询结果见最终报告/Git 历史。

## Verification Notes

- Task 1 先写失败测试并观察 RED（旧标签/数值/常量/缺少几何头），再实现到 GREEN；几何测试使用生成字体真实度量，不靠目测代替。
- Task 3 的临时自测、诊断、截图、日志与凭据不入库、不提交；离线测试必须恢复 WiFi 凭据，NVS/data 不整体擦除；真实自动位置/IP/响应不打印入库。
- 视觉状态必须给用户展示并记录确认；未确认时 T-TODAY-08/15 不写成通过。
- 控制面/启动器不在本计划；T-TODAY-09/10/11 剩余依赖与 T-TODAY-13 的 CPU/功耗缺口如实保留。
