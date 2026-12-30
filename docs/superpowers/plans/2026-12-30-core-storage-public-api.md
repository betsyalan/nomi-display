# core_storage 公共 APP 文件 API 与路径/配额 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-30），按 `executing-plans` 本地内联执行并完成（2026-12-30）；结果见提交历史与最终验证报告。
> 最终评审更正（2026-12-30）：本计划初稿中“先恢复目标，再检查 `len <= 64 KiB`”与“配额/空间/目录失败时不得创建目标或 `.tmp`”两处表述不够精确；已按实际实现与 03/05 现行为更正：`len > 64 KiB` 在恢复目标之前返回 `QUOTA`；其余长度先恢复目标再统计/检查配额、全局空间与目录；恢复产生的主文件/清理效果在后续检查失败后保留，而这些检查本身不执行新写入、不创建新的 `.tmp`。历史任务提交不回改。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定 `executing-plans` 本地内联执行；计划确认后才执行。

**Goal:** 实现 03 §7.1 的 `core_storage_read_file`、`core_storage_write_file_atomic`、`core_storage_delete_file` 三个公共 APP 文件 API，以及 host 可测的 app_id/rel_path 校验、app 注册检查、目录创建、配额与全局剩余空间检查；错误码与 03/05/07 对齐。

**Architecture:** 在 `nomi/storage.h` 声明 03 §7.1 的公共 API；在 `storage_internal.h` 中扩展文件系统后端（`dir_stats`/`ensure_dir`/`free_space`）和运行时配置（工作缓冲 + app 注册回调）。`storage_path.c` 负责纯路径校验/构造，`storage_app_api.c` 负责公共 API、恢复、删除和配额检查，复用 2a 的受管文件层；测试使用内存假后端与故障注入。ESP-IDF/FATFS/FreeRTOS/真实挂载、App SDK 封装、JSON/core_config 不在本计划。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang 或 GCC、现有 Python 3 设计门禁。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §1.2/§7.1/§7.2、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §2/§3/§7、[07-测试与验收规范](../../design/07-测试与验收规范.md) §3 的 `T-UNIT-PATH-01`；前序计划 [受管文件主机基础](2026-12-30-core-storage-managed-files.md) 与 [评审遗留项修复](2026-12-30-core-storage-followups.md)。

## Scope

本计划是原顺序 2 的第 2 个主机切片，交付 03 §7.1 的三个公共 API、路径/配额逻辑和目录元数据后端契约：

- app_id 格式与注册校验、`state`/`cache` 区域、相对路径规则和保留名拒绝。
- `read_file`：首次访问恢复、按 API-03 的输入/输出长度与缓冲不足语义返回数据。
- `write_file_atomic`：复用受管文件原子写，写入前恢复、目录创建、单文件/每 APP/全局空间检查。
- `delete_file`：删除主文件及 `.tmp`/`.bak`/`.corrupt` 受管变体。
- 主机测试与设计/追溯同步。

**不包含**：ESP-IDF/VFS/FATFS 真实后端、FreeRTOS 锁与挂载状态、目标板/断电测试、App SDK `app_storage_*` 封装、JSON/core_config、公共 API 之外的 Core 服务、管理中心。真实后端由 2d 提供；App SDK 的“APP 只能传自己的 app_id”归属隔离仍由后续 `app_sdk` 封装/评审保证；本层按 03 §7.1 接受任意已注册 app_id。

## Global Constraints

- 只使用 C11 与 C 标准库；主机测试不依赖 ESP-IDF、网络、第三方 C 库或真实磁盘。
- CMake ≥3.20、CTest、Clang 或 GCC；所有主机 C 目标启用 `-Wall -Wextra -Werror -UNDEBUG`。
- `components/core_storage/include/nomi/storage.h` 的三个函数签名、`core_storage_area_t` 与 03 §7.1 完全一致；不增加公共参数/返回值。
- 只使用既有 `ESP_OK`/`ESP_ERR_NOMI_*`；不新增错误码。无配置时返回 `ESP_ERR_NOMI_NOT_READY`；参数/格式/路径错误返回 `ESP_ERR_NOMI_VALIDATION`；未注册 app_id 返回 `ESP_ERR_NOMI_NOT_FOUND`。
- 公共实现使用配置时提供的工作缓冲区（≥64 KiB）完成恢复/读回，不调用 `malloc`；受管层无全局状态不变，公共 API 的运行时配置是唯一静态状态。当前不实现并发/重入保护（目标FreeRTOS 计划负责）。
- 路径只由核心构造：`/data/apps/<app_id>/<state|cache>/<rel_path>`；不得直接调用 VFS/FATFS，不得接受绝对路径、`.`/`..`、空段、非法字符或保留名 `config.json`。
- 配额参数（05 §3.2）：单文件 ≤64 KiB；每 APP `state`+`cache` 物理文件合计 ≤256 KiB、文件数 ≤64；`/data` 写入前保留 ≥64 KiB 剩余空间。
- 受管文件层行为保持不变：写前恢复、`.tmp` → `.bak` 恢复优先级、`.tmp` 失败清理、`.corrupt` 保留、`data`/`verify_buf` 非重叠、后端错误不误判为内容无效。
- TDD：每个任务先写失败测试并运行看到 RED，再写最小实现；不得删除/放宽断言。每任务结束跑完整 CTest；完成前跑 Python 门禁测试、完整设计门禁与 ASan/UBSan。
- 设计同步：Task 4 更新 03/05/07、`storage.csv`、入口/状态文档与本计划状态；不改变其他计划或图示。
- `build/` 忽略；不提交构建产物、秘密或本机凭据；用户可见文档中文。

## Spec Decisions Requiring Confirmation

以下四项会随本计划在 Task 4 同步到 03/05/07；评审确认本计划即确认这些决定：

