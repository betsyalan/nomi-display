# 02 App 框架与 SDK 规范

> 状态：v0.1 设计基线（待评审）  
> 相关：[01-系统架构与线程模型](01-系统架构与线程模型.md)、[03-Core服务接口规范](03-Core服务接口规范.md)、[05-数据与存储格式规范](05-数据与存储格式规范.md)、[ADR-0004](adr/0004-系统页面与APP回退.md)
> 修订（2026-12-31）：Today 原生 APP 已实现并注册（§9.8）；目标不再注册 `smoke`，`main/target_selfcheck.c` 已删除。

## 1. 目标与范围

定义原生 APP 的编译期描述、注册、生命周期、激活作用域、配置/动作接口、线程/内存所有权与边界检查。所有首期及后续 APP 必须遵守；增删或修改 APP 不得要求修改已有 APP 的内部源码（`FR-APP-15`、`NFR-02`）。

不包含：具体 APP 页面内容、APP 配置字段清单、管理中心表单外观（分别属于各 APP 设计目录 [docs/apps/](../apps/README.md)、06）。

## 2. 公共头与命名

```c
/* APP 作者唯一入口；内部 include 公开 Core 头 */
#include "app_sdk.h"
```

`app_sdk.h` 应转出 APP 所需的公开类型与 API：

- `nomi/errors.h`：错误码（`core_common`）；
- `nomi/config.h`：`core_config_setting_t` 等 schema 类型与核心/APP 配置只读接口；
- `nomi/ui.h`：纯 C 的角色枚举/屏幕安全区/UI 投递与作用域（保持 LVGL-free）；
- `nomi/ui_theme.h`（3d 引入，3e 更新）：包含 `lvgl.h`，`core_ui_font`/`core_ui_color` Nocturne 12 色/5 字体角色查询（目标/APP）；
- `nomi/ui_widgets.h`（3d 引入，3e 更新视觉并追加 READY）：包含 `lvgl.h`，v1 共享控件（label/button/card/list/progress ring/status，契约见 [11](11-共享UI-Kit规范.md)）；`app_sdk.h` 仍不包含 LVGL 头（4a 另转出 LVGL-free 的 `nomi/time.h`）；
- `nomi/time.h`（4a）：`core_time_local_t`/`core_lunar_t`/`core_time_status_t`、`core_time_get_local/get_status/get_lunar/request_sync`；已由 `app_sdk.h` 转出，保持 LVGL-free；**4b 不转出 `nomi/net.h`**（API-19：网络仅供 Core/`core_weather` 使用，APP 不得直接调用）。
- `nomi/weather.h`（4c）：`core_weather_cond_t`/`provider_t`/`error_t`、`core_weather_snapshot_t`、`core_weather_sub_t`/`core_weather_cb_t`、`core_weather_get_snapshot/request_refresh/subscribe/unsubscribe`；已由 `app_sdk.h` 转出，保持 LVGL-free；`core_weather_sub_t` 由 APP 提供存储并保持地址不变（字段为 Core 私有，见 03 §6.2）。`nomi/storage.h` 已由 `app_sdk.h` 转出；`nomi/log.h` 仍待 `core_log` 计划。

APP 自己的私有头只能放在 `components/apps/<id>/` 的私有 include 目录；不得被其他 APP/Core include（见 01 ARC-01/05）。

## 3. Descriptor（编译期静态描述）

**SDK-01** 每个 APP 必须导出一个 `const app_descriptor_t` 静态常量，符号名由 APP 自己定义，并在 `main/app_registry.c` 中登记；不得在运行时构造/修改 Descriptor。

```c
/* 接口草案；最终字段名在 Phase 0 冻结 */
#define APP_SDK_VERSION 1u
#define APP_ID_MAX_LEN 24
#define APP_SETTINGS_MAX 32
#define APP_ACTIONS_MAX 8

typedef struct app_descriptor {
    uint32_t sdk_version;                /* 必须等于 APP_SDK_VERSION */
    const char *id;                      /* [a-z][a-z0-9_]{0,23}，全局唯一 */
    const char *version;                 /* 语义化版本；随固件发布 */
    const char *name_zh;                 /* 非空、UTF-8 */
    const char *name_en;                 /* 非空、UTF-8 */
    const char *icon;                    /* 资源名；可 NULL */

    int default_order;                   /* 默认排序值，较小在前 */
    bool default_enabled;                /* 默认是否启用 */

    uint32_t settings_version;           /* 配置 schema 版本；>=1 */
    const core_config_setting_t *settings; /* 可 NULL（count=0） */
    size_t settings_count;               /* <= APP_SETTINGS_MAX */

    const app_action_desc_t *actions;    /* 可 NULL（count=0） */
    size_t actions_count;                /* <= APP_ACTIONS_MAX */

    esp_err_t (*activate)(app_ctx_t *ctx);
    void (*deactivate)(app_ctx_t *ctx);
    void (*on_config)(app_ctx_t *ctx);   /* 可 NULL */
} app_descriptor_t;

typedef struct app_action_desc {
    const char *id;                      /* [a-z][a-z0-9_]{0,31}，APP 内唯一 */
    const char *title_zh;
    const char *title_en;
    const char *confirm_zh;              /* 可 NULL；非空表示管理中心需二次确认 */
    const char *confirm_en;
    esp_err_t (*handler)(app_action_ctx_t *ctx);
} app_action_desc_t;
```

字段约束（**SDK-02**）：

- `id`：正则 `^[a-z][a-z0-9_]{0,23}$`，不超过 24 字节；APP 集合内唯一；固件发布后应保持稳定（配置/数据按 id 寻址）。
- `version`：`MAJOR.MINOR.PATCH` 形式的语义化版本；只用于诊断/管理展示，不构成运行时兼容承诺。
- `name_zh`/`name_en`：非空 UTF-8，单条 ≤ 96 字节；`icon` 可为空。
- `settings_version` ≥ 1；配置 schema 的每个字段由 `core_config_setting_t` 描述（见 03 §5）；字段 id 在 APP 内唯一，正则 `^[a-z][a-z0-9_]{0,31}$`。
- settings 上限：32 个字段；序列化 `values` 上限 8 KiB；文件上限 16 KiB。枚举选项不超过 8 个；标签/帮助文本长度由 03 的 schema 限制约束。
- actions 上限 8 个；id 正则 `^[a-z][a-z0-9_]{0,31}$` 且 APP 内唯一；`title_*` 非空；`handler` 非空。
- 所有字符串、schema、actions 数组必须是静态生命周期（编译期常量或只读存储），不得指向运行期堆/栈。

**SDK-03** 启动时 App Shell/`core_config` 必须校验 Descriptor：sdk 版本、id 格式与唯一性、必填回调/字符串、schema 自洽（默认值在范围/选项内、枚举值唯一、类型合法）、动作唯一性、数量/字节上限。校验失败的 APP 必须被排除并记录错误，不影响其他 APP；重复 id 时保留先登记项并排除后续项（Phase 0 可在构建期用静态检查提前失败）。

