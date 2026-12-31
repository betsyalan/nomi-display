# App SDK / Registry / App Shell 生命周期主机层（3a） Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），已按 `executing-plans` 本地内联完成 Task 1–6 实现与主机/目标回归（2026-12-31）；fresh whole-branch 评审结论 **With fixes — 0 Critical / 2 Important**，两项 Important 均已修复并回归（提交 `3982e78`）；合并/推送与远端 CI 状态见最终报告与账本。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 交付 Step 2 的首个主机可测切片：App SDK 的 Descriptor/上下文类型与配置/存储封装、Descriptor 静态校验、编译期 Registry 处理、App Shell 生命周期状态机（activating/active/deactivating、切换、失败回退、当前 APP 持久化）、启用/排序状态与 `nomi.apps-state` v1 持久化，以及 `core_config` 成功变更到活动 APP `on_config` 的派发；用最小测试 APP 在主机上验证。

**Architecture:** 新增 `components/app_sdk` 公开头与封装源码；App Shell 放在 `main/app_shell/`（按 01 §3 目录约定，主机测试直接编译其源码，本计划不把它接入目标 `main` 启动流程）；`apps-state` 的 JSON/NVS 持久化放在 `core_config` 内部（cJSON 仅 `core_config` 私有使用），通过 `config_internal.h` 提供给 App Shell；生命周期与配置回调在本层同步、单线程执行（真实 FreeRTOS UI 任务与 `core_ui` 作用域队列归后续计划）。不新增产品 APP，也不改变 `main/` 当前目标自测入口。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang/GCC、现有 `core_common`/`core_config`/`core_storage` 主机层与假 NVS/文件后端、vendored cJSON v1.7.19（仅 core_config 私有）、ESP-IDF 6.0.2（仅做目标编译回归，不刷写设备）。