1. **运行时配置与应用注册接口**：新增内部 `core_storage_configure(const core_storage_config_t *)`（不在 `nomi/storage.h` 公共面），配置包含后端、调用方提供的 ≥64 KiB 工作缓冲、`bool (*app_registered)(const char *, void *)` 及上下文的回调。公共 API 只检查该回调，不依赖 `main/app_registry.c`、`app_sdk` 或具体 APP id；真实 App Shell 在 2d/后续计划把 `app_registry` 绑定到该回调。未配置返回 `NOT_READY`，格式错误返回 `VALIDATION`，格式合法但未注册返回 `NOT_FOUND`。归属隔离仍由后续 `app_sdk` 保证（本层不能知道调用者身份）。代价：若以后需要按调用者归属拒绝，需由 App SDK 层提供身份上下文，而不是本层签名。
2. **配额按物理驻留统计**：每 APP 的 `state`+`cache` 配额统计目录下**全部实际文件**（含 `.bak`、`.corrupt`、残留 `.tmp`，但不含目录本身）；`write` 在格式/参数/注册校验后先检查 `len <= 64 KiB`（`len > 64 KiB` 在恢复目标之前返回 `QUOTA`；该长度检查不依赖已恢复状态），其余长度先恢复目标文件，再检查 `当前文件数 + 1 <= 64`、`当前字节数 + len <= 256 KiB`。恢复在统计/检查之前执行，其已产生的文件变化在后续检查失败后保留。`+1`/`+len` 为本次受管写将创建的临时文件预留；这保证任何时刻（含写中）不超过物理配额。全局剩余空间检查要求 `free_space("/data") >= len + 64 KiB`（临时文件和 64 KiB 安全余量）。`config.json`/天气缓存不在 APP 配额内，其全局空间检查由后续实现接入；本计划只对 APP 写路径执行全局检查。代价：若 05 原意是只按逻辑 APP 文件或写入后最终状态统计，备份/临时文件可能导致更早的 `QUOTA` 拒绝；需要改为逻辑统计则必须调整本决策、测试和 05。
3. **路径与读写删语义**：`config.json` 作为任意路径段都视为保留名并返回 `VALIDATION`（比只拒绝 app 根的 `config.json` 更保守，确保满足 API-31 的字面保护）；`read` 的 `*inout_len` 输入为容量、成功写回实际长度、容量不足返回 `BUFFER_TOO_SMALL` 并写回所需长度（03 API-03），零长度文件允许非 NULL 缓冲与容量 0；`delete` 删除主文件及 `.tmp`/`.bak`/`.corrupt` 四个变体，至少存在一个则返回 `OK`，全部不存在返回 `NOT_FOUND`，任一后端删除错误原样返回。代价：拒绝 `state/config.json` 等原本不指向核心配置的路径；若需要允许该名字，需放宽保留名规则并调整测试/03。
4. **工作缓冲与无堆分配**：公共 API 通过 `core_storage_configure` 接收由调用方拥有的 ≥64 KiB 工作缓冲，所有恢复/读回复用该缓冲；配置无效时返回 `VALIDATION` 且保留先前有效配置。工作缓冲由测试静态数组提供，目标层由 App Shell/目标计划选择内存位置（如 PSRAM），本计划不放入内部 RAM 的静态大数组。代价：调用方必须提供并保持 64 KiB 缓冲；配置后不能并发调用同一实例（目标层需锁）。

## Review Focus

1. **路径隔离与边界** — 只有符合 `[a-z][a-z0-9_]{0,23}` 的 app_id、合法 `state`/`cache` 区域和 `rel_path` 才能生成 `/data/apps/...` 路径；`..`、`.`、绝对/空路径、空段、非法字符、超过 4 段、单段 >64、总长 >160、任何 `config.json` 段都必须拒绝，错误为 `VALIDATION`，且不触碰磁盘。由 Task 1 的路径测试与 Task 2/3 的公共 API 无效参数用例覆盖。
2. **配额与全局空间** — 单文件 >64 KiB、每 APP state+cache 物理文件（含 `.bak`/`.corrupt`/`.tmp`）字节或文件数超过 256 KiB/64、`/data` 剩余不足 `len+64 KiB` 分别返回 `QUOTA`/`QUOTA`/`STORAGE_FULL`；恢复目标后再配额统计；失败不改主文件。由 Task 3 的 `test_write_rejects_invalid_args_and_single_file_limit`、`test_write_total_quota_includes_managed_files`、`test_write_file_count_quota`、`test_write_global_reserve_and_backend_errors` 覆盖。
3. **app 注册与运行时配置** — 未配置返回 `NOT_READY`；未注册 app 返回 `NOT_FOUND`；非法 app_id 返回 `VALIDATION`；无效 configure 不覆盖先前有效配置；应用回调只依赖注入，不依赖 app_registry/具体 APP。由 Task 2 的 `test_requires_configure`、`test_configure_validates_and_preserves_previous`、`test_app_registration_gates_public_api` 覆盖。
4. **读/删与恢复语义** — 读先按受管层恢复（主文件有效清理 `.tmp`；无主时 `.tmp` 优先于 `.bak`）；缓冲不足写回所需长度；零长度文件可读；删除清理四个变体并保留其他文件；删除缺失返回 `NOT_FOUND`，后端错误传播。由 Task 2 的 `test_read_copies_and_checks_capacity`、`test_read_missing_zero_length_and_invalid_args`、`test_read_recovers_managed_file`、`test_delete_removes_all_managed_variants`、`test_delete_missing_backup_only_and_backend_error` 覆盖。
5. **受管写/后端错误传播** — `write` 复用 2a 的原子写并在写前恢复；`dir_stats` 缺失目录视为零、其他后端错误传播；`ensure_dir`/`free_space` 错误不产生新文件；工作缓冲、无堆分配、已有 42 个受管测试不回归。由 Task 2/3 测试与完整 CTest 覆盖。

## File Structure

- Create `components/core_storage/include/nomi/storage.h` — 03 §7.1 公共 APP 文件 API 声明。
- Modify `components/core_storage/private_include/nomi/storage_internal.h` — 公共头包含、运行时配置/常量、三个元数据后端操作、路径辅助函数。
- Create `components/core_storage/src/storage_path.c` — app_id/rel_path 校验与目录/文件路径构造。
- Create `components/core_storage/src/storage_app_api.c` — `core_storage_configure`、公共读/写/删、app 注册检查、删除变体与配额/全局空间判断。
- Modify `tests/host/fake_storage_backend.h`、`tests/host/fake_storage_backend.c` — 新后端操作、故障注入、可配置剩余空间。
- Create `tests/host/test_core_storage_path.c` — 路径边界与构造测试。
- Create `tests/host/test_core_storage_app.c` — 配置、注册、读、删、写、配额测试。
- Modify `tests/host/CMakeLists.txt` — 增加 core_storage 公共 include 路径与两个主机测试目标。
- Modify `docs/design/03-Core服务接口规范.md` — §7.1 读写删/错误序，§7.2 configure/后端/配额契约。
- Modify `docs/design/05-数据与存储格式规范.md` — §3.1 保留名/目录，§3.2 物理配额与全局预留实现规则。
- Modify `docs/design/07-测试与验收规范.md` — TEST-01 主机测试列表与 T-UNIT-PATH-01 覆盖说明。
- Modify `docs/design/traceability/storage.csv`、`docs/design/traceability/README.md` — T-UNIT-PATH-01 状态/测试文件与仍缺目标项说明。
- Modify `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md` — 2b 计划入口、完成状态与测试计数。
- Modify 本计划头 — 仅完成时更新执行状态与最终评审校正。