**SDK-04** Descriptor 的 `settings`/`actions` 是唯一设备上报给管理中心的 APP 配置/动作来源；管理中心不得手写某个 APP 的专用表单（`FR-CFG-03`、`FR-CFG-08`）。

### 3.1 `app_ctx_t` 与 SDK 入口

`app_ctx_t` 是不透明句柄，由 App Shell 在一次激活中创建，只能在 UI 任务中使用（除非 API 明确说明可跨任务）。SDK 提供：

```c
/* 生命周期/上下文 */
const char *app_ctx_app_id(const app_ctx_t *ctx);
lv_obj_t *app_ctx_root(const app_ctx_t *ctx);

/* 只读配置（值来自当前生效配置；线程安全，可在 UI 任务调用） */
esp_err_t app_config_get_bool(const app_ctx_t *ctx, const char *key, bool *out);
esp_err_t app_config_get_int(const app_ctx_t *ctx, const char *key, int32_t *out);
esp_err_t app_config_get_number(const app_ctx_t *ctx, const char *key, double *out);
esp_err_t app_config_get_string(const app_ctx_t *ctx, const char *key,
                                char *out, size_t *inout_len);
esp_err_t app_config_get_enum(const app_ctx_t *ctx, const char *key,
                              char *out, size_t *inout_len);

/* UI 投递：任意任务可调用；回调在 UI 任务执行；队列满返回错误 */
typedef void (*app_ui_fn_t)(void *arg);
esp_err_t app_post_ui(app_ctx_t *ctx, app_ui_fn_t fn, void *arg);

/* 天气订阅（4c 已实现；见 03 §6；回调在 UI 任务执行） */
esp_err_t app_weather_subscribe(app_ctx_t *ctx, core_weather_cb_t cb,
                                void *user_ctx, core_weather_sub_t *sub);
esp_err_t app_weather_unsubscribe(core_weather_sub_t *sub);

/* APP 自己的状态/缓存（只能访问自己的命名空间；见 03 §7、05） */
esp_err_t app_storage_read(const app_ctx_t *ctx, core_storage_area_t area,
                           const char *rel_path, void *buf, size_t *len);
esp_err_t app_storage_write(const app_ctx_t *ctx, core_storage_area_t area,
                            const char *rel_path, const void *data, size_t len);
esp_err_t app_storage_delete(const app_ctx_t *ctx, core_storage_area_t area,
                             const char *rel_path);
```

- `app_ctx_app_id` 返回的字符串在激活期间有效；APP 可在 `deactivate` 前使用。
- `app_ctx_root` 返回 Shell 提供的 LVGL 容器；APP 只能在该子树内创建/管理控件，不得删除/重建根或修改系统级对象（SDK-05）。3c 实现：Shell 在 `activate` 前创建全屏 466×466 黑色根容器、`deactivate` 返回后删除；APP 源文件包含 `lvgl.h` 获得 `lv_obj_t` 完整定义（`app_sdk.h`/`nomi/ui.h` 仅前置声明 `struct _lv_obj_t`，主机测试保持 LVGL-free）。
- `inout_len` 是输入/输出长度：调用方传入缓冲区容量，成功时写回实际字节长度（含 NUL 终止符）；缓冲区不足必须返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写回所需长度（03 API-03）。配置读取不访问磁盘，不阻塞（SDK-06）。
- `app_post_ui` 等价于把回调投递到当前激活作用域；`ctx` 在作用域销毁后无效，调用方不得再使用（见 [01 ARC-15](01-系统架构与线程模型.md)）。
- 存储 API 只允许 `state`/`cache` 区域，路径校验与大小限制由 `core_storage` 执行；`config` 不在可写范围（SDK-07）。

## 4. 生命周期

### 4.1 状态机

App Shell 为 App Registry 中每个有效 APP 维护状态（APP 自身无需实现状态机）：

| 状态 | 含义 | 进入条件/动作 |
| --- | --- | --- |
| `REGISTERED` | 编译进固件且 Descriptor 有效 | 启动校验完成后；尚未启用 |
| `DISABLED` | 被本地配置禁用 | 配置禁用；代码仍在固件，不显示、不激活 |
| `INACTIVE` | 启用但不在前台 | 未激活或已 `deactivate` 完成 |
| `ACTIVATING` | 正在创建 UI/订阅 | Shell 创建激活作用域，UI 任务调用 `activate(ctx)` |
| `ACTIVE` | 当前前台 APP | `activate` 返回 `ESP_OK`；可接收 `on_config`、输入和投递回调 |
| `DEACTIVATING` | 正在释放 | 任何切换到系统页面/启动器/其他 APP/禁用时；UI 任务调用 `deactivate(ctx)` |
| `FAILED` | 激活失败 | `activate` 返回错误/校验失败；已清理，记录错误；回到启动器 |

允许的转换（单一路径，禁止跳步）：

![APP 生命周期状态机](diagrams/02-app-lifecycle.png)

> 图 1：APP 生命周期状态机（状态定义见上表；失败/回退统一回启动器）。SVG 源文件：[diagrams/02-app-lifecycle.svg](diagrams/02-app-lifecycle.svg)。

**SDK-08** 进入 `ACTIVATING` 前必须已创建新的激活作用域；进入 `DEACTIVATING` 时必须先阻止新的 UI 投递/订阅生效。`deactivate` 返回后销毁作用域并删除 UI 根子树的所有子对象；不要求 APP 在 `deactivate` 中手动删除作用域内的 LVGL 对象（但 APP 必须删除自己创建的 LVGL timer 和非根子树资源）。

**SDK-09** 同一时刻只允许一个 `ACTIVE` APP；`activate`/`deactivate` 必须在 UI 任务串行调用，不得重入。Shell 在 `activate` 返回错误后仍调用 `deactivate` 进行清理；因此 `deactivate` 必须能处理“active 从未成功”的部分初始化状态。`deactivate` 不得阻塞/等待可能再次投递的回调。

### 4.2 回调契约

| 回调 | 调用任务/时机 | 必须/禁止 |
| --- | --- | --- |
| `activate(ctx)` | UI 任务；作用域有效、`ctx->root` 为空容器 | 创建 UI（全部对象为 `root` 后代）、读取配置、订阅天气；返回 `ESP_OK` 或错误；不得阻塞网络/磁盘长操作；目标耗时 ≤ 100 ms（Phase 0 校准） |
| `deactivate(ctx)` | UI 任务；进入时不再接受新投递；可处理部分初始化 | 释放非 LVGL 资源、删除自己创建的 LVGL timer、取消订阅（作用域也会兜底取消）；不得访问已释放对象；不得调用会阻塞的 API |
| `on_config(ctx)` | UI 任务；仅在 `ACTIVE` 且一次配置成功持久化并生效后调用；可 NULL | 用 SDK 读取新配置并刷新 UI；不得写配置/触发阻塞操作；可被多次调用；可为空（则下次激活时才读取新值） |
| 动作 `handler(action_ctx)` | `action_work` 任务；可能在 APP 非激活时调用 | 不得操作 LVGL；只使用 Core/APP 数据；用 `app_action_ctx_post_ui` 更新活动 UI；有界完成（目标 ≤ 2 s，硬超时 5 s） |