**Spec:** [02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §3–§7、§9；[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §3/§5/§6；[03-Core服务接口规范](../../design/03-Core服务接口规范.md) §5.3/§5.4；[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §4.3/§5；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3–§5；[ADR-0004](../../design/adr/0004-系统页面与APP回退.md)。

## Scope and Decisions

- 本计划是 Step 2（App Shell、SDK、Registry）的**第一个主机可测切片（3a）**，对应 framework-host-config 计划 Scope 中建议后续计划 #3 的核心部分。
- **交付**：
  - `app_sdk.h` 的 APP 作者入口：Descriptor/动作描述类型、不透明 `app_ctx_t`、`app_ctx_app_id`、`app_config_get_*`、`app_storage_read/write/delete` 封装。
  - Descriptor 静态校验（sdk 版本、id、语义化版本、名称 UTF-8/长度、schema 自洽、动作唯一性/必填字段、数量上限），无效 Descriptor 被排除并记录，重复 id 保留先登记项。
  - App Registry 只读迭代与有效 APP 列表（编译期静态集合由调用方提供；本次不创建任何产品 APP 的 Descriptor）。
  - App Shell 生命周期状态机：REGISTERED/DISABLED/INACTIVE/ACTIVATING/ACTIVE/DEACTIVATING/FAILED 的有效转换，单前台 APP，激活失败清理/回退到启动器，启动器/系统页面打开不丢失“最后成功 APP”记录。
  - `nomi.apps-state` v1 的加载/校验/保存：`current`、`enabled` 覆盖、`order`、`generation`；≤4 KiB；校验失败回退默认并记录；`format_version > 1` 保留原 blob、只读并拒绝保存（`SCHEMA_VERSION`）。
  - 启用/排序/当前 APP 状态变化后的持久化与失败回滚；有效显示顺序（`order` 未列出者按 `default_order` 升序、id 字典序）。
  - `core_config` listener 到活动 APP `on_config` 的派发：只有成功且非空的 APP patch 才通知；非激活 APP 不回调；核心配置 patch 不触发 APP `on_config`；回调可为 NULL。
- **不包含（后续计划）**：
  - LVGL/`core_ui`、UI 根对象、`app_ctx_root`、`app_post_ui`、激活作用域队列/跨任务投递（归 Step 3/core_ui 计划）。因此本切片不声明/实现 `app_ctx_root`、`app_post_ui`、天气订阅；`app_sdk.h` 先转出当前已存在的公开 Core 头（`nomi/errors.h`、`nomi/config.h`、`nomi/storage.h`），并注释其余入口待对应 Core 服务落地后加入。02 §2 的目标形态不变。
  - `action_work` 动作执行线程、动作超时/重试、控制面 `app.*` 方法与管理中心、`core_net`/`core_time`/`core_weather`。
  - 目标固件接线、目标 `app_main`/`main/CMakeLists.txt` 的 App Shell 集成、真实设备刷写/擦除；本计划不改目标启动流程，不声称设备端 App Shell 已完成。
  - 任何产品 APP（Today/Custom/Nomi/AI）或 `components/apps/`；`main/app_registry.c` 的产品登记在接入 Today/目标 App Shell 的后续计划中完成；本计划只实现 Registry 数据结构与校验，主机测试传入测试用 Descriptor 数组。
  - 并发锁/多任务安全；本切片的 App Shell API 与回调要求由调用方在单线程（真实固件后续为 UI 任务）上下文串行调用，测试直接同步调用；FreeRTOS 集成时再接入 `core_ui` 任务/队列。
- **当前/回退语义（写入测试与文档）**：
  - 成功的 APP 激活才把 `current` 写为新 APP；激活失败/无效/禁用/固件移除后的启动恢复清除 `current` 并回启动器。
  - 打开启动器或系统页面会先停用当前 APP，但保留“最后成功 APP”记录；下次返回/重启仍尝试恢复它（ADR-0004）。
  - 禁用当前 APP 必须先停用并回启动器，再持久化禁用并清除当前记录；重新启用不自动切回。
  - 状态持久化失败时返回错误并保持上一有效内存状态（不半提交、不错误递增 generation）。
- **依赖/私有头边界**：`core_config_validate_settings` 仍是 `core_config` 内部辅助；App Shell 通过 `core_config` 的显式 PRIVATE include 使用 `nomi/config_internal.h`（与 03 §5.4 内部写 API 的“仅 app_shell/core_control 使用”一致），该私有头不进入任何公开 `INCLUDE_DIRS`，不暴露给 `app_sdk`/APP。执行本计划时同步更新 01 ARC-01/05 与 03 §5.4 的说明，避免把内部依赖误读为公开依赖。
- **apps-state 归属**：05 §4.3 规定 JSON blob；因 cJSON 只能由 `core_config` 私有封装使用（01 ARC-01），`apps-state` 的解析/序列化/NVS 读写放在 `core_config`，App Shell 只持有解析后的状态快照并调用内部 API。
- 测试基准：当前主机 CTest 11/11、ASan/UBSan 11/11、Python 43、门禁 5/5、目标构建成功（应用 0x41110 字节）。完成后以实际结果更新文档与追溯表；不修改既有测试断言/假后端语义。

## Review Focus

1. **Descriptor 校验完整性** — 与 02 SDK-02/03 逐项一致；无效 APP 不影响其他 APP；重复 id 保留先登记项；schema 复用 03 API-20（`require_defaults=true`、上限 32）。
2. **生命周期与回退** — SDK-08/09/21/22 顺序与失败清理；单前台；失败仍调用 `deactivate`；启动器/系统页面与 current 记录语义。
3. **apps-state 格式与损坏处理** — 严格遵循 05 §4.3；≤4 KiB；损坏/未知版本不覆盖原数据；generation 只在成功写入后递增；`enabled`/`order` 未知 id 忽略。
4. **on_config 时序** — 持久化成功后才派发；只对成功非空 APP patch；非激活 APP 不回调；空 patch/失败 patch 不回调；核心 patch 不触发 APP 回调。
5. **边界/构建** — `app_sdk` 公开头不暴露 Core 内部头；App Shell 私有 include 不进入公开 include；无 APP 特判；主机 CTest 与 ASan/UBSan、门禁、目标构建全部通过；不修改目标启动/设备固件。

---

### Task 1: `components/app_sdk` 公开入口、上下文封装与主机测试

**Files:**
- Create: `components/app_sdk/CMakeLists.txt`
- Create: `components/app_sdk/include/app_sdk.h`
- Create: `components/app_sdk/private_include/nomi/app_ctx_internal.h`
- Create: `components/app_sdk/src/app_sdk.c`
- Create: `tests/host/test_app_sdk.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- `app_sdk.h`（APP 作者唯一入口，当前阶段）：
  ```c
  #include "nomi/errors.h"
  #include "nomi/config.h"
  #include "nomi/storage.h"

  #define APP_SDK_VERSION 1u
  #define APP_ID_MAX_LEN 24
  #define APP_SETTINGS_MAX 32
  #define APP_ACTIONS_MAX 8

  typedef struct app_ctx app_ctx_t;
  typedef struct app_action_ctx app_action_ctx_t;

  typedef struct app_action_desc {
      const char *id;
      const char *title_zh;
      const char *title_en;
      const char *confirm_zh;
      const char *confirm_en;
      esp_err_t (*handler)(app_action_ctx_t *ctx);
  } app_action_desc_t;

  typedef struct app_descriptor {
      uint32_t sdk_version;
      const char *id;
      const char *version;
      const char *name_zh;
      const char *name_en;
      const char *icon;
      int default_order;
      bool default_enabled;
      uint32_t settings_version;
      const core_config_setting_t *settings;
      size_t settings_count;
      const app_action_desc_t *actions;
      size_t actions_count;
      esp_err_t (*activate)(app_ctx_t *ctx);
      void (*deactivate)(app_ctx_t *ctx);
      void (*on_config)(app_ctx_t *ctx);
  } app_descriptor_t;

  const char *app_ctx_app_id(const app_ctx_t *ctx);
  esp_err_t app_config_get_bool(const app_ctx_t *ctx, const char *key, bool *out);
  esp_err_t app_config_get_int(const app_ctx_t *ctx, const char *key, int32_t *out);
  esp_err_t app_config_get_number(const app_ctx_t *ctx, const char *key, double *out);
  esp_err_t app_config_get_string(const app_ctx_t *ctx, const char *key,
                                  char *out, size_t *inout_len);
  esp_err_t app_config_get_enum(const app_ctx_t *ctx, const char *key,
                                char *out, size_t *inout_len);
  esp_err_t app_storage_read(const app_ctx_t *ctx, core_storage_area_t area,
                             const char *rel_path, void *buf, size_t *len);
  esp_err_t app_storage_write(const app_ctx_t *ctx, core_storage_area_t area,
                              const char *rel_path, const void *data, size_t len);
  esp_err_t app_storage_delete(const app_ctx_t *ctx, core_storage_area_t area,
                               const char *rel_path);
  ```
  头文件明确注释：`app_ctx_root`、`app_post_ui`、`app_weather_*` 在对应 Core 服务计划实现后加入；`app_ctx_t` 只在 UI/单线程激活期间有效。
- `nomi/app_ctx_internal.h` 仅 Shell/app_sdk 私有可见：
  ```c
  struct app_ctx {
      const char *app_id;
  };
  ```
  （后续 UI 计划扩展 root/scope 指针；APP 不可见。）
- `app_sdk.c`：`app_ctx_app_id` 对 NULL 返回 NULL；`app_config_get_*` 校验 `ctx`/`key`/参数并转发 `core_config_get_app_*`（传入 `ctx->app_id`）；`app_storage_*` 校验 `ctx` 并转发 `core_storage_*`（传入 `ctx->app_id`，不暴露任意路径/其他 APP）。参数错误返回 `ESP_ERR_NOMI_VALIDATION`（与 02/03 约定一致）。
- `CMakeLists.txt`：`idf_component_register(SRCS "src/app_sdk.c" INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "private_include" REQUIRES core_common core_config core_storage)`；不得把 `nomi/app_ctx_internal.h` 放入公开 include。

**Steps:**
- [ ] 先写 `test_app_sdk.c`（RED）：构造最小 `app_ctx_t`（测试直接使用内部头），验证 `app_ctx_app_id`、NULL 参数、`app_config_get_*` 转发（用真实 `core_config` + 假 NVS/文件后端注册一个测试 APP schema）、`app_storage_*` 仅能访问本 APP 的 state/cache 路径（其他 APP id 隔离）、`app_storage_read/delete`。运行测试确认在缺少 `app_sdk` 实现时失败。
- [ ] 实现 `app_sdk.h`/`app_ctx_internal.h`/`app_sdk.c` 与 CMake；将 `test_app_sdk` 加入 `tests/host/CMakeLists.txt`（链接与 `test_core_config_engine` 相同的真实 core_config/core_storage 源与假后端）；运行 `ctest -R test_app_sdk` 通过。
- [ ] 跑主机 CTest 与 ASan/UBSan 确认原有 11 项不回归。

**Commit:** `feat: add app sdk descriptor types and contexts`

---

### Task 2: `core_config` 的 `nomi.apps-state` v1 内部持久化与测试

**Files:**
- Modify: `components/core_config/private_include/nomi/config_internal.h`
- Create: `components/core_config/src/config_apps_state.c`
- Modify: `components/core_config/CMakeLists.txt`
- Create: `tests/host/test_core_config_apps_state.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- 在 `config_internal.h` 增加（名称/字段在实现前按 TDD 固定，供 App Shell 与测试使用）：
  ```c
  #define CORE_CONFIG_APPS_STATE_MAX (4u * 1024u)

  typedef struct {
      char *app_id;
      bool enabled;
  } core_config_app_enabled_t;

  typedef struct {
      uint32_t generation;
      char *current;                 /* NULL = 无 current */
      core_config_app_enabled_t *enabled;
      size_t enabled_count;
      char **order;
      size_t order_count;
  } core_config_apps_state_t;

  esp_err_t core_config_apps_state_load(core_config_apps_state_t *out);
  esp_err_t core_config_apps_state_save(const core_config_apps_state_t *state,
                                        uint32_t *out_generation);
  void core_config_apps_state_free(core_config_apps_state_t *state);
  ```
- 语义：使用已配置的 `core_config` NVS 后端，namespace `nomi_cfg`、key `apps`（05 §4.1/§4.3）；JSON 格式 `nomi.apps-state` v1（`format`、`format_version`、`generation`、`current`、`enabled`、`order`）。JSON 编解码复用 `core_config` 的 cJSON 私有封装；严格解析（拒绝尾部垃圾/重复 key/嵌入 NUL/非有限数，与现有 JSON 规则一致）。
- `load`：blob 缺失 → 默认（generation=0、current=NULL、enabled/order 空）；JSON/格式无效或字段类型非法 → 回默认并记录（不修改 NVS）；`format_version > 1` 或 `format` 不匹配的更高版本 → 返回 `ESP_ERR_NOMI_SCHEMA_VERSION` 只读错误（保留原 blob，调用方使用默认/可识别状态且不得保存覆盖）；`enabled` 必须是对象、`order` 必须是字符串数组、`current` 为 NULL/字符串；长度超过 4 KiB 的 blob 视为无效/回退默认（不写回）。未知 id 由 App Shell 过滤（本 API 不依赖 Descriptor）。
- `save`：校验状态（id 格式/重复、current 格式、order 重复、enabled 重复、序列化后 ≤4 KiB）；成功 `nvs_set` 后 `commit` 才返回 `ESP_OK`，并把 `generation` 加一并写入/返回；失败不修改 blob/generation；更高版本只读状态返回 `ESP_ERR_NOMI_SCHEMA_VERSION`。`free` 释放所有堆内存并可重复调用。
- 错误映射沿用 `core_storage_nvs_*`（`NOT_READY`/`STORAGE_FULL`/`STORAGE_IO`/`VALIDATION` 等）。

**Steps:**
- [ ] 写 `test_core_config_apps_state.c`（RED）：默认加载；current/enabled/order 往返与 generation 递增；未知字段忽略；缺字段默认；非法 JSON/错误类型/重复 id/超 4 KiB 拒绝；高版本 blob 保留且 save 返回 `SCHEMA_VERSION`；NVS 后端失败时 save 不递增；free 安全。用假 NVS 后端。
- [ ] 实现 `config_apps_state.c` 与头文件声明/CMake；测试 GREEN；运行现有 `test_core_config_engine` 等确认无回归。
- [ ] 记录实际代码路径/函数名与 03 §5.4/05 §4.3 对齐。

**Commit:** `feat: persist app shell state through core_config`

---

### Task 3: Descriptor 静态校验与有效 Registry

**Files:**
- Create: `main/app_shell/include/nomi/app_shell.h`（仅 main/内部使用，不进入 app_sdk 公开 include）
- Create: `main/app_shell/src/app_registry.c`
- Create: `tests/host/test_app_shell_registry.c`
- Modify: `tests/host/CMakeLists.txt`（新增测试目标；App Shell 源直接编译，目标 main 暂不接入）

**Interfaces:**
- App Shell 初始化配置（主机层）：
  ```c
  typedef struct {
      const app_descriptor_t *const *descriptors;
      size_t descriptor_count;
  } app_shell_config_t;
  ```
  Descriptor 数组由调用方提供静态生命周期；本计划不创建产品 APP 或 `main/app_registry.c` 的正式列表。
- Registry 内部 API（`app_registry_count()`/`app_registry_get(index)` 后续对控制面/启动器只读；本切片先实现有效集合）：
  ```c
  esp_err_t app_registry_reset(const app_descriptor_t *const *descriptors,
                               size_t count);
  size_t app_registry_count(void);
  const app_descriptor_t *app_registry_get(size_t index);
  ```
- Descriptor 校验（`app_registry.c` 内静态/内部函数，测试经 `app_registry_reset` 间接覆盖）：
  - 非 NULL Descriptor、`sdk_version == APP_SDK_VERSION`、`id` 满足 `^[a-z][a-z0-9_]{0,23}$` 且唯一（重复保留先登记项）、`version` 匹配 `MAJOR.MINOR.PATCH`（非负十进制、恰好两个点；无前导零规则在测试中固定）、`name_zh`/`name_en` 非空且 UTF-8 字节 ≤96、`icon` 可 NULL；
  - `settings_version >= 1`、`settings_count <= 32`、`settings` 非空当 count>0；调用 `core_config_validate_settings(settings, count, APP_SETTINGS_MAX, true)`（通过 core_config 私有 include；失败排除）；
  - `actions_count <= 8`、`actions` 非空当 count>0、每个 action id 满足 `^[a-z][a-z0-9_]{0,31}$` 且 APP 内唯一、`title_zh/en` 非空、`handler` 非 NULL；`confirm_zh/en` 可 NULL；
  - `activate`、`deactivate` 非 NULL；`on_config` 可 NULL；所有必需指针非 NULL。
  - 无效 APP 记录错误并跳过，不影响其他 APP；重复 id 保留先登记项并记录后续排除。
- 本任务不实现状态机/持久化；`app_shell_start` 等留到 Task 4/5。

**Steps:**
- [ ] 写 `test_app_shell_registry.c`（RED）：合法 Descriptor（含空 settings/actions）注册成功；非法 sdk/id/version/名称超长或空/schema 无效（默认不在范围、缺默认、重复字段、超 32 字段）/动作非法/缺回调全部排除；重复 id 保留先项；无效项后仍可注册有效项；count/get 只返回有效项且索引稳定。
- [ ] 实现 `app_registry.c` 与 `app_shell.h`；CMake 主机测试加入 `main/app_shell/src/app_registry.c`、`core_config`/`core_storage` 源与假后端；测试 GREEN。
- [ ] 确认 `app_shell.h`/App Shell 私有头未被 app_sdk 公开 include 暴露（编译依赖检查/文档）。

**Commit:** `feat: validate and register app descriptors`

---

### Task 4: App Shell 生命周期、切换/回退与 on_config 派发

**Files:**
- Modify: `main/app_shell/include/nomi/app_shell.h`
- Modify/Create: `main/app_shell/src/app_shell.c`
- Create: `tests/host/test_app_shell_lifecycle.c`
- Modify: `tests/host/CMakeLists.txt`（必要时加入测试用最小 APP；不放产品 `components/apps/`）

**Interfaces:**
- 建议 API（本切片单线程同步；真实固件后续由 UI 任务包装）：
  ```c
  typedef enum {
      APP_SHELL_FOREGROUND_NONE = 0,
      APP_SHELL_FOREGROUND_LAUNCHER,
      APP_SHELL_FOREGROUND_APP,
  } app_shell_foreground_kind_t;

  typedef enum {
      APP_STATE_REGISTERED = 0,
      APP_STATE_DISABLED,
      APP_STATE_INACTIVE,
      APP_STATE_ACTIVATING,
      APP_STATE_ACTIVE,
      APP_STATE_DEACTIVATING,
      APP_STATE_FAILED,
  } app_shell_app_state_t;

  esp_err_t app_shell_configure(const app_shell_config_t *config);
  esp_err_t app_shell_start(void);                 /* 校验/注册、加载状态、恢复 current */
  esp_err_t app_shell_activate(const char *app_id); /* 切换/启动 APP */
  esp_err_t app_shell_show_launcher(void);          /* 停用当前，保留 current 记录 */
  esp_err_t app_shell_show_system_page(void);       /* 同启动器，系统页面由 core_ui 后续管理 */
  app_shell_app_state_t app_shell_app_state(const char *app_id);
  const app_descriptor_t *app_shell_active(void);
  app_shell_foreground_kind_t app_shell_foreground(void);
  ```
  （`app_shell_start` 在 `core_config`/`core_storage` 已配置后调用；Host 测试在配置后直接调用。）
- 生命周期（02 §4/§6）：
  - `configure`/`start`：`app_registry_reset` 处理 Descriptor；对有效 APP 调用 `core_config_register_app`（失败则记录/排除，实现前用测试固定）；加载 `core_config_apps_state_load`，按默认/覆盖计算启用与顺序；当前记录有效且启用时尝试激活一次（失败/不存在/禁用/移除→清除 current 记录并回启动器）。
  - `activate(app_id)`：参数/不存在/禁用校验；若同 APP 已 ACTIVE 则幂等成功（不重复调用 activate）；先按需 `deactivate` 当前（进入 DEACTIVATING），再对目标进入 ACTIVATING、设置上下文（`app_ctx_t` app_id 指向目标，静态有效至 deactivate 返回）、调用 `activate(ctx)`；成功后 ACTIVE、持久化 `current=app_id`；激活返回错误时仍调用 `deactivate(ctx)` 清理（SDK-09），状态 FAILED→回启动器，清除 current 记录，返回错误（具体错误码原样返回）。
  - 切换失败时上一 APP 已被停用，不自动恢复上一 APP（按架构单路径回启动器）；测试固定此行为并记录文档。
  - `deactivate` 必须能处理 activate 从未成功的部分初始化（测试用标志断言）。
  - 回调调用顺序/状态可在测试中通过假 APP 在 `activate`/`deactivate` 内查询 `app_shell_app_state`/`app_shell_active` 验证（ACTIVATING/ACTIVE/DEACTIVATING 时序）。
  - `on_config`：通过 `core_config_add_listener` 注册 listener；成功且非空 APP patch 且该 APP 当前 ACTIVE → 调用其 `on_config(ctx)`（NULL 则跳过）；非激活 APP/核心 patch（app_id=NULL）/空 patch/失败 patch 不调用。真实 UI 任务投递在本切片同步调用，文档注明后续接入 `core_ui` 队列；不声称线程隔离已实现。

**Steps:**
- [ ] 写 `test_app_shell_lifecycle.c`（RED）：最小测试 APP（activate/deactivate/失败开关/on_config 计数、调用顺序记录）；覆盖 activation、切换、重复 activation、activate 失败清理、deactivate 部分初始化、启动恢复 current、打开启动器保留 current、禁用/重启用不自动切回、无效 current 清除、on_config 仅活动 APP/仅成功非空 APP patch/核心 patch 不触发、空/失败 patch 不回调。使用真实 `core_config`/`core_storage` 与假 NVS/文件后端（App Shell 源 + 现有 core 源）。
- [ ] 实现 `app_shell.c` 生命周期与 listener；测试 GREEN；不引入 LVGL 依赖/产品 APP 特判。
- [ ] 运行主机 CTest/ASan 确认无回归。

**Commit:** `feat: add app shell lifecycle and config callback dispatch`

---

### Task 5: 启用/排序/current 状态持久化与失败回滚

**Files:**
- Modify: `main/app_shell/include/nomi/app_shell.h`（或独立 `app_state.h`）
- Modify: `main/app_shell/src/app_shell.c`（状态操作与 apps-state 集成）
- Create: `tests/host/test_app_shell_state.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
```c
esp_err_t app_shell_set_enabled(const char *app_id, bool enabled);
esp_err_t app_shell_set_order(const char *const *ordered_ids, size_t count);
size_t app_shell_visible_count(void);
const app_descriptor_t *app_shell_visible_get(size_t index);
bool app_shell_is_enabled(const char *app_id);
```
- 有效顺序：`order` 中已知且有效的 id 按数组顺序；未列出的有效 APP 排在其后，按 `default_order` 升序、id 字典序升序；`enabled` 覆盖未设置时用 `default_enabled`；未知 id 忽略并在下次保存时丢弃（不报错）。
- `set_enabled(app)`：若禁用当前 ACTIVE APP，先 `deactivate` 并回启动器，再持久化禁用并清除 current；持久化失败时恢复旧的内存/前台状态并返回错误（不半提交）；重新启用不自动切回。启用/禁用未知 id 返回 `NOT_FOUND`。
- `set_order`：校验 id 格式/重复/未知 id（未知忽略或校验由测试固定）；顺序变更不干扰当前 ACTIVE APP；持久化成功才生效；失败保持旧顺序并返回错误。
- `show_launcher`/`show_system_page`：调用 `deactivate`，前台切换为 launcher/system，但保留 current 记录（不持久化清除）；`current` 仅在成功激活/失败清除/禁用当前等规则下变化。
- 启动恢复：加载 apps-state；默认/覆盖计算启用与顺序；若 current 有效且启用→尝试激活；否则清除 current 并回启动器。

**Steps:**
- [ ] 写 `test_app_shell_state.c`（RED）：覆盖默认顺序、order 部分列出/未知 id/重复、default_order 升序与字典序、`default_enabled` 覆盖、禁用当前先停用再持久化并清 current、重新启用不自动切回、排序不影响活动 APP、保存失败回滚、重启（重新 configure/start）恢复 current/启用/顺序、current 指向无效/禁用 APP 时清除。
- [ ] 实现状态操作与 apps-state 集成；测试 GREEN；运行 CTest/ASan。

**Commit:** `feat: persist app shell enable order and current state`

---

### Task 6: 文档/追溯同步、完整回归与评审

**Files:**
- Modify: `docs/design/01-系统架构与线程模型.md`（ARC-01/05 的 app_shell 内部头访问边界、当前 app_sdk 覆盖范围/未实现 UI/root/post_ui）
- Modify: `docs/design/02-App框架与SDK规范.md`（实现状态：Descriptor/Registry/lifecycle/apps-state 主机层；UI/root/post_ui/weather/action 待后续）
- Modify: `docs/design/03-Core服务接口规范.md` §5.4（apps-state 内部 API 与核心配置 listener 到 Shell 的交接、错误/版本语义）
- Modify: `docs/design/05-数据与存储格式规范.md` §4.3（apps-state 实现口径、高版本只读/损坏回退、4 KiB）
- Modify: `docs/design/07-测试与验收规范.md`（新增 `T-UNIT-APP-01` Descriptor/Registry、`T-UNIT-APP-02` 生命周期/切换/回退、`T-UNIT-APP-03` apps-state；更新当前实现状态与主机测试计数；真实 UI/LVGL/动作/控制面/目标集成仍 planned）
- Modify: `docs/design/traceability/`（新增或更新 `framework.csv`/`apps.csv` 与 `README.md`；不要虚增 UI/UI 线程/动作/目标集成覆盖）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划头部（3a 完成状态、实际测试/构建结果、后续计划）

- [ ] **Step 1: 主机/目标回归**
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
  Expected: 主机 CTest 与 ASan/UBSan 通过（新增 `test_app_sdk`、`test_core_config_apps_state`、`test_app_shell_registry`、`test_app_shell_lifecycle`、`test_app_shell_state`）；Python 43 通过；门禁 5/5；目标构建成功（目标仍运行 2d-a 自测入口，不刷写设备）；无新增警告；`git diff --check` 干净。
- [ ] **Step 2: 提交文档并做 fresh whole-branch review**（只修 Critical/Important；记录 Rulings/Minors；不重开已完成任务范围）。评审通过前后按流程合并 `main`、推送、核实远端 CI；已知 2c `host-tests` Linux CI 失败按用户指示不处理（仅本地主机测试为准）。

---

## Execution Results（2026-12-31）

- **提交**：`fd62e58`（Task 1 App SDK 类型/上下文）、`bf9c81d`（Task 2 `core_config` apps-state 持久化）、`5538c96`（Task 3 Descriptor 校验/Registry）、`91a475a`（Task 4 生命周期与 `on_config` 派发）、`2240c2f`（Task 5 启用/排序/可见顺序与失败回滚）；Task 6 文档同步提交见分支最新提交。
- **主机验证**：CTest **16/16**（新增 `test_app_sdk` 3、`test_core_config_apps_state` 8、`test_app_shell_registry` 3、`test_app_shell_lifecycle` 7、`test_app_shell_state` 4 个测试函数）；ASan/UBSan（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）**16/16**；Python 43；`scripts/checks/run_all.py` 5/5（base `d0fe8ef`）。每个任务先观察到缺少实现/断言失败的 RED，再实现到 GREEN。
- **目标构建**：ESP-IDF 6.0.2 `idf.py -B build/target build` 成功；`nomi_display.bin` **0x41100 字节**，factory 0x600000，余量 0x5bef00（96%）；`components/app_sdk` 被目标构建编译，`main/app_shell` 未加入目标 `main/CMakeLists.txt`，目标仍运行 2d-a 自测入口；**不刷写/不擦除设备，无新增设备验证**。
- **实现结果**：App SDK `app_sdk.h`（当前仅转出 errors/config/storage；root/post_ui/weather 待 core_ui/weather 计划）、Descriptor 校验/有效 Registry（无效排除、重复 id 保留先项）、生命周期状态机/切换/失败清理回退/启动恢复/启动器与系统页面保留 current、启用/排序/可见顺序、`nomi.apps-state` v1 严格解析/NVS 持久化（高版本只读、4 KiB、失败不递增）、`core_config` 成功非空 APP patch 到活动 APP `on_config` 同步派发；单线程同步、无 UI 任务/作用域队列。
- **执行裁决**：`current` 仅在值变化且激活成功时保存（启动恢复同一 current、重复激活不写 NVS）；切换失败回启动器且不恢复上一 APP；激活失败调用 `deactivate` 清理并置 FAILED；禁用当前 APP 先停用再持久化并清 current，保存失败时尽力重新激活旧 APP 并返回保存错误；重新启用不自动切回；`show_system_page` 暂共用 launcher 前景语义；`set_order` 忽略未知 id、非法/重复 id 返回 `VALIDATION`；加载时清理未知 id、下次保存丢弃；尚无 `core_log` 日志、无并发锁。
- **未完成/后续**：LVGL/`core_ui`/UI 任务/激活作用域队列/`app_ctx_root`/`app_post_ui`、天气/时间/网络、`action_work` 动作执行、控制面与管理中心、`main/app_registry.c` 与产品 APP、目标 App Shell 接线与设备上的 apps-state/生命周期回归、`core_log` 日志、并发锁、2d-b 物理断电注入。
- **已知未处理**：2c 远端 `host-tests` Linux CI 构建失败按用户指示跳过、保持未处理；`design-guards` 通过；本地主机测试 16/16 通过。

### Whole-Branch Review（2026-12-31）

- 评审范围 `d0fe8ef..45fedc2`，fresh 只读评审员；评审复查：主机 CTest 16/16、ASan/UBSan 16/16、Python 43、`run_all` 5/5、目标构建 0x41100 字节/96% 余量。
- 结论：**With fixes — 0 Critical / 2 Important**（另有 6 项 Minor，见下）。
- **Important 1（已修复，`3982e78`）**：`app_shell_configure` 在 APP 活动时直接重置，未调用 `deactivate`；现在先 `deactivate_active()` 再移除 listener/重置，回归测试 `test_configure_while_active_and_repeat_start` 断言 deactivate 调用与重复 start/on_config 单次。
- **Important 2（已修复，`3982e78`）**：`app_shell_start` 失败后重试或第二次 configure/start 因重复注册把所有 APP 静默排除且 listener 累积；现在注册返回 `VALIDATION` 时若 `core_config_get_app_schema_version` 等于 Descriptor 版本则接受复用，start 前/configure 时调用新增的 `core_config_remove_listener` 保持单 listener；回归测试 `test_start_failure_retry` 覆盖 NVS 失败导致 start 失败后重试成功与 `on_config` 单次，`test_listener_remove_api` 覆盖移除 API。
- **Minor 处理（均已处理/记录）**：`set_order` 有效顺序未变化时不写 NVS（已实现并加断言）；`main/app_shell` PRIVATE include 边界改为“目标接入时须 PRIVATE include（尚未接线）”的真实表述；ARC-01 表补充 `app_sdk` 私有上下文头允许项；apps-state 超过 NVS 读取上限的 blob 保存返回 `SCHEMA_VERSION`/加载默认（不再可能被覆盖）；已记录 FAILED→ACTIVATING 与图 1 的差异（后续更新图）；修正 07 中 Registry 测试对 schema 重复字段覆盖的过度表述。无 Critical；保留的并发锁/日志/UI/目标接线仍为后续计划范围。

---

## Verification Notes

- 本计划只做主机可测层与目标编译回归，不要求设备连接、不执行 `flash`/`erase-flash`；若实现中需要改目标启动/设备验证，必须先回报并更新计划，不能擅自扩大范围。
- 每个任务先运行失败测试（RED）再实现（GREEN）；不得删除或放宽既有断言/假后端语义。
- 不把 `app_sdk`/App Shell 的私有头暴露到公开 include；不在 Core/Shell 中写死任何具体 APP id（SDK-29/ARC-04）。
- 本计划完成不等于 Step 2 全量完成：LVGL/UI 任务、`app_ctx_root`、`app_post_ui`、动作执行、控制面、Today 与目标 App Shell 集成仍需各自计划评审确认。