不创建 ESP-IDF 组件 `CMakeLists.txt`、`main/`、`apps/` 或任何真实文件系统后端。

---

### Task 1: 公共头声明与路径规则基础

**Files:**
- Create: `components/core_storage/include/nomi/storage.h`
- Modify: `components/core_storage/private_include/nomi/storage_internal.h`
- Create: `components/core_storage/src/storage_path.c`
- Create: `tests/host/test_core_storage_path.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Consumes: `core_common` 的 `esp_err_t`/`ESP_ERR_NOMI_VALIDATION`；现有 `TEST_ASSERT` 与 CMake 主机测试函数。
- Produces: `core_storage_area_t` 及 03 §7.1 的三个公共函数声明；内部 `core_storage_app_id_valid`、`core_storage_rel_path_valid`、`core_storage_build_area_path`、`core_storage_build_app_path`。公共函数定义与运行时配置留给 Task 2/3。

- [ ] **Step 1: 加公共头、路径辅助声明、CMake 目标和失败测试**

创建 `components/core_storage/include/nomi/storage.h`：

```c
#ifndef NOMI_STORAGE_H
#define NOMI_STORAGE_H

#include <stddef.h>

#include "nomi/errors.h"

typedef enum {
    CORE_STORAGE_AREA_STATE = 0, /* /data/apps/<app_id>/state/ */
    CORE_STORAGE_AREA_CACHE      /* /data/apps/<app_id>/cache/ */
} core_storage_area_t;

esp_err_t core_storage_read_file(const char *app_id, core_storage_area_t area,
                                 const char *rel_path, void *buf, size_t *inout_len);
esp_err_t core_storage_write_file_atomic(const char *app_id, core_storage_area_t area,
                                         const char *rel_path, const void *data, size_t len);
esp_err_t core_storage_delete_file(const char *app_id, core_storage_area_t area,
                                   const char *rel_path);

#endif
```

在 `components/core_storage/private_include/nomi/storage_internal.h` 增加 `#include <stdbool.h>`、`#include "nomi/storage.h"`，并声明：

```c
bool core_storage_app_id_valid(const char *app_id);
bool core_storage_rel_path_valid(const char *rel_path);
esp_err_t core_storage_build_area_path(const char *app_id, core_storage_area_t area,
                                       char *out, size_t out_size);
esp_err_t core_storage_build_app_path(const char *app_id, core_storage_area_t area,
                                      const char *rel_path, char *out, size_t out_size);
```

在 `tests/host/CMakeLists.txt` 的 `target_include_directories` 加入：

```cmake
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_storage/include
```

并在现有目标后加入：

```cmake
nomi_add_host_test(test_core_storage_path
  test_core_storage_path.c
  ../../components/core_storage/src/storage_path.c)
```

创建 `tests/host/test_core_storage_path.c`：

```c
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "nomi/storage.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

static int test_app_id_rules(void)
{
    const char *valid[] = {"a", "today", "app_1", "a23456789012345678901234"};
    const char *invalid[] = {NULL, "", "Today", "1app", "app-id", "app.id", "app/id",
                             "a234567890123456789012345"};
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
        TEST_ASSERT(core_storage_app_id_valid(valid[i]));
    }
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        TEST_ASSERT(!core_storage_app_id_valid(invalid[i]));
    }
    return 0;
}

static int test_rel_path_accepts_valid_boundaries(void)
{
    const char *valid[] = {"file", "a/b", "a/b/c/d", "A-z_0.9", "..name", ".hidden",
                           "myconfig.json"};
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i) {
        TEST_ASSERT(core_storage_rel_path_valid(valid[i]));
    }
    char seg64[65];
    memset(seg64, 'a', 64);
    seg64[64] = '\0';
    TEST_ASSERT(core_storage_rel_path_valid(seg64));
    char s40[41];
    char s37[38];
    memset(s40, 'a', 40);
    s40[40] = '\0';
    memset(s37, 'b', 37);
    s37[37] = '\0';
    char path160[161];
    int written = snprintf(path160, sizeof path160, "%s/%s/%s/%s", s40, s40, s40, s37);
    TEST_ASSERT(written == 160);
    TEST_ASSERT(core_storage_rel_path_valid(path160));
    return 0;
}

static int test_rel_path_rejects_bad_syntax(void)
{
    const char *invalid[] = {NULL, "", "/a", "a/", "a//b", ".", "..", "a/./b",
                             "a/../b", "a/b/c/d/e", "a b", "a\\b", "a$b", "a:b"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        TEST_ASSERT(!core_storage_rel_path_valid(invalid[i]));
    }
    char seg65[66];
    memset(seg65, 'a', 65);
    seg65[65] = '\0';
    TEST_ASSERT(!core_storage_rel_path_valid(seg65));
    return 0;
}

static int test_rel_path_rejects_reserved_and_length(void)
{
    const char *reserved[] = {"config.json", "a/config.json", "a/config.json/b",
                              "config.json/x"};
    for (size_t i = 0; i < sizeof(reserved) / sizeof(reserved[0]); ++i) {
        TEST_ASSERT(!core_storage_rel_path_valid(reserved[i]));
    }
    char s64[65];
    char s29[30];
    memset(s64, 'a', 64);
    s64[64] = '\0';
    memset(s29, 'b', 29);
    s29[29] = '\0';
    char path161[162];
    int written = snprintf(path161, sizeof path161, "%s/%s/%s/d", s64, s64, s29);
    TEST_ASSERT(written == 161);
    TEST_ASSERT(!core_storage_rel_path_valid(path161));
    return 0;
}

static int test_build_paths(void)
{
    char path[CORE_STORAGE_MANAGED_PATH_MAX];
    char area[CORE_STORAGE_MANAGED_PATH_MAX];
    char tiny[8];
    TEST_ASSERT(core_storage_build_area_path("today", CORE_STORAGE_AREA_STATE, area,
                                             sizeof area) == ESP_OK);
    TEST_ASSERT(strcmp(area, "/data/apps/today/state") == 0);
    TEST_ASSERT(core_storage_build_area_path("custom", CORE_STORAGE_AREA_CACHE, area,
                                             sizeof area) == ESP_OK);
    TEST_ASSERT(strcmp(area, "/data/apps/custom/cache") == 0);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a/b.txt",
                                            path, sizeof path) == ESP_OK);
    TEST_ASSERT(strcmp(path, "/data/apps/today/state/a/b.txt") == 0);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_CACHE, "f", path,
                                            sizeof path) == ESP_OK);
    TEST_ASSERT(strcmp(path, "/data/apps/today/cache/f") == 0);
    TEST_ASSERT(core_storage_build_area_path(NULL, CORE_STORAGE_AREA_STATE, path,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_area_path("today", (core_storage_area_t)7, path,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_area_path("today", CORE_STORAGE_AREA_STATE, NULL,
                                             sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "bad path",
                                            path, sizeof path) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a", tiny,
                                            sizeof tiny) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_build_app_path("today", CORE_STORAGE_AREA_STATE, "a", NULL,
                                            0) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_app_id_rules", test_app_id_rules},
        {"test_rel_path_accepts_valid_boundaries", test_rel_path_accepts_valid_boundaries},
        {"test_rel_path_rejects_bad_syntax", test_rel_path_rejects_bad_syntax},
        {"test_rel_path_rejects_reserved_and_length",
         test_rel_path_rejects_reserved_and_length},
        {"test_build_paths", test_build_paths},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_storage_path\n");
    return 0;
}
```