**SDK-10** 显式传入的 `user_ctx`/`arg` 的生命周期由 APP 负责：APP 在 `deactivate`/取消订阅后不得依赖尚未执行的回调；作用域销毁会丢弃待处理回调，但 APP 自己分配并传给回调的内存必须在释放前处理（或在回调中使用受作用域保护的对象）。推荐把 UI 对象作为游标，在回调执行时校验作用域/对象仍有效；不得假设投递一定执行。

### 4.3 配置变更时序

![配置变更时序](diagrams/03-config-change-sequence.png)

> 图 2：配置变更时序（RPC 响应可能早于 `on_config` UI 刷新；非激活 APP 只持久化）。SVG 源文件：[diagrams/03-config-change-sequence.svg](diagrams/03-config-change-sequence.svg)。

- **SDK-11** 持久化成功之前，有效配置不得对 APP 可见；写入失败时保持旧值。`on_config` 可能在 RPC 响应之后执行，管理中心不得假设响应返回时 UI 已刷新。
- **SDK-12** 配置变更通知按 APP 合并：同一 APP 的多次连续更新可由一次 `on_config` 覆盖；APP 必须以“读取当前有效值”为准，不依赖回调次数或旧值。
- **SDK-13** APP 非激活时收到配置更新只持久化，不回调；下次 `activate` 时通过 `app_config_get_*` 读取新值。

## 5. 动作

- **SDK-14** 动作只能在 Descriptor 中静态声明；每个动作必须是 APP 实现的 C 函数。管理中心/设备只能触发已声明动作，不能发送自由脚本/命令（`FR-CFG-07/08`）。
- **SDK-15** 动作在 `action_work` 执行，可能没有活动 UI；`app_action_ctx_app_id()` 总可用；`app_action_ctx_get_active()` 获取当前活动 `app_ctx_t`（无则 NULL，仅回调期间有效）；`app_action_ctx_post_ui()` 仅在有活动 UI 时投递。动作内部可以调用 Core 服务（配置只读、存储读写等），但不得阻塞超过预算。
- **SDK-16** 动作调用不自动重试；可能非幂等（如清除记忆），控制面只在用户/中心显式请求时调用。动作结果通过 RPC 返回；错误码和可读错误信息由 control backend/APP 映射，日志不得包含敏感数据。
- **SDK-17** 若动作可能修改核心秘密/敏感配置，应改为控制面专门的 USB-only 方法或要求管理中心二次确认；不得通过通用动作绕过传输策略（见 04 方法元数据）。

## 6. 注册、启用/排序与当前 APP

### 6.1 注册表

```c
/* main/app_registry.c：唯一登记处（示意） */
extern const app_descriptor_t today_app;
const app_descriptor_t *const g_app_registry[] = { &today_app, NULL };
```

- **SDK-18** APP 集合在固件构建时固定；不存在运行期安装/卸载/更新或单 APP 回滚。新增 APP 需要：新建模块、导出 Descriptor、在 `app_registry.c` 登记一行、更新构建依赖；不得修改已有 APP 内部文件（`FR-APP-01/14/15`）。
- **SDK-19** App Registry 提供只读迭代 API（由 `app_shell` 持有实现）：`app_registry_count()`、`app_registry_get(index)`；返回的 Descriptor 指针在固件生命周期内有效。不得通过外部符号直接遍历具体 APP。

### 6.2 启用/排序/当前 APP

- 本地持久化状态在 NVS `nomi_cfg`/`apps`（格式见 05）；包含每个 APP 的启用覆盖（未设置用 Descriptor `default_enabled`）、显示顺序（未在顺序列表中的 APP 排在其后，按 `default_order` 升序、id 字典序升序）、`current`（最后一次成功激活的 APP id，可为空）。
- **SDK-20** 启动器显示：仅显示有效且启用的 APP，按有效顺序排列；禁用只是隐藏/停止 UI，代码不卸载（`FR-APP-07/11`）。系统页面不进入注册表。
- **SDK-21** 禁用当前 APP 必须先让 Shell 回到启动器并完成 `deactivate`，再持久化禁用；重新启用不自动切回该 APP。排序改变不干扰当前激活的 APP。
- **SDK-22** 当前 APP 在激活成功后持久化；激活失败/APP 不存在/被禁用/被新固件移除时，启动恢复回启动器并清除当前记录。系统页面/启动器的临时打开不清空“最后成功 APP”记录（ADR-0004）。
- **SDK-23** `app.set_current` 等控制面方法不直接操作 LVGL；由 Shell 在 UI 任务执行切换并在完成后回报（见 04）。设备本地启动器与中心请求使用同一生命周期入口。
- **SDK-31（2027-01-01 已实现并完成 Task 6 真机验证）** Shell 前台包含 APP、启动器、系统页面三种状态；启动器与系统页面（控制中心/设置/电源等）不属于 App Registry，不得在 Shell 中出现具体 APP 特判。进入启动器/系统页面先记录 RAM 内返回目标并停用当前 APP、销毁其作用域；返回目标激活失败/被禁用统一回启动器。无有效 `current_app` 时启动显示启动器（不再自动激活首个可见 APP）。实现：`APP_SHELL_FOREGROUND_SYSTEM`、`app_shell_show_system_page()`、`app_shell_system_back()`、`app_shell_return_app_id()`、`app_shell_system_origin()`；`app_shell_activate()` 清导航状态；origin=LAUNCHER 的 `system_back` 保留返回目标、`set_enabled(false)` 清对应目标；无 current 启动显示启动器（临时 bring-up 已移除）。主机测试 `test_app_shell_navigation` 6 用例及 Task 6 用户确认/设备日志（见 07 §4）。详见 [12](12-启动器与系统页面与本地控制设计.md) SHELL-01/03 与 [ADR-0005](adr/0005-系统页面与本地显示电源控制.md)。
- **SDK-32（2027-01-01 已实现并完成 Task 6 真机验证）** 左/右边缘 Shell 手势与系统页面 UI 由 Shell 独占，APP 不得替换/拦截；APP 交互控件不得占用 Shell 预留边缘输入层或系统页面对象。Shell 页面的亮度/熄屏/语言/APP 启停排序/重启关机操作均经核心/Shell 接口在 UI 任务执行，不访问 APP 私有对象。实现：Shell UI 在 `main/app_shell/src/shell_ui.c`（仅目标 UI 任务），左右边缘 32px 手势条带（水平阈值 60px、`LV_OBJ_FLAG_PRESS_LOCK`）与全屏唤醒层由 Shell 独占；页面对象不注册到 App Registry，不含具体 APP 特判；亮度/熄屏/语言/APP 启停排序/重启关机均经 Shell/核心 API 在 UI 任务执行。详见 12 SHELL-02/05/08。

