# core_ui 作用域/队列与 App Shell UI 投递主机层（3b） Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），已按 `executing-plans` 本地内联完成 Task 1–4 实现与主机/目标回归（2026-12-31）；fresh whole-branch 评审结论 **With fixes — 0 Critical / 1 Important**，Important（作用域句柄 ABA）已修复并回归（提交 `767f09e`）；合并/推送与远端 CI 状态见最终报告与账本。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 在 3a 生命周期主机层之上交付 `core_ui` 的激活作用域队列与 UI 任务身份基础：有界 32 项的非阻塞跨任务投递、按 UI 任务串行执行、销毁丢弃/拒绝后续投递；让 App SDK 提供 `app_post_ui`，让 App Shell 在 activate 前创建作用域、deactivate 后销毁作用域，并把 `on_config` 通过作用域投递到 UI 任务（支持队列满 pending 重试与合并）；全部用主机测试验证。

**Architecture:** 新增 `components/core_ui`（公开 `nomi/ui.h`、内部作用域处理/端口接口、`src/ui_scope.c` 与目标 FreeRTOS 端口）；`app_sdk` 的 `app_ctx_t` 私有地持有当前激活作用域并提供 `app_post_ui`；`app_shell` 管理作用域生命周期与 `on_config` 的 UI 派发；`core_ui` 不依赖 LVGL 的类型/驱动（本计划无 `core_ui_screen_info`/字体/颜色/控件/LVGL 初始化）；真实 UI 任务/LVGL/显示输入留到后续计划。