- [ ] **Step 2: 运行主机测试观察 Task 1 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`

Expected: CMake 配置失败，报告找不到 `../../components/core_storage/src/storage_path.c`；先不要创建实现。

- [ ] **Step 3: 实现路径校验与构造**

创建 `components/core_storage/src/storage_path.c`：

- `core_storage_app_id_valid`：非 NULL；长度 1..24；首字符 `[a-z]`，其余 `[a-z0-9_]`。
- `core_storage_rel_path_valid`：非 NULL、非空、`strlen <= 160`；按 `/` 分段，段数 1..4；不得有空段；每段 1..64 字节且字符仅为 `[A-Za-z0-9._-]`；段不得为 `.`、`..` 或 `config.json`；不接受绝对路径、连续 `/`、末尾 `/`。
- `core_storage_build_area_path`：验证 app_id 与 area（仅 `STATE`/`CACHE`），输出 `/data/apps/<app_id>/<state|cache>`；`out` 非 NULL、容量足够，否则返回 `ESP_ERR_NOMI_VALIDATION`；不得堆分配。
- `core_storage_build_app_path`：验证 app_id、area、rel_path 与输出缓冲，输出 `/data/apps/<app_id>/<state|cache>/<rel_path>`；使用固定长度检查而非截断；任何非法/不足返回 `ESP_ERR_NOMI_VALIDATION`。
- 使用 `snprintf` 或等价长度计算；不访问文件系统、不修改输入、不新增全局状态。

- [ ] **Step 4: 运行主机测试观察 Task 1 GREEN**

Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_path`

Expected: `100% tests passed, 0 tests failed out of 5`；`test_core_storage_path` 输出 `OK: test_core_storage_path`，路径测试 5 个函数全部通过。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/include/nomi/storage.h components/core_storage/private_include/nomi/storage_internal.h components/core_storage/src/storage_path.c tests/host/test_core_storage_path.c tests/host/CMakeLists.txt
git commit -m "feat: add core_storage public header and path validation"
```

---

### Task 2: 运行时配置、应用注册、公共读取与删除

**Files:**
- Modify: `components/core_storage/private_include/nomi/storage_internal.h`
- Modify: `components/core_storage/src/storage_path.c`（如路径辅助实现随本任务完善）
- Create: `components/core_storage/src/storage_app_api.c`
- Modify: `tests/host/fake_storage_backend.h`
- Modify: `tests/host/fake_storage_backend.c`
- Create: `tests/host/test_core_storage_app.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1 的路径辅助与 `nomi/storage.h`；2a 的 `core_storage_managed_load` 与后端；`core_storage_backend_t`。
- Produces: `CORE_STORAGE_APP_FILE_MAX=65536`、`CORE_STORAGE_APP_QUOTA_BYTES=262144`、`CORE_STORAGE_APP_QUOTA_FILES=64`、`CORE_STORAGE_DATA_RESERVE_BYTES=65536`；后端新增 `dir_stats`/`ensure_dir`/`free_space`；`core_storage_config_t` 与 `core_storage_configure`；公共 `core_storage_read_file`、`core_storage_delete_file`。`core_storage_write_file_atomic` 留到 Task 3。

- [ ] **Step 1: 扩展头/假后端并写配置、读取、删除失败测试**

在 `storage_internal.h` 增加：

```c
#define CORE_STORAGE_APP_FILE_MAX 65536u
#define CORE_STORAGE_APP_QUOTA_BYTES (256u * 1024u)
#define CORE_STORAGE_APP_QUOTA_FILES 64u
#define CORE_STORAGE_DATA_RESERVE_BYTES (64u * 1024u)

typedef bool (*core_storage_app_registered_fn_t)(const char *app_id, void *ctx);
```

在 `core_storage_backend_t` 末尾增加：

```c
    esp_err_t (*dir_stats)(void *ctx, const char *path, size_t *out_bytes,
                           size_t *out_files);
    esp_err_t (*ensure_dir)(void *ctx, const char *path);
    esp_err_t (*free_space)(void *ctx, const char *path, size_t *out_free_bytes);
```

在 `storage_internal.h` 增加：

```c
typedef struct {
    const core_storage_backend_t *backend;
    uint8_t *work_buf;
    size_t work_buf_size;
    core_storage_app_registered_fn_t app_registered;
    void *app_registered_ctx;
} core_storage_config_t;

esp_err_t core_storage_configure(const core_storage_config_t *config);
```

后端三种新操作契约：`dir_stats` 递归统计 `path` 下普通文件的总字节数和文件数（包括 `.bak`/`.corrupt`/`.tmp`），目录不存在返回 `ESP_ERR_NOMI_NOT_FOUND`；`ensure_dir` 递归创建目录（已存在返回 OK）；`free_space` 返回 `path` 所在文件系统的剩余字节数。