## 7. 线程、内存与所有权

- **SDK-24** APP 不创建任何持久任务/线程；只使用 UI 任务上的 LVGL timer、提供的 Core 服务，以及作为 Descriptor 动作被调用的 `action_work` 执行。违反者视为缺陷。
- **SDK-25** APP 的所有 LVGL 对象必须是 `app_ctx_root(ctx)` 的后代；Shell 在 `deactivate` 返回后删除整个子树。APP 若自行提前删除部分对象，必须确保不再使用；不得删除根或把对象挂到根之外的父级。
- **SDK-26** APP 在 `deactivate` 必须释放：自己创建的 LVGL timer、自己分配的堆内存、文件句柄（若使用了受管流式 API，首期无）、以及任何非作用域资源；作用域自动丢弃待处理投递和订阅，但 APP 不应依赖其执行顺序。
- **SDK-27** 配置 getter 返回副本或只读内部快照，所有权属于 Core，APP 不得释放/修改；字符串指针在回调/调用期间有效，跨调用需复制。Descriptor 的字符串/数组为静态生命周期。
- **SDK-28** APP 的编译/运行资源预算在 Phase 0 记录（栈无 APP 任务；LVGL/堆由 UI 任务统计）；运行期监测集成到框架测试，不提供每 APP 硬隔离。

## 8. 最小 APP 结构（示意，不是实现）

```text
components/apps/today/
├── CMakeLists.txt          # REQUIRES app_sdk；不依赖其他 APP
├── include/today_app.h     # 仅导出 descriptor 声明，给 app_registry 使用
└── src/
    ├── today_app.c         # descriptor、activate/deactivate/on_config、schema
    └── today_ui.c          # 本 APP 的 LVGL 页面（private）
```

```c
/* 仅示意形态；最终签名在 Phase 0 冻结 */
static esp_err_t today_activate(app_ctx_t *ctx)
{
    lv_obj_t *root = app_ctx_root(ctx);
    /* 在 root 内创建 Today UI；订阅 Core Weather；读取配置 */
    return ESP_OK;
}

static void today_deactivate(app_ctx_t *ctx) { (void)ctx; /* 删除 timer/释放非 LVGL 资源 */ }
static void today_on_config(app_ctx_t *ctx)  { (void)ctx; /* 读取新配置并刷新 */ }

const app_descriptor_t today_app = {
    .sdk_version = APP_SDK_VERSION,
    .id = "today",
    .version = "1.0.0",
    .name_zh = "Today",
    .name_en = "Today",
    .default_order = 10,
    .default_enabled = true,
    .settings_version = 1,
    .settings = today_settings,
    .settings_count = sizeof(today_settings) / sizeof(today_settings[0]),
    .activate = today_activate,
    .deactivate = today_deactivate,
    .on_config = today_on_config,
};
```

## 9. 边界检查与验收

**SDK-29** 构建/静态检查必须验证以下内容（Phase 1 实现脚本，07 定义测试项）：

1. `apps/*` 只能 include 自己的私有头和 `app_sdk`/公开 Core 头；不得 include 其他 APP 私有头。
2. `core_*` 与 `app_shell` 不 include `apps/*` 私有头；`core_*` 不 include `app_sdk` 或 `app_shell`。
3. App Shell/Core 不含具体 APP id 的业务分支；APP 集合唯一来源是 `app_registry.c`。
4. 每个 APP 的 Descriptor/schema 通过合法性校验；schema 限制满足 03 §5。
5. 切换/退出后 APP 订阅、timer、UI 子对象无泄漏/悬挂回调（测试项见 07）。

**SDK-30** 首期 Today 验收相关约束：Today 必须只依赖公开 SDK/Core；其激活/停用可重复执行；管理中心离线时仍可通过 Core 读取本地时间/农历与天气缓存；其它 APP（Custom/Nomi APP/AI）未实现时不注册、不显示、不加载 legacy adapter。

## 9.1 实现状态（3a，2026-12-31）

- **3a 交付的主机层（3a 当时未接入目标启动/无设备验证；3c 已接入目标并完成设备验证，见 §9.3）**：`components/app_sdk` 的 `app_sdk.h`/`app_sdk.c`（Descriptor/动作类型、`app_ctx_app_id`、`app_config_get_*`、`app_storage_read/write/delete`）；`main/app_shell` 的 Descriptor 校验/有效 Registry、生命周期状态机与切换/失败清理/回退、当前 APP 恢复、启用/排序与可见顺序、`nomi.apps-state` v1 持久化（通过 `core_config` 内部 API），以及 `core_config` 成功 patch 到活动 APP `on_config` 的同步派发。
- **实现细则**：3a 时 `app_sdk.h` 仅转出公开 Core 头（errors/config/storage）；3b 已增加 `nomi/ui.h` 与 `app_post_ui`（见 §9.2）；3c 已增加 `app_ctx_root`（见 §9.3），4a 已增加 `nomi/time.h` 转出（见 §9.5），4b 不转出 `nomi/net.h`（API-19），4c 已增加 `nomi/weather.h` 与 `app_weather_*`（见 §9.7）。Descriptor 校验复用 03 API-20 的 `core_config_validate_settings(..., APP_SETTINGS_MAX, true)`；无效项与重复 id 的后续项被排除；尚未接入 `core_log`，排除/损坏回退目前无日志记录。
- **3a 语义口径**：`current` 仅在成功激活且值发生变化时写入 `nomi.apps-state`（启动恢复同一 current 不重复写 NVS，generation 不递增）；激活失败仍调用 `deactivate` 清理、状态置 FAILED/FOREGROUND_LAUNCHER 并清除 current；切换失败不自动恢复上一 APP；打开启动器/系统页面停用当前但保留 current 记录；禁用当前 APP 先停用再持久化禁用并清除 current，重新启用不自动切回；排序改变不影响当前活动 APP。保存失败保持旧内存状态（禁用当前时的回滚会尽力重新激活旧 APP）；`set_order` 忽略未知 id，非法 id/重复 id 返回 `VALIDATION`；有效顺序未变化时不写 NVS；加载时未知 id 的内存状态在启动时清理，下次保存丢弃。`app_shell_configure` 在 APP 活动时会先调用 `deactivate` 再重置；`app_shell_start` 对已由 core_config 注册且 schema 版本相同的 APP 可重试复用，且每次 start 仅保留一个 Shell listener（`core_config_remove_listener` 内部 API）。**图表差异**：图 1 的简化状态机只画 FAILED→INACTIVE，3a 实际保留 FAILED 状态并允许 FAILED→ACTIVATING 重新尝试，后续图表同步时更新。
- **未实现/后续计划**：主题/字体/颜色/共享 UI 控件、`action_work`/动作超时与重试、控制面 `app.*` 方法、管理中心、`main/app_registry.c` 的**产品** APP 登记、任何产品 APP、并发锁/跨任务安全、`core_log` 日志（主题/UI/天气订阅后分别由 3d–3e/4c 补齐，天气订阅见 §9.7）。`show_system_page` 当前与启动器共用 launcher 前景语义，真实启动器/系统页面 UI 由后续 UI 计划承载。3b 的作用域/UI 投递见 §9.2；3c 的目标 App Shell 接线/根容器/`smoke` 验证见 §9.3。