**Tech Stack:** C11、CMake ≥3.20、CTest、pthread（仅主机测试端口/并发测试）、现有 `core_common`/`core_config`/`core_storage`/`app_sdk`/`app_shell` 主机层、FreeRTOS（仅目标端口编译）、ESP-IDF 6.0.2（仅目标编译回归，不刷写设备）。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §2.1（API-08..11）、[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §3.1/§4/§7、[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §5.2/§5.4（ARC-11..15/18）、[07-测试与验收规范](../../design/07-测试与验收规范.md) §3（T-UNIT-UI-01）、§4（T-COMP-SCOPE-01 的主机前置部分）。

## Scope and Decisions

- 本计划是 Step 3（共享 UI kit 与平台输入/线程）的**第一个可验证切片（3b）**，只做线程/作用域/UI 投递基础；对应 03 §2.1 API-08/09 与 App SDK `app_post_ui`，并把 3a App Shell 的 `on_config` 派发迁到 UI 作用域。
- **交付**：
  - `core_ui_scope_create/destroy/post`：队列深度 32、非阻塞、满队列 `ESP_ERR_NOMI_QUEUE_FULL`、作用域已销毁/未就绪 `ESP_ERR_NOMI_NOT_READY`、无效参数 `ESP_ERR_NOMI_VALIDATION`、UI 任务串行 FIFO 执行；销毁丢弃待处理回调并阻止后续投递（不释放用户 `arg`）。
  - UI 任务身份 `core_ui_is_ui_task()` 与内部执行入口 `core_ui_scope_process(scope)`（仅 UI 任务）；内部端口接口（锁/解锁、是否 UI 任务、绑定 UI 任务）。
  - `app_ctx_t` 私有持有 `core_ui_scope_t *scope`；`app_post_ui(ctx, fn, arg)` 校验 `ctx/scope/fn` 后转发 `core_ui_scope_post`。
  - App Shell 作用域生命周期：ACTIVATING 前创建、ACTIVE 期间使用、DEACTIVATING 返回后销毁；激活失败清理也销毁；打开启动器/系统页面同样先 deactivate 再销毁；重新激活创建新作用域；`app_shell_active` 等旧 API 保持。
  - `core_config` listener 的 `on_config` 投递：始终经当前活动作用域排队到 UI 任务（不再在 listener 调用者上下文直接执行 APP 回调）；同一 APP 多次配置更新合并（pending/queued 标志），队列满保留 pending，`app_shell_process_ui()` 在 UI 任务重试投递并处理队列；非激活 APP、核心 patch、空/失败 patch 不回调（沿用 3a 语义并测试）。
  - 主机测试通过可注入端口模拟 UI 任务/非 UI 任务与真实互斥；目标构建编译 `core_ui` 的 FreeRTOS 端口与 `app_sdk` 的 `nomi/ui.h` 依赖（尚未接入目标 UI 任务/LVGL）。
- **不包含（后续计划）**：
  - LVGL、显示/触摸驱动、`core_ui_screen_info`、主题/字体/颜色、共享控件/UI Kit、`app_ctx_root`（`lv_obj_t *` 需要 LVGL 目标层）、`core_ui` 初始化/真实 UI 任务循环、目标 App Shell 接线、`main/app_registry.c`、任何产品 APP（Today 等）。
  - 动作 `action_work`/超时/重试、控制面、管理中心、天气/时间/网络；`core_log` 日志与 FreeRTOS 完整并发压力/设备验证。
  - 不修改既有 3a 测试断言的语义；3a 的 App Shell 测试调整为由 UI 测试循环 `app_shell_process_ui()` 触发 `on_config`（验证同样的回调次数/状态/过滤条件，不放宽断言）。
- **并发与生命周期口径**：
  - `core_ui_scope_post` 可在任意任务调用；只入队不执行回调，队列满立即返回 `QUEUE_FULL`；不复制 `arg`。
  - `core_ui_scope_process` 只允许 UI 任务调用（非 UI 任务返回 `ESP_ERR_NOMI_VALIDATION`/`NOT_READY`，由测试固定）；每次按 FIFO 处理当前队列（含回调重入投递的后续项），回调调用期间不持有队列锁；`core_ui_scope_destroy` 在 UI 任务调用，清空队列并释放作用域，之后 `post` 返回 `NOT_READY`；不调用被丢弃的回调。
  - App Shell 的 `on_config` 回调只在活动 APP 的当前作用域内执行；销毁后的排队回调必须被丢弃，不得访问已释放/非活动 APP。App Shell 的 `app_shell_process_ui()` 为内部 UI 任务入口：先重试 pending `on_config`（单次合并），再处理当前作用域队列；仅在 UI 任务/测试模拟 UI 上下文调用。
  - 主机端口锁定使用 pthread mutex（仅测试端口）；目标端口使用 FreeRTOS 临界区/任务句柄，`core_ui_port_bind_ui_task()` 由后续真实 UI 初始化调用；未绑定时 `core_ui_is_ui_task()` 返回 false。
- **依赖/私有头边界**：`app_sdk.h` 公开转出 `nomi/ui.h` 并新增 `app_post_ui`；`app_ctx_internal.h` 的 scope 字段不公开。`app_shell` 通过显式 include 使用 `core_ui` 内部处理/端口头与 `core_config` 内部头（目标接入时须 PRIVATE include，尚未接线）；这些内部头不进入任何公开 `INCLUDE_DIRS`、不暴露给 APP。`core_ui` 公开头不依赖 LVGL。
- 测试基准：当前主机 CTest 16/16、ASan/UBSan 16/16、Python 43、门禁 5/5、目标构建成功（0x41100）。完成后更新 01/02/03/05/07/追溯表/CONTEXT/README/AGENTS/计划头部；不修改既有断言/假后端语义。

## Review Focus

1. **作用域队列**(API-08/09) — 32 深度边界、FIFO、非阻塞、满队列、销毁后拒绝、丢弃不执行、回调重入、锁不跨回调、无内存泄漏/UAF/死锁。
2. **线程/任务边界** — `core_ui_is_ui_task`/`core_ui_scope_process` 非 UI 任务拒绝；App Shell `activate/deactivate/on_config/作用域创建销毁` 的顺序与状态；激活失败仍销毁作用域。
3. **on_config 合并/重试** — 非 UI/UI 调用都经作用域，队列满 pending 不丢失最终通知，多次连续 patch 合并，非激活 APP/核心/失败/空 patch 不回调，销毁丢弃。
4. **App SDK 契约** — `app_post_ui` 参数校验与 `ctx->scope` 生命周期；scope 销毁后投递返回 `NOT_READY`；不暴露内部头。
5. **构建/测试** — 主机 CTest/ASan、Python、门禁、目标编译全通过；目标不接线/不刷写；无 APP id 特判；文档如实标明无 LVGL/目标 UI 验证。

---

### Task 1: `components/core_ui` 作用域/队列、端口与主机测试

**Files:**
- Create: `components/core_ui/CMakeLists.txt`
- Create: `components/core_ui/include/nomi/ui.h`
- Create: `components/core_ui/private_include/nomi/ui_internal.h`
- Create: `components/core_ui/private_include/nomi/ui_port.h`
- Create: `components/core_ui/src/ui_scope.c`
- Create: `components/core_ui/target/ui_port_esp.c`
- Create: `tests/host/test_core_ui_scope.c`
- Create: `tests/host/fake_ui_port.c`、`tests/host/fake_ui_port.h`
- Modify: `tests/host/CMakeLists.txt`（include 路径、`find_package(Threads)`、新测试目标）

**Interfaces:**
- `nomi/ui.h`（公开，当前无 LVGL 类型）：
  ```c
  typedef struct core_ui_scope core_ui_scope_t;
  typedef void (*core_ui_cb_t)(void *arg);
  bool core_ui_is_ui_task(void);
  core_ui_scope_t *core_ui_scope_create(void);
  void core_ui_scope_destroy(core_ui_scope_t *scope);
  esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg);
  ```
- `nomi/ui_port.h`（内部端口，仅 core_ui/host 测试/目标端口）：
  ```c
  void core_ui_port_lock(void);
  void core_ui_port_unlock(void);
  bool core_ui_port_is_ui_task(void);
  void core_ui_port_bind_ui_task(void);
  ```
- `nomi/ui_internal.h`（内部）：
  ```c
  #define CORE_UI_SCOPE_QUEUE_DEPTH 32u
  esp_err_t core_ui_scope_process(core_ui_scope_t *scope);
  ```
- `ui_scope.c`：作用域结构包含固定 32 项 `{cb,arg}` 队列、头尾/计数、`destroyed` 标志；分配失败返回 NULL；`post` 参数 NULL→`VALIDATION`，`destroyed`→`NOT_READY`，满→`QUEUE_FULL`，入队成功 `OK`；`process` 非 UI 任务返回 `ESP_ERR_NOMI_NOT_READY`/`VALIDATION`（测试固定），FIFO 取出并解锁后调用回调，回调中可重入 `post`；`destroy` 锁定后清空队列/置 destroyed、解锁后释放，不调用回调（设计约定必须在 UI 任务调用）。
- 目标端口 `target/ui_port_esp.c`：FreeRTOS 临界区实现 lock/unlock，`TaskHandle_t` 保存 UI 任务句柄，`bind_ui_task` 当前任务写入，`is_ui_task` 比较 `xTaskGetCurrentTaskHandle()`；不依赖 LVGL。
- `fake_ui_port.c`: pthread mutex、可控 `is_ui_task`（由测试设置）、`fake_ui_port_reset/set_ui_task`（测试头声明）；`CMakeLists` 目标链接 `Threads::Threads`。
- `CMakeLists.txt`：目标 `SRCS src/ui_scope.c target/ui_port_esp.c`、`INCLUDE_DIRS include`、`PRIV_INCLUDE_DIRS private_include`、`REQUIRES core_common`；主机测试只编译 `src/ui_scope.c` + `fake_ui_port.c`，不编译目标端口。

**Steps:**
- [ ] 写 `test_core_ui_scope.c`（RED）：create/post/process FIFO、32 项满队列与第 32/33 项边界、NULL/回调 NULL/销毁后 `NOT_READY`、非 UI 任务 process 拒绝、销毁丢弃队列且不执行回调、回调重入 post 的顺序、pthread 多线程并发 post 后由 UI 任务 drain 的数量/FIFO/无崩溃（ASan/UBSan）；先运行观察缺少 `core_ui` 实现的失败。
- [ ] 实现 `ui.h`/`ui_internal.h`/`ui_port.h`/`ui_scope.c`、目标端口与 fake 端口；加入主机目标与既有主机目标所需 include 路径；测试 GREEN；跑 CTest 与 ASan/UBSan。
- [ ] 目标编译验证（`idf.py -B build/target build`）确认 FreeRTOS 端口与 `core_ui` 组件编译通过（不接线、不刷写）。

**Commit:** `feat: add core ui activation scope queue`

---

### Task 2: App SDK `app_post_ui`、上下文作用域与主机测试

**Files:**
- Modify: `components/app_sdk/include/app_sdk.h`
- Modify: `components/app_sdk/private_include/nomi/app_ctx_internal.h`
- Modify: `components/app_sdk/src/app_sdk.c`
- Modify: `components/app_sdk/CMakeLists.txt`（`REQUIRES` 增加 `core_ui`）
- Modify: `tests/host/test_app_sdk.c`、`tests/host/CMakeLists.txt`（链接 `core_ui/src/ui_scope.c`、`fake_ui_port.c`）

**Interfaces:**
- `app_sdk.h` 增加 `#include "nomi/ui.h"` 与：
  ```c
  typedef core_ui_cb_t app_ui_fn_t;
  esp_err_t app_post_ui(app_ctx_t *ctx, app_ui_fn_t fn, void *arg);
  ```
  （`app_ctx_root` 仍待 LVGL 目标层，本计划不声明；02 §2 目标形态不变。）
- `app_ctx_internal.h`：
  ```c
  struct app_ctx {
      const char *app_id;
      core_ui_scope_t *scope;
  };
  ```
  scope 字段仅 Shell/app_sdk 私有可见。
- `app_sdk.c`：`app_post_ui` 校验 `ctx != NULL`、`ctx->scope != NULL`、`fn != NULL`（否则 `VALIDATION`），转发 `core_ui_scope_post(ctx->scope, fn, arg)`；不执行回调。`app_ctx_t` 其他封装保持。

**Steps:**
- [ ] 更新 `test_app_sdk.c`（RED）：无 scope/空 fn/空 ctx 的 `app_post_ui` 返回 `VALIDATION`；有 scope 时 posting 后由假 UI 任务 `core_ui_scope_process` 按 FIFO 执行且 `arg` 原样传递；销毁 scope 后 `app_post_ui` 返回 `NOT_READY`；回调内重入 posting 顺序正确。运行观察缺少实现失败。
- [ ] 实现头文件/内部字段/转发与 CMake；测试 GREEN；更新已有 `app_sdk` 测试初始化（使用 fake UI port / scope）不破坏原断言。
- [ ] CTest/ASan/UBSan 通过。

**Commit:** `feat: add app_post_ui scope bridge`

---

### Task 3: App Shell 作用域生命周期与 UI 任务 `on_config` 派发

**Files:**
- Modify: `main/app_shell/include/nomi/app_shell.h`（增加内部 `app_shell_process_ui`）
- Modify: `main/app_shell/src/app_shell.c`
- Modify: `tests/host/test_app_shell_lifecycle.c`、`tests/host/test_app_shell_state.c`（链接 `core_ui` + fake port、模拟 UI 任务处理）
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- `app_shell.h` 内部新增：
  ```c
  esp_err_t app_shell_process_ui(void); /* 仅 UI 任务；重试 pending on_config 并处理当前作用域队列 */
  ```
- App Shell 作用域生命周期：
  - `app_shell_activate`：在进入 ACTIVATING 前创建新作用域并放入 `g_ctx.scope`（创建失败返回 `NO_MEM`，状态保持原样/回启动器，按测试固定）；`deactivate` 后销毁旧作用域（成功/失败清理路径均销毁）；只有 ACTIVE 时保留有效作用域；重复激活已 ACTIVE 不重建；切换先销毁旧作用域再创建新作用域。
  - `show_launcher`/`show_system_page`/`configure` 停用后销毁作用域；销毁后旧作用域的排队回调不执行；重新激活创建新作用域；`app_ctx_t` 的 `app_id/scope` 只在当前激活有效。
  - `core_config` listener：成功非空 APP patch 且目标 APP 当前 ACTIVE/on_config 非 NULL 时，设置/合并一个待通知状态；若已在 UI 任务且可处理则排队/处理，否则通过当前作用域 `core_ui_scope_post` 投递；队列满设置 pending 标志；`app_shell_process_ui()` 在 UI 任务重试 pending（一次合并）并调用 `core_ui_scope_process`；回调内校验仍 ACTIVE 且属于当前作用域后再调用 `on_config(&g_ctx)`；非激活/核心 patch/空 patch/失败 patch 不通知；on_config NULL 跳过。销毁作用域时清 pending/queued 状态，旧排队回调丢弃。
  - App Shell 现有状态机/current/enabled/order/回退语义保持；3a 测试中原本直接触发的 `on_config` 断言改为在 `app_shell_process_ui()` 后断言，断言语义不变，另新增非 UI 任务投递/队列满 pending/销毁丢弃测试。
- 端口/测试：`tests/host` 各 App Shell 测试在 setup 中设置 fake UI task，并在需要时调用 `app_shell_process_ui()`；`test_app_shell_lifecycle` 增加作用域销毁后 `app_post_ui` 返回 `NOT_READY`、配置更新合并、旧 scope 回调不执行断言；`test_app_shell_state` 增加重启/切换后新 scope 正常、排序不触发 scope 回调断言。

**Steps:**
- [ ] 更新 `test_app_shell_lifecycle.c`/`test_app_shell_state.c` 与新增断言（RED）：先确认在实现 scope 前失败/缺少行为（可按测试编译/断言失败观察），再实现 `app_shell.c` 作用域创建/销毁、on_config pending/排队、`app_shell_process_ui`。
- [ ] 保持 3a 的 current/enabled/order/回退断言全部通过（仅将 on_config 触发改为 UI 队列处理后），新增非 UI 投递、队列满 pending 重试、销毁丢弃、scope 生命周期顺序断言。
- [ ] CTest/ASan/UBSan 通过；不引入 LVGL/产品 APP id 特判。

**Commit:** `feat: bind app shell activation scopes and UI config dispatch`

---

### Task 4: 文档/追溯同步、完整回归与评审

**Files:**
- Modify: `docs/design/01-系统架构与线程模型.md`（ARC-01/05 的 app_shell/core_ui 内部头边界、3b 现状/未实现 LVGL/目标 UI）
- Modify: `docs/design/02-App框架与SDK规范.md`（§3.1 `app_post_ui` 当前实现、scope 生命周期、on_config UI 投递/合并；`app_ctx_root`/天气仍待后续）
- Modify: `docs/design/03-Core服务接口规范.md` §2.1（API-08/09/10/11 实现状态：scope 队列/端口/处理入口；主题/字体/颜色/控件/显示未实现）
- Modify: `docs/design/07-测试与验收规范.md`（新增/更新 `T-UNIT-UI-01` 主机覆盖、T-COMP-SCOPE-01 目标待后续；更新 CTest/函数计数与限制）
- Modify: `docs/design/traceability/`（更新 apps.csv 或新增 ui.csv；不要虚增 LVGL/目标 UI/设备覆盖）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划头部（3b 完成状态、实际测试/构建结果、后续 LVGL/UI 计划）
- [ ] **Step 1: 完整回归**
  ```bash
  cmake -S tests/host -B build/host
  cmake --build build/host
  ctest --test-dir build/host --output-on-failure
  cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
  cmake --build build/host-asan
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure
  python3 -m unittest discover -s scripts/tests
  python3 scripts/checks/run_all.py --repo-root . --base "$(git merge-base origin/main HEAD)" --head HEAD
  set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u
  idf.py -B build/target build
  idf.py -B build/target size
  git diff --check -- . ':(exclude)components/cjson'
  ```
  Expected: 主机 CTest/ASan/UBSan 全部通过（新增 `test_core_ui_scope` 与更新后的 app_sdk/App Shell 测试）；Python 43；门禁 5/5；目标构建成功（目标仍运行 2d-a 自测入口，不刷写/不擦除设备；目标 UI 任务/LVGL 未接线）；`git diff --check` 干净。
- [ ] **Step 2: 提交文档并做 fresh whole-branch review**（只修 Critical/Important；记录 Rulings/Minors；不重开已完成任务范围）；按流程合并 `main`、推送、核实远端 CI；已知 2c `host-tests` Linux CI 失败按用户指示不处理。

## Execution Results（2026-12-31）

- **提交**：`16b7d03`（Task 1 `core_ui` 作用域/队列、端口与主机测试）、`214590c`（Task 2 `app_post_ui` 与上下文作用域）、`ec1f56c`（Task 3 App Shell 作用域生命周期与 `on_config` UI 投递）、Task 4 文档同步提交见分支最新提交。
- **主机验证**：CTest **17/17**（新增 `test_core_ui_scope` 5 个用例；`test_app_sdk` 5、`test_app_shell_lifecycle` 9 个）；ASan/UBSan（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）**17/17**；Python 43；`scripts/checks/run_all.py` 5/5（base `6ad077f`）。
- **目标构建**：ESP-IDF 6.0.2 `idf.py -B build/target build` 成功；`nomi_display.bin` 0x41100 字节，factory 0x600000，余量 0x5bef00（96%）；`core_ui` 的 FreeRTOS 端口与应用依赖被编译，`main/app_shell` 未接入目标启动、无真实 UI 任务；**不刷写/不擦除设备，无新增设备验证**。
- **实现结果**：`core_ui` 32 项非阻塞 FIFO 作用域、满队列/销毁/stale 安全 `NOT_READY`/重入/并发；端口抽象（主机 pthread、目标 FreeRTOS）；`app_post_ui`；App Shell activate 前创建/ deactivate 后销毁作用域、失败清理与 launcher/系统页面销毁、`on_config` 经作用域队列合并/pending 重试、`app_shell_process_ui` 内部 UI 入口。
- **执行裁决/边界**：listener 不再直接执行 APP `on_config`；队列满保留 pending，`app_shell_process_ui` 在 UI 队列排空后重投递；旧 ctx 在 deactivate 后 scope 置空返回 `VALIDATION`，直接使用已销毁 scope 的 `core_ui_scope_post/process` 安全返回 `NOT_READY`；3a 测试仅将 `on_config` 断言改为队列处理后检查，其余断言保持不变。当前配置 listener 与 pending 标志仍按单线程主机语义，完整跨任务并发在后续目标 UI/控制面计划中验证。
- **未完成/后续**：LVGL、显示/触摸驱动、`core_ui_screen_info`、主题/字体/颜色、共享 UI Kit、`app_ctx_root`、真实 UI 任务循环/绑定、目标 App Shell 接线与设备上的 App Shell/作用域回归、`core_log` 日志与完整并发压力；`T-UNIT-ACTION-01`、`T-INT-APPSWITCH-01`、`T-COMP-SCOPE-01` 仍为 planned/后续。

### Whole-Branch Review（2026-12-31）

- 评审范围 `6ad077f..c03fa00`，fresh 只读评审员；复查主机 CTest 17/17、ASan/UBSan 17/17、Python 43、`run_all` 5/5、目标构建 0x41100/96% 余量（`ui_scope.c`、`ui_port_esp.c`、`app_sdk.c` 均编译）。
- 结论：**With fixes — 0 Critical / 1 Important / 3 Minor**。
- **Important（已修复，`767f09e`）**：作用域旧指针在销毁后若分配器复用同一地址会重新被当作 live scope（ABA），使旧回调在新激活中执行，违反 API-07 防御性拒绝。现在公开 `core_ui_scope_t *` 是单调不复用的不透明 token，内部队列数据 `scope_data_t` 独立分配/释放，`post/process/destroy` 按 token 查找 live 表且不解引用句柄；新增 `test_destroyed_handle_not_revived_by_reuse`（create→destroy→create 循环，旧句柄始终 `NOT_READY`）与 App Shell 重建后旧 ctx/旧 scope 拒绝、新 scope 正常的回归。
- **Minor（已处理）**：Debug 构建 `scope_create/destroy` 断言 UI 任务身份（测试端口需设置 UI 任务）；补充 Task 2/3 承诺的测试（`app_post_ui` FIFO/重入、激活失败 scope 销毁、非 UI listener 队列满路径、state 重启/排序 scope 与 on_config 断言）；修正 3a 过期状态描述（`app_sdk.h` 已转出 `nomi/ui.h`/`app_post_ui`、`on_config` 已改经作用域队列）。
- **范围/后续**：LVGL/显示/主题控件/`app_ctx_root`/真实 UI 任务绑定/目标 App Shell 接线/设备回归/完整跨任务并发与 `core_log` 日志仍属后续计划；`T-UNIT-ACTION-01`、`T-INT-APPSWITCH-01`、`T-COMP-SCOPE-01` 仍 planned/后续。

---

## Verification Notes

- 本计划只做主机可测层与目标编译回归，不要求设备连接、不执行 `flash`/`erase-flash`；若需要改目标启动/设备验证，必须先回报并更新计划，不得擅自扩大范围。
- 每个任务先运行失败测试（RED）再实现（GREEN）；不删除/放宽既有断言或假后端语义；3a 的 on_config 断言仅改为在 UI 队列处理后检查。
- 不把 `core_ui`/App Shell 的私有头暴露到公开 include；不在 Core/Shell 中写死任何具体 APP id；不复制旧项目 UI/显示实现（本计划不含 LVGL/驱动）。
- 本计划完成不等于 Step 3 全量完成：LVGL、显示/触摸驱动、主题/字体/安全区、共享控件、`app_ctx_root`、真实 UI 任务与目标 App Shell 接线仍需后续计划评审确认。