在 `tests/host/fake_storage_backend.h` 的 `fake_storage_op_t` 末尾追加：

```c
    FAKE_STORAGE_OP_DIR_STATS,
    FAKE_STORAGE_OP_ENSURE_DIR,
    FAKE_STORAGE_OP_FREE_SPACE
```

在 `fake_storage_backend_t` 增加 `size_t free_space_bytes;`，并声明：

```c
void fake_storage_set_free_space(fake_storage_backend_t *fake, size_t free_bytes);
```

在 `fake_storage_backend.c` 实现并挂到 `fake_storage_init`：

- `fake_dir_stats`：按 `path + "/"` 前缀统计所有已用文件的 `size` 和个数；不存在的目录返回 `ESP_ERR_NOMI_NOT_FOUND`；先执行故障注入，路径匹配规则同其他操作。
- `fake_ensure_dir`：参数有效且未命中故障时返回 `ESP_OK`（假后端没有真实目录，目录隐式存在）。
- `fake_free_space`：输出 `fake->free_space_bytes`；先执行故障注入。
- `fake_storage_init` 默认设置 `free_space_bytes = 3u * 1024u * 1024u`，并填入所有八个后端操作指针；`fake_storage_set_free_space` 设置该值。
- 保持旧五个操作、故障匹配、短写/短读/标志行为不变。

在 `tests/host/CMakeLists.txt` 追加：

```cmake
nomi_add_host_test(test_core_storage_app
  test_core_storage_app.c
  fake_storage_backend.c
  ../../components/core_storage/src/storage_managed_file.c
  ../../components/core_storage/src/storage_path.c
  ../../components/core_storage/src/storage_app_api.c)
```

创建 `tests/host/test_core_storage_app.c`：

```c
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_WORK_BUF_SIZE CORE_STORAGE_APP_FILE_MAX
#define TEST_FREE_BYTES (3u * 1024u * 1024u)

static fake_storage_backend_t fake;
static uint8_t work_buf[TEST_WORK_BUF_SIZE];
static uint8_t read_buf[TEST_WORK_BUF_SIZE];
static const char *const registered_apps[] = {"today", "custom", NULL};

static bool app_is_registered(const char *app_id, void *ctx)
{
    const char *const *ids = (const char *const *)ctx;
    for (size_t i = 0; ids[i] != NULL; ++i) {
        if (strcmp(ids[i], app_id) == 0) {
            return true;
        }
    }
    return false;
}

static core_storage_config_t make_config(void)
{
    core_storage_config_t config = {0};
    config.backend = &fake.backend;
    config.work_buf = work_buf;
    config.work_buf_size = sizeof work_buf;
    config.app_registered = app_is_registered;
    config.app_registered_ctx = (void *)registered_apps;
    return config;
}

static int fixture_configure(size_t free_bytes)
{
    fake_storage_init(&fake);
    fake_storage_set_free_space(&fake, free_bytes);
    core_storage_config_t config = make_config();
    return core_storage_configure(&config) == ESP_OK ? 0 : 1;
}

static int fixture_reset(void)
{
    return fixture_configure(TEST_FREE_BYTES);
}

static int test_requires_configure(void)
{
    size_t len = 8;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_NOT_READY);
    return 0;
}

static int test_configure_validates_and_preserves_previous(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "x", 1));
    core_storage_config_t bad = make_config();
    bad.backend = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.work_buf = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.work_buf_size = CORE_STORAGE_APP_FILE_MAX - 1;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    bad = make_config();
    bad.app_registered = NULL;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    core_storage_backend_t broken = fake.backend;
    broken.dir_stats = NULL;
    bad = make_config();
    bad.backend = &broken;
    TEST_ASSERT(core_storage_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_configure(NULL) == ESP_ERR_NOMI_VALIDATION);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 1);
    return 0;
}

static int test_app_registration_gates_public_api(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("unknown", CORE_STORAGE_AREA_STATE, "a", read_buf,
                                       &len) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_storage_read_file("Today", CORE_STORAGE_AREA_STATE, "a", read_buf,
                                       &len) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_delete_file("unknown", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_read_copies_and_checks_capacity(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a/b.txt", "hello", 5));
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.txt", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 5);
    TEST_ASSERT(memcmp(read_buf, "hello", 5) == 0);
    len = 3;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.txt", read_buf,
                                       &len) == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 5);
    return 0;
}

static int test_read_missing_zero_length_and_invalid_args(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "missing", read_buf,
                                       &len) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/empty", "", 0));
    len = 0;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "empty", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 0);
    len = 1;
    TEST_ASSERT(core_storage_read_file(NULL, CORE_STORAGE_AREA_STATE, "x", read_buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "x", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "x", read_buf, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", (core_storage_area_t)7, "x", read_buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "bad path",
                                       read_buf, &len) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_read_recovers_managed_file(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.bak", "old", 3));
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a", read_buf, &len)
                == ESP_OK);
    TEST_ASSERT(len == 3);
    TEST_ASSERT(memcmp(read_buf, "new", 3) == 0);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    return 0;
}

static int test_delete_removes_all_managed_variants(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.tmp", "tmp", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.bak", "bak", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a.corrupt", "bad", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/other", "keep", 4));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a") == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.bak"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a.corrupt"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/other", "keep", 4));
    return 0;
}

static int test_delete_missing_backup_only_and_backend_error(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_CACHE, "a")
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/a.bak", "old", 3));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_CACHE, "a") == ESP_OK);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/cache/a.bak"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/a", "main", 4));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/state/a",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_delete_file("today", CORE_STORAGE_AREA_STATE, "a")
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "main", 4));
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_requires_configure", test_requires_configure},
        {"test_configure_validates_and_preserves_previous",
         test_configure_validates_and_preserves_previous},
        {"test_app_registration_gates_public_api", test_app_registration_gates_public_api},
        {"test_read_copies_and_checks_capacity", test_read_copies_and_checks_capacity},
        {"test_read_missing_zero_length_and_invalid_args",
         test_read_missing_zero_length_and_invalid_args},
        {"test_read_recovers_managed_file", test_read_recovers_managed_file},
        {"test_delete_removes_all_managed_variants", test_delete_removes_all_managed_variants},
        {"test_delete_missing_backup_only_and_backend_error",
         test_delete_missing_backup_only_and_backend_error},
    };
    size_t failed = 0;
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (tests[i].run() != 0) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            failed += 1;
        }
    }
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_storage_app\n");
    return 0;
}
```