## 9.2 实现状态（3b，2026-12-31）

- **3b 交付的主机层（3b 当时未接入目标启动/无设备验证；3c 已接入目标并完成设备验证，见 §9.3）**：`components/core_ui` 的 `core_ui_is_ui_task`、`core_ui_scope_create/destroy/post` 与内部 `core_ui_scope_process`（32 项非阻塞 FIFO、满队列 `QUEUE_FULL`、销毁后投递/处理返回 `NOT_READY`、无效参数 `VALIDATION`、销毁丢弃待处理回调且不执行、回调不持锁、重入投递、单调不复用句柄 token 防 ABA（旧句柄即使内存复用仍 `NOT_READY`）、Debug create/destroy UI 任务断言）；`app_sdk.h` 新增 `app_post_ui`，`app_ctx_t` 私有持有 scope；App Shell 在 activate 前创建作用域、deactivate 返回后销毁（激活失败清理/启动器/系统页面/configure 停用也销毁），`on_config` 统一经当前作用域排队到 UI 任务并合并/pending 重试（`app_shell_process_ui` 内部 UI 入口）；Port 抽象主机用 pthread、目标用 FreeRTOS spinlock/task handle。
- **未实现/后续计划**：LVGL、显示/触摸驱动、`core_ui_screen_info`、主题/字体/颜色、共享 UI Kit、`app_ctx_root`、真实 UI 任务循环/绑定、目标 App Shell 接线与设备验证、`core_log` 日志与完整并发压力/设备回归。`app_post_ui` 在活动作用域销毁后返回 `NOT_READY`（或旧 ctx 的 scope 已清空时 `VALIDATION`）；`on_config` 只对当前活动 APP 的成功非空 APP patch 投递，非激活/核心/空/失败 patch 不排队。

## 9.3 实现状态（3c，2026-12-31）

- **目标 App Shell 接线已实现并在真机验证（不产品化）**：`main/CMakeLists.txt` 已编译 `main/app_shell/src/{app_shell,app_registry}.c`；`main/app_registry.c` 是唯一编译期 APP 登记，3c 仅登记 `smoke` 测试 APP（非产品，不实现 Today/Custom/Nomi/AI）；`main/app_main.c` 在 UI 线程钩子中 `app_shell_configure/start`，存在 current 时由 Shell 恢复，否则目标 bring-up 临时激活首个可见 APP（不写死 id，launcher UI 尚未实现，待后续计划替换）；`app_registry_contains()` 驱动 `core_storage.app_registered`。
- **根容器生命周期**：`core_ui_root_create()` 在 UI 任务创建全屏 466×466 黑色 Shell 根容器；App Shell 在 scope 创建后、APP `activate` 前创建 root 并放入 `app_ctx_t`；`app_ctx_root(ctx)` 返回该 root（无效 ctx/root 返回 NULL）；`deactivate` 返回后先销毁 scope 再删除 root；激活失败/持久化失败/root 创建失败/启动器/系统页面/configure 重置均清理；root 创建失败返回 `ESP_ERR_NO_MEM`、状态 FAILED、回启动器并清 current。主机测试：`test_app_sdk` 增加 `test_ctx_root`，`test_app_shell_lifecycle` 增加 `test_activation_root_lifecycle`/`test_root_create_failure` 并扩展现有失败/作用域用例，`test_app_shell_state` 增加重启后 root 断言。
- **`smoke` 测试 APP 与临时自检**：`components/apps/smoke` 的 `smoke_app`（`id="smoke"`，`version="0.1.0"`，settings_version 1，唯一 STRING 设置 `greeting` 默认 `Nomi`、max_length 32）只使用 `app_ctx_root`/公开 SDK/LVGL，在根内绘制 ASCII 测试 UI（`Nomi`/`App Shell | LVGL 9`/greeting/`Tap me`/`Taps: N`/`UI task: OK`），点击递增计数并记录 `nomi.app.smoke: tap count=<n>`；`on_config` 读取并更新 greeting；不创建任务/定时器、不删除根。`main/target_selfcheck.c` 是历史 3c 临时启动自检，已由 Today 切片删除；当前目标不编译该文件。2d-a `main/target_selftest.c` 保留但不再编译/运行。
- **真机验证（2026-12-31，ESP32-S3，NVS/data 未擦除）**：固件提交 `0d122ca`；启动日志显示 8 MB PSRAM、CO5300 显示与 CST9217 触摸就绪、`smoke activate root=... ui_task=1`、`shell ready active=smoke`；配置 `on_config` 经 UI 作用域送达（临时触发 `greeting patched generation=2/3` → `on_config greeting=Nomi online!`/`Nomi online`）；重启后 `restored current=smoke`、`greeting already applied`；用户确认屏幕显示与 `Tap me` 触摸计数变化；日志 `tap count=1..12`，无 panic/WDT/错误；资源 `stack_hwm=1300`/`heap_free=7479760`/`psram_free=7302016`。详见 01 §3.5、07 §4 与 3c 计划。
- **未实现/后续**：主题/字体/颜色角色、共享 UI Kit、CJK 字体、启动器/系统页面 UI、`app_post_ui` 从非 UI 任务到 APP 的设备路径（3b 主机已覆盖；3c 真机覆盖配置 listener→作用域→`on_config` 的跨任务路径）、`action_work`/动作超时与重试、控制面 `app.*`、管理中心、`core_log`、并发锁/跨任务安全、完整并发压力与产品 APP（Today 等）；天气订阅已由 4c 实现（见 §9.7）。3c 不声称 Step 2/3 或产品固件完成；`T-INT-UI-01`、`T-INT-APPSWITCH-01`（完整切换/启动器）等仍为 planned/后续。

## 9.4 实现状态（3e，2026-12-31）