- [ ] **Step 2: 运行主机测试观察 Task 2 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`

Expected: CMake 配置失败，报告找不到 `../../components/core_storage/src/storage_app_api.c`；如果先创建了实现，应删除后重跑，确保 RED 是真实结果。

- [ ] **Step 3: 实现运行时配置、公共读取与删除**

创建 `components/core_storage/src/storage_app_api.c`：

- 文件内静态保存一个已配置实例与 `bool configured`；`core_storage_configure` 先完整验证下列各项，失败返回 `ESP_ERR_NOMI_VALIDATION` 且不修改先前状态：config 非 NULL、backend 与八个后端操作指针非 NULL、`work_buf` 非 NULL、`work_buf_size >= CORE_STORAGE_APP_FILE_MAX`、`app_registered` 非 NULL；成功后复制配置并设置 `configured=true`。
- 公共函数统一前置顺序：未配置 → `ESP_ERR_NOMI_NOT_READY`；app_id 语法、area、rel_path 及函数专属指针参数 → `ESP_ERR_NOMI_VALIDATION`；`app_registered(app_id, ctx)` 为 false → `ESP_ERR_NOMI_NOT_FOUND`；构造完整路径。
- `core_storage_read_file`：`buf` 与 `inout_len` 非 NULL；保存调用方容量；用 `core_storage_file_t{backend, path, CORE_STORAGE_APP_FILE_MAX, accept_any, NULL}` 调用 `core_storage_managed_load`，输出/工作缓冲为配置的 `work_buf` 与 `work_buf_size`；成功长度超过容量时 `*inout_len=所需长度` 并返回 `BUFFER_TOO_SMALL`；否则复制到 `buf`、`*inout_len=实际长度` 并返回 OK；缺失/后端错误原样返回，不修改 `buf` 之外的内存。零长度文件允许 `buf` 非 NULL、容量 0。
- `core_storage_delete_file`：依次删除完整路径及 `.tmp`、`.bak`、`.corrupt` 四个变体；先 `file_size` 判断存在（`ESP_ERR_NOMI_NOT_FOUND` 跳过，其他错误原样返回），存在则 `remove_file`（错误原样返回）；至少删除一个返回 OK，一个都不存在返回 `ESP_ERR_NOMI_NOT_FOUND`。保持其他文件不变。
- 路径变体拼接使用 `CORE_STORAGE_MANAGED_PATH_MAX` 缓冲并检查长度；所有输出路径必须来自路径构造器，不拼接未验证 app_id/rel_path。
- `accept_any` 校验回调接受任意长度内容（内容合法性由后续 JSON/schema 调用方负责；APP state/cache 是任意字节）；不实现 `core_storage_write_file_atomic`（Task 3）。
- 不调用 `malloc`，不调用真实文件系统/FreeRTOS/ESP-IDF。

- [ ] **Step 4: 运行主机测试观察 Task 2 GREEN**

Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_app`

Expected: `100% tests passed, 0 tests failed out of 6`；`test_core_storage_app` 输出 `OK: test_core_storage_app`，应用测试 8 个函数全部通过。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/private_include/nomi/storage_internal.h components/core_storage/src/storage_path.c components/core_storage/src/storage_app_api.c tests/host/fake_storage_backend.h tests/host/fake_storage_backend.c tests/host/test_core_storage_app.c tests/host/CMakeLists.txt
git commit -m "feat: add core_storage runtime config and public read/delete"
```

---

### Task 3: 公共原子写、配额与全局空间检查

**Files:**
- Modify: `components/core_storage/src/storage_app_api.c`
- Modify: `tests/host/test_core_storage_app.c`
- Modify: `tests/host/fake_storage_backend.h`（文件槽上限用于 64 文件配额测试）

**Interfaces:**
- Consumes: Task 2 的 `core_storage_config_t`、`core_storage_configure`、后端 `dir_stats`/`ensure_dir`/`free_space`、2a 的 `core_storage_managed_write`。
- Produces: 公共 `core_storage_write_file_atomic`，路径/配额/全局空间检查与恢复前序，复用受管文件原子写。

- [ ] **Step 1: 添加写入与配额失败测试**

在 `tests/host/fake_storage_backend.h` 将 `FAKE_STORAGE_MAX_FILES` 从 `8` 调整为 `72`，以容纳 64 文件配额测试；其余字段/语义不变。

在 `test_core_storage_app.c` 顶部加入：

```c
static uint8_t write_buf[CORE_STORAGE_APP_FILE_MAX + 1u];
```

并在 `test_requires_configure` 加入：

```c
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_NOT_READY);
```

在 `main` 前加入以下测试，并追加到 `tests[]`：

```c
static int test_write_basic_and_nested_path(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', sizeof write_buf);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a/b.bin",
                                               write_buf, 5) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a/b.bin", write_buf, 5));
    size_t len = sizeof read_buf;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_STATE, "a/b.bin", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 5);
    TEST_ASSERT(memcmp(read_buf, write_buf, 5) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_CACHE, "empty",
                                               write_buf, 0) == ESP_OK);
    len = 0;
    TEST_ASSERT(core_storage_read_file("today", CORE_STORAGE_AREA_CACHE, "empty", read_buf,
                                       &len) == ESP_OK);
    TEST_ASSERT(len == 0);
    return 0;
}

static int test_write_overwrite_and_recovery_before_commit(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "old", 3)
                == ESP_OK);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "new", 3)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/a.bak", "old", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/b.tmp", "pending", 7));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/b.bak", "old", 3));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "b", "newest", 6)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/b", "newest", 6));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/b.bak", "pending", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/b.tmp"));
    return 0;
}

static int test_write_rejects_invalid_args_and_single_file_limit(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', sizeof write_buf);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", NULL, 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "../a",
                                               write_buf, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("today", (core_storage_area_t)7, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_write_file_atomic("unknown", CORE_STORAGE_AREA_STATE, "a",
                                               write_buf, 1) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "too_big",
                                               write_buf, CORE_STORAGE_APP_FILE_MAX + 1u)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/too_big"));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "max",
                                               write_buf, CORE_STORAGE_APP_FILE_MAX) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/state/max", write_buf,
                                   CORE_STORAGE_APP_FILE_MAX));
    return 0;
}