- **Nocturne 主题/字体/颜色与 v1 UI Kit 已实现并真机验证**：`nomi/ui_theme.h`（`core_ui_font`/`core_ui_color`，包含 LVGL）与 `nomi/ui_widgets.h`（`nomi_label_create`/`nomi_button_create`/`nomi_card_create`/`nomi_list_create`/`nomi_progress_ring_create`/`nomi_status_create` 及 setter）稳定；`nomi/ui.h` 保持 LVGL-free；`app_sdk.h` 仍不包含 LVGL 头（4a 另转出 `nomi/time.h`）。3e 将 3d 的 8 色/4bpp Classic 基线精修为 Nocturne 12 色（BG 000000、TEXT F2F6FA、TEXT_MUTED 7F8C9A、ACCENT 8FC7F5、SURFACE 0A1016、DANGER E88A8A、SUCCESS 86CFA8、WARNING E8BE82、SURFACE_RAISED 111A23、BORDER 1D2A36、TEXT_SECONDARY B8C4D0、ACCENT_SOFT 2E4457），5 个 Noto Sans SC（OFL-1.1）字体子集改为 **8bpp/kerning/400-500-600**（CAPTION 14 Medium、BODY 16 Regular、LABEL_BOLD 16 SemiBold、TITLE 22 SemiBold、H1 36 Medium，符号 `title_22`/`h1_36` 取代 `title_20`/`h1_32`）；字形/授权/生成脚本见 `components/core_ui/fonts/`，签名/行为/线程/资源见 [11-共享UI-Kit规范](11-共享UI-Kit规范.md)。
- **v1 控件视觉与状态**：按钮改 160×52 ACCENT 胶囊 + BG 文字（按下 OPA_80）；卡片 radius 24 + 1px BORDER + padding 20；列表间距 14；进度环 ACCENT_SOFT 轨道/ACCENT 指示/圆头；`nomi_status_kind_t` 追加 `READY`（`LV_SYMBOL_OK` + `"就绪"` + SUCCESS），ERROR 改 DANGER；头文件补齐 UI 任务/对象所有权/`user_ctx` 借用注释。公开函数签名未变。
- **`smoke` 测试 APP** 改为 Nocturne 圆屏 gallery：list 380×380，eyebrow `框架自检 · UI KIT`、H1 `诺米`、card 336×132（ring 92/6 + `62%`、`问候语` + greeting 22 SemiBold 单行省略）、胶囊 `点我` + `点击: N`、READY `组件就绪`；保留 `greeting` 配置、`on_config`、点击计数日志与 descriptor；仍不是产品 APP，也没有 Today/launcher/产品 APP。Today 的独立设计保留，后续按其设计实现，3e 未修改其色板/原型。
- **验证**：主机 CTest 18/18（`test_core_ui_theme` 2 函数：12 色/新字号/无效角色）、ASan/UBSan 18/18、Python 45（`test_ui_font_glyphs` 含 8bpp/kerning/新字体名/无旧文件/无绝对路径断言；新增 `test_ui_theme_contrast` 12 色 WCAG 配对）；目标镜像 **992352 字节/0xf2460**、factory 余量 84.23%、DIRAM 60.39%；ESP32-S3 真机最终固件 `075b1ce`（评审修复版，未擦除 NVS/data）重新刷写并复验 App version、PSRAM/CO5300/CST9217、`smoke activate ui_task=1`、`restored current=smoke`、`greeting already applied`、无 panic/WDT/错误；重启恢复；初始固件 `326545b` 记录 `tap count=1`（触摸路径未改）；`stack_hwm=1300`、`heap_free=7183592`、`psram_free=7005852`（较 3d 少 199840 字节，因 8bpp 字体经 `SPIRAM_RODATA` 映射；字体对象合计 357533 字节）、`flushes` 2→6。用户反馈“先目前这样……继续下一轮计划”（保留当前视觉继续后续，不声称最终美学冻结）。详见 07 §4 与 3e 计划。
- **未实现/后续**：运行时主题切换/Today 四风格（按 Today 设计实现）、Today 专用数字字体/天气图标/完整汉字集、启动器/系统页面 UI、多 APP 切换、按键 indev/手势、动画/滚动性能、网络/时间/天气、动作/控制面、管理中心、`core_log`、完整并发压力、2d-b 断电注入；`T-INT-UI-01`/`T-INT-APPSWITCH-01` 等仍为 planned/后续。3e 不声称 Today 或首期完成。

## 9.5 实现状态（4a，2026-12-31）

- **`core_time` 已实现并接入目标启动**：新增 `components/core_time` 与公开 `nomi/time.h`（§03 冻结类型/四个 API）；`time_calc.c` 纯 C 公历/星期/时区，`time_lunar.c` 离线固化农历 1899–2100 静态表（支持公历 1900–2100，含 1900 边界所需 1899 腊月；运行期不依赖 sxtwl/网络/文件），`time_service.c` 状态机/限流/线程锁/失败保留 RTC 有效时间，`time_config.c` 读取并监听 `core_config` 的 `timezone`；`app_sdk.h` 已转出 `nomi/time.h`（不包含 LVGL）。签名/行为见 03 §3 与 01 §4.1。
- **目标 SNTP 适配与限制**：`target/time_port_esp.c` 提供 `pool.ntp.org`/6h/30s 超时适配与网络就绪门控 `core_time_target_set_network_ready(bool)`。**4a 启动不初始化 SNTP**：真机发现无 TCP/IP 栈时直接 `esp_sntp_init()` 会在 lwIP `tcpip_callback` 断言/重启，已改为由 4b `core_net` 网络就绪后再初始化；本切片的目标验证仅覆盖 invalid/未同步状态、时区默认、启动/重启与无崩溃，真实 SNTP 成功/失败/网络恢复由 4b 验收。
- **验证**：主机 CTest **22/22**（`test_core_time_calc`/`lunar`/`service`/`config` 4 个新测试）、ASan/UBSan **22/22**、Python 45、门禁 5/5；目标镜像 **1061136 字节 / 0x103110**、factory 余量 `0x4fcef0`/83.13%、DIRAM 207441/341760（60.7%）；ESP32-S3 固件 `d6bc388`（NVS/data 未擦除）启动/重启日志 `nomi.time: timezone=Asia/Shanghai`/`started valid=0 synced=0 state=0`/`SNTP deferred until network ready`，`smoke`/App Shell 正常、无 panic/WDT/错误；`stack_hwm=1308`、`heap_free=7099320`、`psram_free=6927224`、`flushes=1`。详见 03 §3、07 §4 与 4a 计划。
- **未实现/后续**：真实 SNTP 成功/网络恢复（4b `core_net`）、WiFi/HTTP/TLS、`core_weather`、Today UI、启动器/系统页面、控制面、`core_log`、完整并发压力与 2d-b；`T-INT-TIME-01` 仍 planned/部分覆盖。本切片不声称 Today 或产品固件完成。

## 9.6 实现状态（4b，2026-12-31）

- **`core_net` 已实现**：`components/core_net` 提供公开 `nomi/net.h`（`core_net_wifi_state_t`/`core_net_status_t`/`core_net_http_get_t`、`core_net_get_status`/`core_net_http_get`）、`net_validate.c` 输入校验、`net_service.c` WiFi 状态机/退避/凭据内部 API/状态锁/网络事件回调、`net_http.c` 受控 GET 服务层，以及目标 `target/net_wifi_esp.c`（ESP-IDF WiFi STA、`WIFI_STORAGE_FLASH`、esp_timer 重试）和 `target/net_http_esp.c`（`esp_http_client` + `esp_crt_bundle` 证书校验、禁重定向、超时/大小上限）。`main` 在 `core_time_target_start()` 后、`core_ui_start()` 前启动 `core_net`，并以回调把网络就绪转给 `core_time_target_set_network_ready(bool)`；`core_net` 不直接依赖 `core_time`。
- **SDK 边界（API-19）**：`app_sdk.h` **不转出 `nomi/net.h`**，APP/SDK 无法直接访问网络客户端；Today 后续只能通过 `core_weather` 等 Core 服务取数。`core_net` 不在 `app_sdk` 的 REQUIRES 中。
- **验证**：主机 CTest **25/25**（新增 `test_core_net_validate`/`service`/`http`）、ASan/UBSan 25/25、Python 45、门禁 5/5；目标镜像 1769840 字节、DIRAM 242833/341760（71.05%）。目标无凭据启动 `0dddad0` 验证 `configured=0`/SNTP 延迟/不崩溃；本地测试 WiFi 下临时未提交自测验证 GOT_IP→SNTP 成功→HTTPS 200（临时 `https://www.example.com/` 端点，非产品路由）、清除凭据后 `UNCONFIGURED`/保留 RTC 有效时间且 `synced=false`、重写凭据重连并在 60 s 限流后重新同步；干净固件 `73d29ac` 启动/重启 `configured=1` 自动重连并 `SNTP sync ok`、`smoke` 正常、无 panic/WDT/错误；设备未擦除 NVS/data，凭据不提交/不打印。详见 03 §4、07 §4 与 4b 计划。
- **未实现/后续/限制**：控制面、Today UI、启动器/系统页面、`core_log`、完整并发压力与 2d-b 未实现；错误密码、TLS 证书校验失败/时间无效拒绝、超时竞态、AP 不可达/断网自动重连与再同步的设备验证未覆盖；`T-INT-NET-01`/`T-INT-TIME-01` 按真实证据保持部分覆盖。`core_weather` 已由 4c 实现（见 §9.7）。本切片不声称天气/控制面/产品固件完成。

## 9.7 实现状态（4c，2026-12-31）

- **SDK 转出与 wrapper**：`app_sdk.h` 已转出 `nomi/weather.h`（保持 LVGL-free），新增 `app_weather_subscribe(app_ctx_t *ctx, core_weather_cb_t cb, void *user_ctx, core_weather_sub_t *sub)` 与 `app_weather_unsubscribe(core_weather_sub_t *sub)`；无效 ctx/回调/句柄返回 `ESP_ERR_NOMI_VALIDATION`，经真实 `core_weather` service/scope 验证订阅回调在 UI 作用域投递与退订；`app_ctx_t` 私有 scope 结构不变；`nomi/net.h` 仍不转出，APP 不能直接发网络请求。
- **Core 实现**：`components/core_weather` 提供 `nomi/weather.h`、缓存/提供方/状态机/配置/订阅与 `target/weather_task_esp.c`；`main` 在 `core_net_target_start()` 后、`core_ui_start()` 前启动天气，`weather` 任务 8192/3/0 并订阅 TWDT（全局 TWDT 15 s 校准，见 01 ARC-29）。`weather_units` 展示层转换未实现，快照/缓存统一 °C/km/h；`T-UNIT-WEATHER-01` 已实现，`T-INT-WEATHER-01` 按设备实际覆盖保持部分。详见 03 §6.2、05 §6、07 §4/§5。
- **验证**：主机 CTest **30/30**（新增 `test_core_weather_parse`/`provider`/`service`/`config`，扩展 `test_core_ui_scope`/`test_core_weather_service`/`test_app_sdk`），ASan/UBSan **30/30**、Python 45、门禁 5/5；目标镜像 **1789920 字节 / 0x1b4fe0**（factory 余量 `0x44b020`/72%）、DIRAM **260913/341760（76.34%）**；ESP32-S3 真机（`4e1b578`，未擦除 NVS/data）真实 Open-Meteo 与腾讯成功、缓存跨重启加载、默认位置不请求、`weather` 栈高水位 2628/8192（抓取后）、无 panic/WDT/错误；证据见 07 §4。
- **未实现/后续/限制（4c 当时）**：Today UI、控制面、`core_log`、动作执行、启动器/系统页面、完整并发压力与 2d-b 未实现；自动回退/强制 provider 失败/TLS 负向/断网/时间无效等待/定时刷新/退避/手动刷新合并的设备负向路径未验证；`T-INT-WEATHER-01` 保持 `planned`/部分覆盖，不声称完整天气集成或产品固件完成。Today 后续已由独立切片实现，见 §9.8。

## 9.8 实现状态（Today，2026-12-31）