static int test_write_total_quota_includes_managed_files(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    memset(write_buf, 'x', CORE_STORAGE_APP_FILE_MAX);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/data", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/state/data.bak", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/c1", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/cache/c2", write_buf,
                                  CORE_STORAGE_APP_FILE_MAX));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new",
                                               write_buf, 1) == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new"));
    return 0;
}

static int test_write_file_count_quota(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    for (size_t i = 0; i < 64; ++i) {
        char path[128];
        const char *area = i < 32 ? "state" : "cache";
        int written = snprintf(path, sizeof path, "/data/apps/today/%s/f%02zu", area,
                               i % 32);
        TEST_ASSERT(written > 0 && (size_t)written < sizeof path);
        TEST_ASSERT(fake_storage_seed(&fake, path, "x", 1));
    }
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "new", "x", 1)
                == ESP_ERR_NOMI_QUOTA);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/new"));
    return 0;
}

static int test_write_global_reserve_and_backend_errors(void)
{
    TEST_ASSERT(fixture_configure(CORE_STORAGE_DATA_RESERVE_BYTES + 9) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               "0123456789", 10) == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fixture_configure(CORE_STORAGE_DATA_RESERVE_BYTES + 10) == 0);
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a",
                                               "0123456789", 10) == ESP_OK);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_DIR_STATS,
                                  "/data/apps/today/state", ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_FREE_SPACE, "",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_ENSURE_DIR, "",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/state/a"));
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_DIR_STATS,
                                  "/data/apps/today/state", ESP_ERR_NOMI_NOT_FOUND, 0));
    TEST_ASSERT(core_storage_write_file_atomic("today", CORE_STORAGE_AREA_STATE, "a", "x", 1)
                == ESP_OK);
    return 0;
}
```

- [ ] **Step 2: 运行主机测试观察 Task 3 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`

Expected: 编译通过但 `test_core_storage_app` 链接失败，报未定义 `core_storage_write_file_atomic`；不要先写空实现。

- [ ] **Step 3: 实现公共原子写、配额和全局空间检查**

在 `storage_app_api.c` 增加 `core_storage_write_file_atomic`：

- 前置检查按 Task 2 的统一顺序：未配置 → `NOT_READY`；app_id/area/rel_path/`data` 非 NULL → `VALIDATION`；长度 > `CORE_STORAGE_APP_FILE_MAX` → `ESP_ERR_NOMI_QUOTA`；app 未注册 → `NOT_FOUND`；构造完整路径以及 `state`/`cache` 区域根路径。
- 使用 `core_storage_file_t{backend, full_path, CORE_STORAGE_APP_FILE_MAX, accept_any, NULL}` 和 `work_buf` 调用 `core_storage_managed_load`，先恢复目标既有状态；结果为 `ESP_OK` 或 `ESP_ERR_NOMI_NOT_FOUND` 才继续，其他错误原样返回。该步骤可能清理遗留 `.tmp`/保留 `.corrupt`/恢复主文件。
- 对 `state` 和 `cache` 两个区域调用 `dir_stats`：`ESP_ERR_NOMI_NOT_FOUND` 视为 0 字节/0 文件；其他错误原样返回。将两区字节/文件数相加（字节加法若溢出按 `QUOTA` 处理）。
- 检查配额：`used_files + 1 > CORE_STORAGE_APP_QUOTA_FILES` 或 `used_bytes > CORE_STORAGE_APP_QUOTA_BYTES - len` → `ESP_ERR_NOMI_QUOTA`（`len` 已保证 ≤64 KiB）。这为本次 `.tmp` 预留一个文件与 `len` 字节。
- 调用 `free_space("/data", &free_bytes)`；错误原样返回；`free_bytes < len + CORE_STORAGE_DATA_RESERVE_BYTES` → `ESP_ERR_NOMI_STORAGE_FULL`。
- 从 `full_path` 去掉最后一个 `/` 后的文件名得到父目录，调用 `ensure_dir(parent)`；错误原样返回。配额/空间/目录检查本身不执行本次写入、不创建目标或新的 `.tmp`；但恢复在检查之前已执行，其材料化/清理结果在检查失败后保留。
- 调用 `core_storage_managed_write(&file, data, len, work_buf, work_buf_size)`，返回其结果；不重复实现 2a 的原子写/读回/恢复逻辑。
- 保持读取/删除/CONFIGURE 的既有行为；不增加堆分配、全局大数组或真实文件系统调用。

- [ ] **Step 4: 运行主机测试观察 Task 3 GREEN**

Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_app`

Expected: `100% tests passed, 0 tests failed out of 6`；`test_core_storage_app` 输出 `OK: test_core_storage_app`，应用测试 14 个函数全部通过（Task 2 的 8 个 + Task 3 的 6 个）。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/src/storage_app_api.c tests/host/test_core_storage_app.c tests/host/fake_storage_backend.h
git commit -m "feat: add core_storage atomic write with quotas"
```

---

### Task 4: 设计/追溯/状态同步与完整验证

**Files:**
- Modify: `docs/design/03-Core服务接口规范.md`
- Modify: `docs/design/05-数据与存储格式规范.md`
- Modify: `docs/design/07-测试与验收规范.md`
- Modify: `docs/design/traceability/storage.csv`
- Modify: `docs/design/traceability/README.md`
- Modify: `README.md`
- Modify: `AGENTS.md`
- Modify: `docs/CONTEXT_HANDOFF.md`
- Modify: 本计划头

**Interfaces:**
- Consumes: Task 1–3 的公共头、路径/配额实现、测试与验证输出。
- Produces: 与实现一致的 03 §7.1/§7.2、05 §3.1/§3.2、07 主机测试与 T-UNIT-PATH-01、追溯表与入口/完成状态；未包含的目标层仍明确标记为后续。

- [ ] **Step 1: 同步设计文档与追溯表**