- **实现与注册**：`components/apps/today/` 已实现首期产品 APP：`today_model.c`/`today_settings.c`（纯 C 视图模型/3 字段 schema）、`today_view.c`（LVGL 9.4 布局/增量更新/矢量天气图标）、`today_app.c`（Descriptor/生命周期/timer/配置读取/天气订阅）。`main/app_registry.c` 只登记 `&today_app`；`smoke` 作为历史测试组件保留但不注册；临时 `main/target_selfcheck.c` 已删除。`app_shell` 在无有效 current 时启动显示启动器（2027-01-01 起临时 bring-up 已移除；旧 `current=smoke` 按无效 current 清理）；启动器/系统页面 UI 已由 Shell 首期实现（见 §9.9）。
- **Descriptor/配置**：`today_app` 为 `id="today"`、`version="1.0.0"`、`name_zh/name_en="Today"`、`icon=NULL`、`default_order=10`、`default_enabled=true`、`settings_version=1`、3 字段（`clock_style` enum 4 选项默认 `classic`、`show_seconds` bool 默认 true、`show_lunar` bool 默认 true）、`actions=NULL/0`。schema 静态存储于 `today_settings_items[]`；Today 只通过 `app_config_get_*` 读值和 `on_config(ctx)` 刷新，不写配置/自有存储，不调用网络/控制面/存储写 API。
- **运行契约**：`activate` 校验 root，读取 Today/核心配置与天气快照，创建 view、1 Hz LVGL timer（失败清理并返回 `NO_MEM`），在 UI 任务订阅天气（失败仅 warning，时间/农历继续），立即刷新；`deactivate` 删除 timer、退订、销毁 view（不删 root）；`on_config` 重读配置并刷新；`timer` 检查 `core_config_get_core_generation()` 并刷新时间/农历/天气模型；天气回调经激活作用域在 UI 任务投递，晚到回调在 `active=false` 时忽略。Today 不创建任务，所有 LVGL 调用在 UI 任务，所有对象为 root 后代（42 个对象）；单位换算（°C/°F、km/h/mph）在 Today 展示层完成，Core 快照/缓存仍为 SI。
- **私有资源与 Core 依赖（2027-01-01 收口）**：9 个 Today 私有 Noto Sans SC 8bpp/不压缩/预生成字体（无运行时缩放；新增 `today_value_34` 34px 温度字体，`today_value_40` 保留历史生成物但当前视图不引用；`today_small_20` 额外覆盖 418 个常用中国省市/行政区划位置名字形）与 14 种 44px 矢量天气图标（13 条件含 `UNKNOWN` + 占位），不修改 `core_ui` 共享字体/主题；运行时位置名仅在其全部字符可渲染时显示，否则省略以避免缺字方框；使用 `core_weather_snapshot_t` 新增的 `has_humidity`/`has_wind_speed` 区分缺失与合法 0。单位迁入底部标签（湿度 %/风速 km/h|mph 等）、湿度/风速数值只留数字，保留两根竖分隔线（对象仍 42）；日期/农历/时钟/下半区/三栏几何位于 r=190 安全圆内，常见中文农历完整、长闰月/长位置/长状态单行省略。`core_ui` 目标显示修复 CO5300 RGB565 字节序（flush 逐像素 `bswap16`），不引入 Today 专属分支。详见 01 §3.7、03 §2.1/§6.2。
- **验证与限制（2027-01-01 收口）**：主机 CTest **31/31**（`test_today_model` 8 函数含标签矩阵、重复生命周期/订阅循环）、ASan/UBSan **31/31**、Python **47**（`test_today_assets` 新增 9 字体与 `today_layout.h` 安全圆/极端值/分隔线几何回归）；目标构建无 warning/error。设备 16 张视觉矩阵（四样式/状态/显隐/中英文/英制/极端值）objects=42 并经用户确认，100 次 Today 激活/停用 + 10 次失败 APP 回退通过（ui_stack_hwm 1080–1152、无 panic）；清 WiFi 凭据离线重启后 Today 用 RTC 时间/农历与缓存显示 `离线 · 更新于 12:18`，恢复凭据后 SNTP/天气恢复；30 分钟长跑与最终干净固件统计见计划 Execution Results 与 07 §4。控制面/管理中心、动作线程、`core_log`、完整离线与 CPU/功耗未完成；启动器/系统页面 UI 与多 APP 切换已由 2027-01-01 Shell 首期实现（见 §9.9）；`T-TODAY-08/12/15` 已 implemented，`T-TODAY-09` 由 Shell 首期证据更新，`T-TODAY-10/11/13` 保持 planned/部分，`T-INT-UI-01` 仍非完整通过，逐项状态见 `docs/design/traceability/today.csv`。

### 9.9 Shell 首期实现状态（2027-01-01）

- [12-启动器与系统页面与本地控制设计](12-启动器与系统页面与本地控制设计.md) v1.0 与 [ADR-0005](adr/0005-系统页面与本地显示电源控制.md) 已获用户确认（方案 B + 左右边缘手势）并按计划实现（提交 `cf8afbc`/`96dd71c`/`6950496`/`ce4b7e0`/`2bad24c`）。
- `app_shell`：`APP_SHELL_FOREGROUND_SYSTEM` 三态、RAM 返回目标与来源（`NONE`/`APP`/`LAUNCHER`）、`app_shell_system_back()`（from APP 回目标，目标被禁用/激活失败统一回启动器；from LAUNCHER 保留返回目标）、`app_shell_return_app_id()`、`app_shell_system_origin()`；`app_shell_activate()` 清导航状态；`set_enabled(false)` 清对应目标；无有效 current 时启动到启动器。**旧目标 bring-up（无 current 自动激活首可见 APP）已移除**，`main/app_registry.c` 仅登记 `&today_app`。
- Shell UI：`main/app_shell/src/shell_ui.c`（启动器/系统首页/控制中心/设置/语言/自动熄屏/应用管理/电源/确认页；左右 32px 边缘手势条带、水平阈值 60px、`LV_OBJ_FLAG_PRESS_LOCK`；全屏唤醒层，首次唤醒触摸被消费且不触发按钮/手势；无 Today 特判；系统页面不属 Registry）与纯 C `shell_control.c`。核心配置 schema v3（`display_brightness`/`screen_off_timeout`，R1 字母前缀值）。
- 核心：`core_board`（共享 I²C port 1，GPIO14 SCL/GPIO15 SDA，单例懒初始化，`core_ui` 触摸与 `core_power` AXP2101 共用）与 `core_power`（`core_power_init()` 非致命、`core_power_shutdown_available()`、`core_power_shutdown()` 读改写 reg 0x10 bit0、`core_power_restart()` 调 `esp_restart()`；不转出 App SDK），`core_ui` 新增显示亮度/电源与触摸活动 API（仅 Shell/私有，UI 任务）。启动顺序：`core_power_init()` 在天气启动后、`core_ui_start()` 前；UI 线程钩子内 `shell_ui_start()`，每帧 `app_shell_process_ui()` + `shell_ui_tick()`。
- 验证：主机 CTest **34/34**、ASan/UBSan **34/34**、Python **47**；最终干净固件 sha256 `ba67db252f35b148092295309625f68680db1eeb0d3d1e63ebdb8ee9c30ca0cf`、镜像 2,315,488 字节/`0x2354e0`（factory 余量 63%）、DIRAM `261297/341760`（76.46%），启动/重启无 panic/WDT/ERROR；Task 6 通过临时多 APP 固件取得 16 张视觉矩阵并经用户确认、真实触摸清单由用户确认全部通过、50 次熄屏/唤醒与 50 个 Today→启动器→系统周期资源压力无异常；临时固件/钩子全部删除。共享字体字形 223→275（新增 52 字符）。未完成：控制面/管理中心/`core_log`/动作工作线程/完整离线矩阵/CPU 功耗。证据详见 07 §4 与计划 Execution Results；Rulings R1（enum 字母前缀）、R2（回绕示例）、R3（data 分区临时采集损坏后经批准仅格式化 data，NVS/WiFi 保留）。

## 10. 需求追溯

| 需求 | 本规格条款 |
| --- | --- |
| FR-APP-01/02/14/15 | SDK-01/02/04/18 |
| FR-APP-03/04/05/06 | SDK-08/09/21/22/23/25、01 ARC-20/22 |
| FR-APP-07/08/09/10/11 | SDK-07/20/24/26、01 ARC-09/10 |
| FR-APP-12/13/16/17 | SDK-10/12/13/14/24、01 ARC-11/12 |
| FR-CFG-01..08 | SDK-04/11/12/14/15/16/17、03 §5 |
| FR-APP-05/06、FR-STANDALONE-15（Shell 首期部分） | [12](12-启动器与系统页面与本地控制设计.md) SHELL-01/02/03/05/08、ADR-0005、SDK-31/32（已实现并完成 Task 6 验证） |
| NFR-02/03/04 | SDK-29、ARC-01/02/32/34 |