- 在 [03-Core服务接口规范](../../design/03-Core服务接口规范.md)：
  - §7.1 增补错误/行为说明：未配置返回 `NOT_READY`；格式/路径/参数错误返回 `VALIDATION`；格式合法但未注册 app_id 返回 `NOT_FOUND`；`read_file` 的 `*inout_len` 输入为容量、成功为实际长度、容量不足返回 `BUFFER_TOO_SMALL` 并写回所需长度（遵循 API-03）；`delete_file` 删除主文件及 `.tmp`/`.bak`/`.corrupt`，至少存在一个返回 OK、否则 `NOT_FOUND`；任意路径段等于 `config.json` 均视为保留名拒绝；归属隔离由后续 App SDK 保证。
  - §7.1/API-32 明确“物理驻留配额”决定：APP 配额按 `/data/apps/<app_id>/state` 与 `cache` 目录下全部实际普通文件统计（含 `.bak`/`.corrupt`/残留 `.tmp`，不含目录）；`write` 先对 `len>64 KiB` 返回 `QUOTA`（在恢复目标之前），其余长度先恢复目标，再检查 `当前文件数+1<=64`、`当前字节+len<=256 KiB`；全局剩余要求 `free>=len+64 KiB`；`config.json`/天气缓存不在 APP 配额内，其全局检查由后续实现接入。
  - §7.2 增加“公共 APP 文件 API 的运行时配置（内部，不暴露给 APP）”：写入 `core_storage_config_t`、`core_storage_configure` 的完整声明与语义（工作缓冲 ≥64 KiB、8 个后端操作、app 注册回调；无效配置不覆盖旧状态；无堆分配/当前无锁），并说明新增后端操作 `dir_stats`/`ensure_dir`/`free_space` 的契约及缺失目录按零/错误语义（`dir_stats` 缺失返回 `NOT_FOUND`，公共写层将其视为 0）。
  - 同步受管文件层既有 `data`/`verify_buf` 非重叠与错误分类约束，不重复扩大其他 API。
- 在 [05-数据与存储格式规范](../../design/05-数据与存储格式规范.md)：
  - §3.1 明确 `config.json` 是保留名：APP 文件 API 拒绝任意路径段等于 `config.json` 的 `rel_path`。
  - §3.2 在配额表后增加实现规则段落，写入物理驻留统计、写前恢复后 `+1`/`+len` 检查、全局 64 KiB 预留，以及 `config.json`/天气全局检查待后续接入的事实；保持既有数值和错误码不变。
- 在 [07-测试与验收规范](../../design/07-测试与验收规范.md)：
  - TEST-01 的主机测试列表加入 `test_core_storage_path`、`test_core_storage_app`（并保留 `test_core_storage_managed`）；修订说明反映公共 APP 文件 API/路径/配额已落地。
  - `T-UNIT-PATH-01` 行加入 `tests/host/test_core_storage_path.c`、`tests/host/test_core_storage_app.c` 和主机路径/配额覆盖说明；真实 FATFS/FreeRTOS/目标配额统计仍归目标计划，不把本计划写成完整目标覆盖。
- 更新 [storage.csv](../../design/traceability/storage.csv)：将 `T-UNIT-PATH-01` 从 `planned` 改为 `implemented`，`test_ref` 使用 `tests/host/test_core_storage_app.c`，notes 说明路径辅助见 `tests/host/test_core_storage_path.c`、主机覆盖路径/配额/公共 API，目标 FATFS/FreeRTOS 仍待 2d；`T-UNIT-RECOVER-01` 保持 implemented，`T-COMP-ATOMIC-01`/`T-COMP-FS-01` 等目标项仍 planned（如表中尚无对应行，不要虚增为已实现）。
- 更新 [追溯表 README](../../design/traceability/README.md) 对 `storage.csv` 的描述：路径/配额已实现，目标挂载/真实配额统计待后续。
- 不新增 ADR：本计划是对既有 03/05 未写明的内部实现细节与配额统计口径的明确化，不改变既有分区/格式/公开 API 方向。

- [ ] **Step 2: 同步入口与完成状态**

- [README.md](../../../README.md)：将本计划条目标为**已完成**；顶部当前状态/阶段描述加入 `core_storage` 公共 APP 文件 API、路径与配额主机层已完成并验证；继续明确 ESP-IDF 目标构建、NVS/FATFS、真实 FreeRTOS 挂载锁、JSON/`core_config`、固件、管理中心与 APP 尚未实现。
- [AGENTS.md](../../../AGENTS.md)：在“当前阶段”将本计划标记为已按 `executing-plans` 完成（2026-12-30），说明范围为 03 §7.1 公共文件 API/路径/配额主机层；目标/真实后端/App SDK/core_config 仍需后续计划与确认。
- [docs/CONTEXT_HANDOFF.md](../../CONTEXT_HANDOFF.md)：更新顶部阶段、文档地图与当前状态，记录 CTest 目标/用例数（`test_core_storage_managed` 42、`test_core_storage_path` 5、`test_core_storage_app` 14；总 CTest 6/6）、Python 门禁测试 43、设计门禁 5/5；明确 App SDK/真实后端/目标测试仍未实现。
- 本计划头 `评审状态` 改为执行完成（2026-12-30）；不把未观测的远端 CI 结果写成已通过，不提前写入最终评审结论。

- [ ] **Step 3: 提交前运行主机、Python 与空白检查**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_storage_managed
./build/host/test_core_storage_path
./build/host/test_core_storage_app
python3 -m unittest discover -s scripts/tests -v
git diff --check
```

Expected: 主机 CTest `6/6` 通过；三个直接运行测试程序分别输出 `OK: test_core_storage_managed`（42 个用例）、`OK: test_core_storage_path`（5 个用例）、`OK: test_core_storage_app`（14 个用例）；Python `Ran 43 tests ... OK`；`git diff --check` 退出码 0。

- [ ] **Step 4: 提交本任务文档**

```bash
git add README.md AGENTS.md docs/CONTEXT_HANDOFF.md docs/design/03-Core服务接口规范.md docs/design/05-数据与存储格式规范.md docs/design/07-测试与验收规范.md docs/design/traceability/storage.csv docs/design/traceability/README.md docs/superpowers/plans/2026-12-30-core-storage-public-api.md
git diff --cached --check
git commit -m "docs: record core_storage public API and quota coverage"
```

- [ ] **Step 5: 完整设计门禁与 sanitizer**

Run:

```bash
BASE=$(git merge-base main HEAD)
python3 scripts/checks/run_all.py --repo-root . --base "$BASE" --head HEAD
cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
cmake --build build/host-asan
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure
```

Expected: 设计门禁 `OK: 5 checks passed`；ASan/UBSan CTest `6/6` 通过（`detect_leaks=0` 为 macOS 限制）；把 BASE、实际输出和测试计数记入执行 ledger。若失败，按门禁/缺陷修复并追加提交，不放宽断言或跳过检查。

---
