# core_storage 受管文件原子写与恢复 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-30），按 `executing-plans` 本地内联执行并完成（2026-12-30）；结果见提交历史与最终验证报告。
> 最终评审校正（2026-12-30）：增加 `data`/`verify_buf` 非重叠校验与 17 个边界/失败分支回归测试；存储测试由 21 个增至 38 个；见执行 ledger。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定 `executing-plans` 本地内联执行；计划确认后才执行。

**Goal:** 实现主机可测的 `core_storage` 受管文件层：按 05 §7 通过可注入文件系统后端完成 `.tmp` → 校验 → `.bak` → 正式文件的原子写与首次访问恢复，补齐设计/ADR 同步、自动化测试和追溯记录。

**Architecture:** 在 `core_storage` 私有头中定义文件系统后端函数表与 `core_storage_managed_write/load`；实现为纯 C11、无 ESP-IDF 调用、无堆分配、无全局状态的算法层。调用方提供校验回调与容量至少为 `max_size` 的缓冲区；目标 FATFS 后端、`core_config` JSON 引擎和 ESP-IDF 启动工程在后续计划接入，本计划用内存假后端和故障注入验证所有阶段。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang 或 GCC、现有 `tests/host` 测试骨架与 Python 3 设计门禁。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §7.2、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §7、[07-测试与验收规范](../../design/07-测试与验收规范.md) §3/§5.2、[ADR-0002](../../design/adr/0002-配置与数据持久化格式.md)。

## Scope and Follow-up Plans

原计划 [框架主机基础](2026-12-30-framework-host-config.md) 的 Scope 把“目标启动与存储/配置持久化”列为后续第 2 项；它同时包含主机可测的纯算法、尚需选型的 JSON 引擎、以及需要 ESP-IDF 6.0.2/开发板环境的目标启动与 NVS/FATFS，范围过大且本机没有 ESP-IDF。本文件把该主题继续拆分，**本计划只做首个主机可测切片**，不产生可启动固件。

| 顺序 | 建议后续独立计划 | 主要内容 |
| --- | --- | --- |
| 2b | `core_storage` 公共 APP API 与路径/配额 | 03 §7.1 的公开文件 API、app 注册校验、路径隔离、state/cache 配额与文件数 |
| 2c | `core_config` 注册、读取、patch 与 JSON 持久化 | 03 §5.3/§5.4 的公开读与内部 patch API、核心/APP schema、generation、listener、JSON 编解码与 NVS 持久化（JSON 库选型另行确认） |
| 2d | ESP-IDF 6.0.2 目标启动与 NVS/FATFS 后端 | 目标工程/分区、VFS FATFS 挂载与首次格式化、NVS 命名空间、真实后端适配、目标组件测试与断电注入 |

后续顺序在各自计划评审时再确认。本计划**不包含**：ESP-IDF 工程/构建/目标板运行、NVS/FATFS/VFS 真实调用、JSON 解析或序列化、`core_config` 注册/读/patch/persistence、`core_storage` 公共 APP API、路径隔离/配额、恢复日志记录、App Shell/SDK、其他 Core 服务、APP 或管理中心。恢复结果通过返回值和 `core_storage_recovery_source_t` 报告，日志接入由后续调用方/`core_log` 计划完成。

## Global Constraints

- 只使用 C11 与 C 标准库；主机测试不依赖 ESP-IDF、网络、第三方 C 库或私有硬件。
- 主机工具链：CMake ≥3.20、CTest、Clang 或 GCC；目标平台为 ESP-IDF 6.0.2，但本计划不执行 IDF 构建。
- 所有主机 C 测试目标启用 `-Wall -Wextra -Werror -UNDEBUG`；编译器警告视为失败。
- 只使用既有 `core_common` 错误码（`ESP_OK`、`ESP_ERR_NOMI_NOT_FOUND`、`ESP_ERR_NOMI_VALIDATION`、`ESP_ERR_NOMI_BUFFER_TOO_SMALL`、`ESP_ERR_NOMI_STORAGE_IO`、`ESP_ERR_NOMI_STORAGE_FULL` 等）；不新增错误码。
- 本计划只新增内部接口 `components/core_storage/private_include/nomi/storage_internal.h`；不创建公共 `nomi/storage.h`，不创建 `core_storage` 组件 `CMakeLists.txt`，不安装/公开私有头。
- 受管文件层只通过 `core_storage_backend_t` 调用文件系统；不得直接调用 ESP-IDF/VFS/FATFS/NVS，不访问网络，不使用 Secret。
- 受管文件层不得分配堆内存、不得维护全局可变状态；调用方提供缓冲区与校验回调。路径经后缀拼接后必须容纳于 `CORE_STORAGE_MANAGED_PATH_MAX=256`（含 NUL）。
- 后端约定：`file_size` 缺失返回 `ESP_ERR_NOMI_NOT_FOUND`；`remove_file` 幂等（缺失也返回 `ESP_OK`）；`write_file` 只在完整写入并由后端完成同步/关闭后返回 `ESP_OK`；`rename_file` 移动源路径到目标路径（目标存在时替换），源缺失返回 `ESP_ERR_NOMI_NOT_FOUND`。
- 全局剩余空间/配额检查不在本计划；后端 `write_file` 返回的 `ESP_ERR_NOMI_STORAGE_FULL` 原样传播，空间/配额策略在后续 `core_storage` 计划实现。
- 测试使用现有 `tests/host/include/esp_err.h` shim、`TEST_ASSERT` 与 CTest；`build/` 由现有 `.gitignore` 忽略，不提交构建产物或秘密。
- TDD 按任务执行：每个新行为先写失败测试并运行看到 RED，再写最小实现；不得删除或放宽断言。每任务结束运行全部主机测试；完成前运行全部 Python 门禁测试与 `scripts/checks/run_all.py`。
- 设计同步：本计划改动 `components/` 会触发设计同步门禁；Task 4 同步 03/05/07、ADR-0002、追溯表与状态文档。`docs/design/diagrams/08-storage-atomic-write-flow.png` 已与 05/07 的 `.tmp → .bak` 一致，本计划不改变图示内容，不重绘。
- 用户可见文档使用中文；提交/推送规则沿用仓库 `AGENTS.md` 与 `09-开发流程与设计同步规范.md`。

## Spec Decisions Requiring Confirmation

以下决定随本计划提出并在 Task 4 同步设计/ADR；评审确认本计划即确认这些决定：

1. **原顺序 2 继续拆分**：由于包含无法在本机验证的 ESP-IDF 目标工程/硬件后端，并混合三个相对独立的能力，本计划只实现主机可测的 `core_storage` 受管文件原子写/恢复；公共 APP 存储 API、路径/配额、`core_config`/JSON、ESP-IDF 启动与 NVS/FATFS 后端分别出后续计划。确认本计划即确认这个范围边界，后续计划仍需另行评审。
2. **恢复优先级冲突统一为 `.tmp` → `.bak`**：05 §7.3、07 `T-UNIT-RECOVER-01` 与图 08 都写 `.tmp` 优先，但 ADR-0002 第 4 条写“先 `.bak`、再 `.tmp`”。决定采用 **校验通过的 `.tmp` → 校验通过的 `.bak`**，并修订 ADR-0002。理由：正常写入顺序是“旧主文件改名 `.bak`”后“`.tmp` 改名主文件”；两者都有效时 `.tmp` 是完整、已校验的新版本，`.bak` 是上一有效版本，优先提交 `.tmp` 可完成这次写入并保留备份；若优先 `.bak`，新版本仍留在 `.tmp`，恢复后还要决定是否丢弃它。该选择不改变 05/07/图 08，只修正 ADR 文字。若判断错误，任何时刻仍只会得到旧或新的有效完整版本，不会得到半文件。
3. **每次受管写入前先执行同一恢复流程**：`core_storage_managed_write` 在任何磁盘写入前，先用同一校验器对目标路径执行恢复；若没有有效版本才从空状态开始提交。理由：上一次最终改名失败后可能留下“主文件缺失、`.bak` 旧、`.tmp` 新”的状态；直接重新写入会先删除旧 `.bak`，在随后失败时可能同时失去旧主文件和备份。先恢复可以把有效旧/新版本放回主文件，再进行本次原子提交。该规则同步写入 03 §7.2/05 §7.2。若判断错误，代价是写入路径多一次读取/校验，并且未确认的新 `.tmp` 可能在写入前转为有效主文件；它本身已是完整有效版本。
4. **缓冲区由调用方提供**：`load` 与 `write` 都要求调用方提供容量至少为 `max_size` 的工作缓冲区，容量不足在任何后端调用前返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`；`core_storage` 不调用 `malloc`。理由：受管文件上限已知（APP 配置 16 KiB、天气缓存 8 KiB、APP 单文件 64 KiB 等），由调用方显式控制峰值内存并避免隐藏的分配失败路径。若判断错误，调用方需要预留最多 `max_size` 字节的额外缓冲；后续可在独立计划中调整接口。

## Review Focus

1. **恢复优先级与损坏保留** — 主文件有效时使用主文件并清理遗留 `.tmp`、保留 `.bak`；主文件无效/缺失且 `.tmp`、`.bak` 都有效时按已确认规则选 `.tmp` 并保留 `.bak`；`.tmp` 无效时回退 `.bak`；无效主文件最多保留一份 `.corrupt`；主文件读取的 I/O 错误不得误判为“内容损坏”而改名。由 Task 3 的 `test_load_uses_main_and_removes_tmp`、`test_load_recovers_tmp_before_bak`、`test_load_recovers_bak_when_tmp_invalid`、`test_load_no_valid_file_preserves_one_corrupt`、`test_load_main_read_error_does_not_mutate`、`test_load_recovers_when_corrupt_preserve_rename_fails` 覆盖。
2. **写入每个失败点都保留旧或新的有效版本** — `.tmp` 写入失败/部分写入、读回字节不一致、读回校验失败、删除旧 `.bak` 失败、主文件→`.bak` 改名失败、`.tmp`→主文件改名失败（恢复备份成功与失败两种）都不得产生半文件或丢失最后有效版本。由 Task 2 的 `test_readback_mismatch_removes_tmp`、`test_tmp_write_error_preserves_main`、`test_backup_remove_error_leaves_backup`、`test_main_rename_error_preserves_main`、`test_final_rename_error_restores_backup`、`test_final_rename_and_restore_errors_leave_recoverable_state` 覆盖。
3. **输入、校验回调与缓冲区边界** — 空指针/空路径/过长路径/`max_size==0`/`len>max_size`/校验失败必须在任何磁盘写入前返回 `ESP_ERR_NOMI_VALIDATION`；工作缓冲容量小于 `max_size` 返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`；校验回调在写前、读回和恢复时都使用传入数据与字节长度；受管层无堆分配或全局状态。由 Task 1 的 `test_write_rejects_invalid_arguments`、`test_write_validates_before_disk_io` 与 Task 3 的 `test_load_rejects_insufficient_capacity` 覆盖。
4. **恢复候选的 I/O 错误与无有效版本** — 读取 `.tmp`/`.bak` 时出现非“缺失/校验失败”的 I/O 错误时仍尝试后续候选；没有可用候选时返回记录的 I/O 错误而不是误报 `NOT_FOUND`；所有文件缺失/无效时 `load` 返回 `ESP_ERR_NOMI_NOT_FOUND`、`out_len=0`、来源 `NONE`。由 Task 3 的 `test_load_skips_unreadable_tmp_and_uses_bak`、`test_load_propagates_candidate_io_if_no_valid`、`test_load_no_valid_file_preserves_one_corrupt` 覆盖。
5. **崩溃遗留状态下的写入** — 目标主文件缺失、存在完整 `.tmp` 与旧 `.bak` 时先恢复再写入，最终新数据在 `main`、被恢复的新版本成为 `.bak`；恢复阶段读 I/O 错误时写入立即中止且不创建 `.tmp`。由 Task 3 的 `test_write_recovers_pending_tmp_before_commit`、`test_write_aborts_when_existing_state_read_errors` 覆盖。

## File Structure

- Create `components/core_storage/private_include/nomi/storage_internal.h` — 受管文件内部 API、后端函数表、恢复来源枚举与路径上限。
- Create `components/core_storage/src/storage_managed_file.c` — 受管文件原子写、读回校验、恢复与失败清理算法。
- Create `tests/host/fake_storage_backend.h` — 内存假后端、故障注入与断言辅助声明。
- Create `tests/host/fake_storage_backend.c` — 内存文件表、五种原始操作、故障注入与写入损坏模拟实现。
- Create `tests/host/test_core_storage_managed.c` — 受管文件主机测试。
- Modify `tests/host/CMakeLists.txt` — 增加 `core_storage/private_include` 包含路径与 `test_core_storage_managed` 目标。
- Modify `docs/design/03-Core服务接口规范.md` — 在 §7.2 记录内部受管文件 API 契约。
- Modify `docs/design/05-数据与存储格式规范.md` — 明确写入前恢复、恢复优先级与实现约束。
- Modify `docs/design/07-测试与验收规范.md` — 记录 `T-UNIT-RECOVER-01` 的主机测试与覆盖边界。
- Modify `docs/design/adr/0002-配置与数据持久化格式.md` — 将恢复优先级修正为 `.tmp` → `.bak`。
- Create `docs/design/traceability/storage.csv` — 登记 `T-UNIT-RECOVER-01` 已实现、`T-UNIT-PATH-01`/`T-COMP-ATOMIC-01` 仍待后续计划。
- Modify `docs/design/traceability/README.md` — 文件索引加入 `storage.csv`。
- Modify `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划头 — 完成后更新入口、阶段状态与计划状态。

不创建 `components/core_storage/include/nomi/storage.h`、`components/core_storage/CMakeLists.txt`、`main/`、`apps/`、ESP-IDF 工程文件或任何 JSON/config 实现。

---

### Task 1: 内部接口、测试假后端与正常写入路径

**Files:**
- Create: `tests/host/fake_storage_backend.h`
- Create: `tests/host/fake_storage_backend.c`
- Create: `tests/host/test_core_storage_managed.c`
- Modify: `tests/host/CMakeLists.txt`
- Create: `components/core_storage/private_include/nomi/storage_internal.h`
- Create: `components/core_storage/src/storage_managed_file.c`

**Interfaces:**
- Consumes: `core_common` 的 `esp_err_t`/`ESP_OK`/`ESP_ERR_NOMI_*`；现有 `TEST_ASSERT`、`tests/host/include/esp_err.h` 与 `tests/host/CMakeLists.txt` 的 `nomi_add_host_test`。
- Produces: `core_storage_backend_t`、`core_storage_file_t`、`core_storage_validate_fn_t`、`core_storage_recovery_source_t`、`CORE_STORAGE_MANAGED_PATH_MAX=256`、`core_storage_managed_write` 的正常提交路径；`core_storage_managed_load` 仅声明，Task 3 实现。测试假后端提供后续任务使用的故障注入 API。

- [ ] **Step 1: 写 CMake 目标、假后端声明和 Task 1 失败测试**

把 `core_storage/private_include` 加入主机测试包含路径，并新增目标：

```cmake
# tests/host/CMakeLists.txt（修改包含路径，并在现有三个目标后追加）
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_config/private_include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_storage/private_include)

nomi_add_host_test(test_core_storage_managed
  test_core_storage_managed.c
  fake_storage_backend.c
  ../../components/core_storage/src/storage_managed_file.c)
```

创建 `tests/host/fake_storage_backend.h`：

```c
#ifndef NOMI_HOST_FAKE_STORAGE_BACKEND_H
#define NOMI_HOST_FAKE_STORAGE_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/storage_internal.h"

#define FAKE_STORAGE_MAX_FILES 8
#define FAKE_STORAGE_PATH_MAX CORE_STORAGE_MANAGED_PATH_MAX
#define FAKE_STORAGE_DATA_MAX 65536
#define FAKE_STORAGE_MAX_FAULTS 4

typedef enum {
    FAKE_STORAGE_OP_FILE_SIZE = 1,
    FAKE_STORAGE_OP_READ,
    FAKE_STORAGE_OP_WRITE,
    FAKE_STORAGE_OP_REMOVE,
    FAKE_STORAGE_OP_RENAME
} fake_storage_op_t;

typedef struct {
    bool used;
    char path[FAKE_STORAGE_PATH_MAX];
    size_t size;
    uint8_t data[FAKE_STORAGE_DATA_MAX];
} fake_storage_file_t;

typedef struct {
    bool used;
    fake_storage_op_t op;
    char path[FAKE_STORAGE_PATH_MAX];
    esp_err_t error;
    int skip;
} fake_storage_fault_t;

typedef struct {
    fake_storage_file_t files[FAKE_STORAGE_MAX_FILES];
    fake_storage_fault_t faults[FAKE_STORAGE_MAX_FAULTS];
    core_storage_backend_t backend;
    bool corrupt_next_write;
} fake_storage_backend_t;

void fake_storage_init(fake_storage_backend_t *fake);
bool fake_storage_seed(fake_storage_backend_t *fake, const char *path,
                       const void *data, size_t len);
fake_storage_file_t *fake_storage_find(fake_storage_backend_t *fake, const char *path);
bool fake_storage_equal(fake_storage_backend_t *fake, const char *path,
                        const void *data, size_t len);
bool fake_storage_absent(fake_storage_backend_t *fake, const char *path);
bool fake_storage_fail(fake_storage_backend_t *fake, fake_storage_op_t op,
                       const char *path, esp_err_t error, int skip);
void fake_storage_corrupt_next_write(fake_storage_backend_t *fake);

#endif
```

假后端实现语义：

- `fake_storage_init` 清零整个结构、把 `backend.ctx` 设为 `fake` 并填入五个操作函数指针；`fake_storage_seed` 直接写入内存文件表（绕过故障注入），路径过长、数据超 `FAKE_STORAGE_DATA_MAX` 或无空槽时返回 `false`；`fake_storage_find` 返回首个同名文件或 `NULL`。
- 故障列表按 `op` 精确匹配；`path` 为空串匹配任意路径，否则与操作路径完全相同（rename 匹配源路径）。匹配且 `skip>0` 时只递减；`skip==0` 时该次操作返回注入错误并把 `used` 置 `false`。`fake_storage_fail` 在没有空槽时返回 `false`。
- `WRITE` 故障注入时仍先保存传入字节再返回注入错误，用于模拟已写入部分 `.tmp` 后关闭/同步失败；不能假定失败的 `write_file` 不留下文件。其余操作命中故障时不改变内存。
- `corrupt_next_write` 使下一次成功的 `write_file` 把写入数据的最后一个字节取反（`len>0` 时）并清除标志；用于模拟读回字节变化。
- `remove_file` 缺失时返回 `ESP_OK`；`rename_file` 目标存在时覆盖，源缺失返回 `ESP_ERR_NOMI_NOT_FOUND`；`file_size` 缺失返回 `ESP_ERR_NOMI_NOT_FOUND`；`read_file` 仅在 `len==size` 时复制数据，否则返回 `ESP_ERR_NOMI_STORAGE_IO`。
- 任何实现都不得在主机测试代码中访问真实磁盘。

创建 `tests/host/test_core_storage_managed.c`（Task 1 只含以下测试与主体）：

```c
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "fake_storage_backend.h"
#include "nomi/storage_internal.h"
#include "test_support.h"

#define TEST_MAX_SIZE 16

static fake_storage_backend_t fake;
static uint8_t io_buf[TEST_MAX_SIZE];

static esp_err_t validate_nonempty(const uint8_t *data, size_t len, void *ctx)
{
    (void)data;
    (void)ctx;
    return len > 0 ? ESP_OK : ESP_ERR_NOMI_VALIDATION;
}

static esp_err_t validate_ok_only(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    return (len == 2 && memcmp(data, "ok", 2) == 0) ? ESP_OK
                                                    : ESP_ERR_NOMI_VALIDATION;
}

static core_storage_file_t make_file(const char *path,
                                     core_storage_validate_fn_t validate)
{
    core_storage_file_t file = {0};
    file.backend = &fake.backend;
    file.path = path;
    file.max_size = TEST_MAX_SIZE;
    file.validate = validate;
    file.validate_ctx = NULL;
    return file;
}

static void fixture_reset(void)
{
    fake_storage_init(&fake);
    memset(io_buf, 0, sizeof io_buf);
}

static int test_writes_new_file(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    const char data[] = "new";
    TEST_ASSERT(core_storage_managed_write(&file, data, 3, io_buf, sizeof io_buf) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", data, 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_overwrite_keeps_previous_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_write_validates_before_disk_io(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_ok_only);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "no", 2, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_write_rejects_invalid_arguments(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    core_storage_file_t no_validator = file;
    no_validator.validate = NULL;
    char long_path[249];
    memset(long_path, 'a', sizeof(long_path) - 1);
    long_path[sizeof(long_path) - 1] = '\0';
    core_storage_file_t long_file = file;
    long_file.path = long_path;

    TEST_ASSERT(core_storage_managed_write(NULL, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, NULL, 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&no_validator, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, "new", TEST_MAX_SIZE + 1, io_buf,
                                           sizeof io_buf) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, TEST_MAX_SIZE - 1)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(core_storage_managed_write(&long_file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake_storage_find(&fake, long_path) == NULL);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/today/config.json") == NULL);
    return 0;
}

int main(void)
{
    struct {
        const char *name;
        int (*run)(void);
    } tests[] = {
        {"test_writes_new_file", test_writes_new_file},
        {"test_overwrite_keeps_previous_backup", test_overwrite_keeps_previous_backup},
        {"test_write_validates_before_disk_io", test_write_validates_before_disk_io},
        {"test_write_rejects_invalid_arguments", test_write_rejects_invalid_arguments},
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
    printf("OK: test_core_storage_managed\n");
    return 0;
}
```

实现 `tests/host/fake_storage_backend.c`，满足上述假后端语义和声明；不要写真实文件系统代码。

- [ ] **Step 2: 运行主机测试，观察 Task 1 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`

Expected: 配置失败，报告找不到 `../../components/core_storage/src/storage_managed_file.c`（同时 `nomi/storage_internal.h` 尚不存在）；不得先创建实现文件。

- [ ] **Step 3: 创建内部头并实现正常写入路径**

创建 `components/core_storage/private_include/nomi/storage_internal.h`：

```c
#ifndef NOMI_STORAGE_INTERNAL_H
#define NOMI_STORAGE_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

#define CORE_STORAGE_MANAGED_PATH_MAX 256

typedef esp_err_t (*core_storage_validate_fn_t)(const uint8_t *data, size_t len,
                                                void *ctx);

typedef struct {
    void *ctx;
    esp_err_t (*file_size)(void *ctx, const char *path, size_t *out_size);
    esp_err_t (*read_file)(void *ctx, const char *path, uint8_t *buf, size_t len,
                           size_t *out_len);
    esp_err_t (*write_file)(void *ctx, const char *path, const uint8_t *data,
                            size_t len);
    esp_err_t (*remove_file)(void *ctx, const char *path);
    esp_err_t (*rename_file)(void *ctx, const char *from, const char *to);
} core_storage_backend_t;

typedef struct {
    const core_storage_backend_t *backend;
    const char *path;
    size_t max_size;
    core_storage_validate_fn_t validate;
    void *validate_ctx;
} core_storage_file_t;

typedef enum {
    CORE_STORAGE_RECOVERY_SOURCE_NONE = 0,
    CORE_STORAGE_RECOVERY_SOURCE_MAIN,
    CORE_STORAGE_RECOVERY_SOURCE_TMP,
    CORE_STORAGE_RECOVERY_SOURCE_BAK
} core_storage_recovery_source_t;

esp_err_t core_storage_managed_write(const core_storage_file_t *file,
                                     const void *data, size_t len,
                                     void *verify_buf, size_t verify_capacity);

esp_err_t core_storage_managed_load(const core_storage_file_t *file,
                                    void *out_buf, size_t out_capacity,
                                    size_t *out_len,
                                    core_storage_recovery_source_t *out_source);

#endif
```

创建 `components/core_storage/src/storage_managed_file.c`，本任务只实现正常提交路径与参数/输入校验，**不要提前实现失败清理、恢复或 `load`**：

- 参数校验：`file`、`file->backend`、后端五个函数指针、`file->path`（非空）、`file->validate`、`max_size > 0`、`data`、`verify_buf` 均须有效；`verify_capacity < max_size` 返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`；`len > max_size` 返回 `ESP_ERR_NOMI_VALIDATION`；追加 `.corrupt` 后超过 `CORE_STORAGE_MANAGED_PATH_MAX`（含 NUL）的路径返回 `ESP_ERR_NOMI_VALIDATION`。
- 在调用任何后端函数前，用 `validate(data, len, validate_ctx)` 校验输入；任何非 `ESP_OK` 统一返回 `ESP_ERR_NOMI_VALIDATION`。
- 派生 `<path>.tmp`、`<path>.bak`；写入 `.tmp`。本任务不处理失败后的临时文件清理。
- 读回 `.tmp`：`file_size` 必须等于 `len`，`read_file` 读入 `verify_buf` 且 `out_len == len`，字节内容必须与输入完全相同，`validate` 必须返回 `ESP_OK`；任一失败返回 `ESP_ERR_NOMI_STORAGE_IO`。
- 删除旧 `.bak`（`remove_file`）；若主文件存在（`file_size` 返回 `ESP_OK`）则 `rename_file(main, bak)`，若返回 `ESP_ERR_NOMI_NOT_FOUND` 则跳过；最后 `rename_file(tmp, main)`。本任务对这些后端错误直接返回，不做清理或恢复。
- 使用固定大小局部缓冲保存派生路径（最长 `.corrupt` 后缀），不得 `malloc`、不得访问真实文件系统或修改全局状态。`core_storage_managed_load` 本任务仅声明，不定义。

- [ ] **Step 4: 运行主机测试，观察 Task 1 GREEN**

Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_managed`

Expected: `100% tests passed, 0 tests failed out of 4`；测试程序输出 `OK: test_core_storage_managed`。

- [ ] **Step 5: Commit**

```bash
git add tests/host/CMakeLists.txt tests/host/fake_storage_backend.h tests/host/fake_storage_backend.c tests/host/test_core_storage_managed.c components/core_storage/private_include/nomi/storage_internal.h components/core_storage/src/storage_managed_file.c
git commit -m "feat: add managed storage write path with test backend"
```

---

### Task 2: 写入失败清理与最终改名回滚

**Files:**
- Modify: `components/core_storage/src/storage_managed_file.c`
- Modify: `tests/host/test_core_storage_managed.c`

**Interfaces:**
- Consumes: Task 1 的 `core_storage_file_t`、`core_storage_managed_write`、假后端故障注入 API。
- Produces: 写入在 `.tmp` 写入/读回、删除旧 `.bak`、主文件→`.bak`、`.tmp`→主文件各失败点的清理/恢复行为；最终改名失败时返回 `ESP_ERR_NOMI_STORAGE_IO`，恢复失败时保留 `.tmp` 和 `.bak` 供后续恢复。

- [ ] **Step 1: 添加失败路径测试**

在 `test_core_storage_managed.c` 中加入以下测试函数，并把它们追加到 `main` 的 `tests[]`：

```c
static int test_readback_mismatch_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    fake_storage_corrupt_next_write(&fake);
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_tmp_write_error_preserves_main(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_FULL, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_backup_remove_error_leaves_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "older", 5));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_REMOVE,
                                  "/data/apps/today/config.json.bak",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "older", 5));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_main_rename_error_preserves_main(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}

static int test_final_rename_error_restores_backup(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    return 0;
}

static int test_final_rename_and_restore_errors_leave_recoverable_state(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json.bak",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    return 0;
}
```

- [ ] **Step 2: 运行主机测试，观察 Task 2 RED**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`

Expected: 构建通过但 `test_core_storage_managed` FAIL；读回不一致、`.tmp` 写入失败、删除 `.bak` 失败、主文件改名失败和最终改名失败等用例因残留 `.tmp`、旧 `.bak` 被破坏或主文件未恢复旧值而失败。把实际失败输出保存到执行 ledger。`test_final_rename_and_restore_errors_leave_recoverable_state` 可能在 Task 1 行为下已通过，它作为恢复失败分支的回归约束保留。

- [ ] **Step 3: 实现失败清理与最终改名回滚**

在 `storage_managed_file.c` 中：

- 所有在最终 `rename_file(tmp, main)` 之前发生的失败，都必须尝试删除 `.tmp`（忽略清理错误本身），并返回原始错误码。包括 `.tmp` 写入错误、读回文件大小/字节/校验失败、删除 `.bak` 失败、查询主文件存在性失败、主文件→`.bak` 改名失败。
- `.tmp` 读回失败统一返回 `ESP_ERR_NOMI_STORAGE_IO`；其他早期后端错误原样传播（例如 `ESP_ERR_NOMI_STORAGE_FULL`）。
- 最终 `rename_file(tmp, main)` 失败时：保留 `.tmp`；查询 `.bak`，仅在 `.bak` 存在时尝试 `rename_file(bak, main)` 恢复，恢复结果失败也忽略；无论底层 rename 返回什么错误，本次调用都返回 `ESP_ERR_NOMI_STORAGE_IO`。不要删除 `.tmp`，它是后续恢复候选。
- 不要改变 Task 1 的正常路径和参数/输入校验顺序。

- [ ] **Step 4: 运行主机测试，观察 Task 2 GREEN**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_managed`

Expected: `100% tests passed, 0 tests failed out of 4`；测试程序输出 `OK: test_core_storage_managed`（测试函数总数为 10，失败计数为 0）。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/src/storage_managed_file.c tests/host/test_core_storage_managed.c
git commit -m "fix: preserve valid storage version on write failures"
```

---

### Task 3: 首次访问恢复与写入前恢复

**Files:**
- Modify: `components/core_storage/src/storage_managed_file.c`
- Modify: `tests/host/test_core_storage_managed.c`

**Interfaces:**
- Consumes: Task 1/2 的写入、校验与故障注入接口；Task 1 已声明的 `core_storage_managed_load`。
- Produces: `core_storage_managed_load`（主文件校验、`.tmp`→`.bak` 恢复、`.corrupt` 保留、候选 I/O 错误回退）；`core_storage_managed_write` 在执行写入序列前调用同一恢复流程。

- [ ] **Step 1: 添加恢复测试和写入前恢复测试**

在 `test_core_storage_managed.c` 中增加全局 `out_len`/`source`，更新 `fixture_reset` 初始化它们，并加入以下测试、追加到 `tests[]`：

```c
static size_t out_len;
static core_storage_recovery_source_t source;

static void fixture_reset(void)
{
    fake_storage_init(&fake);
    memset(io_buf, 0, sizeof io_buf);
    out_len = 999;
    source = CORE_STORAGE_RECOVERY_SOURCE_MAIN;
}

static int test_load_uses_main_and_removes_tmp(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "stale", 5));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 4);
    TEST_ASSERT(memcmp(io_buf, "main", 4) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_recovers_tmp_before_bak(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "new", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_TMP);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "new", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_recovers_bak_when_tmp_invalid(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt", "", 0));
    return 0;
}

static int test_load_no_valid_file_preserves_one_corrupt(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.corrupt", "prior", 5));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.corrupt", "", 0));
    return 0;
}

static int test_load_main_read_error_does_not_mutate(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_load_skips_unreadable_tmp_and_uses_bak(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_propagates_candidate_io_if_no_valid(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    return 0;
}

static int test_load_recovers_when_corrupt_preserve_rename_fails(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "", 0));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_RENAME,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_OK);
    TEST_ASSERT(out_len == 3);
    TEST_ASSERT(memcmp(io_buf, "old", 3) == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_BAK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}

static int test_load_rejects_insufficient_capacity(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, TEST_MAX_SIZE - 1, &out_len, &source)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    return 0;
}

static int test_write_recovers_pending_tmp_before_commit(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "pending", 7));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(core_storage_managed_write(&file, "newest", 6, io_buf, sizeof io_buf)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "newest", 6));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "pending", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_write_aborts_when_existing_state_read_errors(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(core_storage_managed_write(&file, "new", 3, io_buf, sizeof io_buf)
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.bak"));
    return 0;
}
```

- [ ] **Step 2: 运行主机测试，观察 Task 3 RED**

Run: `cmake --build build/host`

Expected: 编译通过但链接失败，报 `undefined reference to 'core_storage_managed_load'`（或 Clang/GCC 等价错误）；先不要实现恢复逻辑。

- [ ] **Step 3: 实现 `core_storage_managed_load` 并让写入先恢复**

在 `storage_managed_file.c` 中按以下契约实现；本任务不修改正常写入的提交顺序，只在提交序列前增加恢复调用：

- 参数校验：`file` 及其后端/路径/校验器、`out_buf`、`out_len`、`out_source` 有效，`max_size > 0`，路径不足 256 字节（含派生的 `.corrupt`）。指针参数校验通过后先把 `*out_len=0`、`*out_source=CORE_STORAGE_RECOVERY_SOURCE_NONE`；`out_capacity < max_size` 时直接返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`，不调用后端。
- 内部“读取并校验”规则：`file_size` 为 `ESP_ERR_NOMI_NOT_FOUND` 表示文件缺失；其他错误原样返回；大小大于 `max_size` 视为内容无效；`read_file`/`out_len` 不一致映射为 I/O 错误；校验器返回非 `ESP_OK` 视为内容无效（`ESP_ERR_NOMI_VALIDATION`，不直接返回给 load 调用方）。
- `load` 先检查主文件：
  - 有效 → 复制已在 `out_buf` 中的数据，来源 `MAIN`，尝试删除 `.tmp`（忽略删除错误），保留 `.bak`，返回 `ESP_OK`。
  - 缺失 → 不保留 `.corrupt`，进入候选恢复。
  - 内容无效（含大小超限/校验失败）→ 先尝试把现有 `.corrupt` 删除（忽略错误），再尝试 `rename_file(main, .corrupt)`（忽略错误），进入候选恢复。
  - 主文件读取/大小查询的 I/O 错误（非缺失/非内容无效）→ 直接返回该错误，不重命名、不修改其他文件。
- 候选顺序固定为 `.tmp` 然后 `.bak`。每个候选必须完整读取并校验；有效候选则以已校验字节 `write_file(main, buf, len)` 写回主文件，写回失败原样返回错误并保留候选；成功后来源为 `TMP` 或 `BAK`，保留 `.bak`，并尝试删除 `.tmp`（忽略删除错误）。`TMP` 有效时不要检查/选择 `.bak`。
- 候选缺失或内容无效时继续下一个候选；候选出现其他 I/O 错误时记住第一个错误并继续；所有候选都不可用时，若有记住的 I/O 错误返回它，否则返回 `ESP_ERR_NOMI_NOT_FOUND`（此时 `out_len=0`、来源 `NONE`）。
- 在 `core_storage_managed_write` 的参数/输入校验通过后，先调用 `core_storage_managed_load(file, verify_buf, verify_capacity, &old_len, &old_source)`；结果为 `ESP_OK` 或 `ESP_ERR_NOMI_NOT_FOUND` 才继续写入，其他错误立即返回且不写 `.tmp`。恢复已使用 `verify_buf` 作为临时输出，但之后写入流程会重新使用它做读回校验，无需额外内存。

- [ ] **Step 4: 运行主机测试，观察 Task 3 GREEN**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_managed`

Expected: `100% tests passed, 0 tests failed out of 4`；测试程序输出 `OK: test_core_storage_managed`（测试函数总数为 21，失败计数为 0）。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/src/storage_managed_file.c tests/host/test_core_storage_managed.c
git commit -m "feat: recover managed storage files before first use and write"
```

---

### Task 4: 设计/ADR/追溯同步与完成状态收口

**Files:**
- Modify: `docs/design/03-Core服务接口规范.md`
- Modify: `docs/design/05-数据与存储格式规范.md`
- Modify: `docs/design/07-测试与验收规范.md`
- Modify: `docs/design/adr/0002-配置与数据持久化格式.md`
- Create: `docs/design/traceability/storage.csv`
- Modify: `docs/design/traceability/README.md`
- Modify: `README.md`
- Modify: `AGENTS.md`
- Modify: `docs/CONTEXT_HANDOFF.md`
- Modify: `docs/superpowers/plans/2026-12-30-core-storage-managed-files.md`

**Interfaces:**
- Consumes: Task 1–3 的最终头文件、测试与验证输出。
- Produces: 03/05/07/ADR 与实现一致的受管文件契约；追溯表明确主机恢复已实现、目标/路径配额仍待后续；入口/阶段文档反映本计划完成状态。

- [ ] **Step 1: 同步设计、ADR 与追溯表**

- 在 [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §7.2 追加“受管文件内部辅助（内部，不暴露给 APP）”：写入 Task 1 头文件的完整声明（`CORE_STORAGE_MANAGED_PATH_MAX`、`core_storage_validate_fn_t`、`core_storage_backend_t`、`core_storage_file_t`、`core_storage_recovery_source_t`、`core_storage_managed_write`、`core_storage_managed_load`），并说明：
  - 后端只做 `file_size`/`read_file`/`write_file`/`remove_file`/`rename_file` 五种原始操作；缺失、幂等删除、完整写入与目标替换语义按头文件与 05 §7；
  - `write` 先校验输入再恢复目标既有状态，然后写 `.tmp`、读回验证大小/字节/校验器、删除旧 `.bak`、按需将主文件改名为 `.bak`、再将 `.tmp` 改名为主文件；最终改名失败保留 `.tmp` 并尝试恢复 `.bak`，返回 `ESP_ERR_NOMI_STORAGE_IO`；
  - `load` 依次检查主文件、`.tmp`、`.bak`，保留无效主文件为 `.corrupt`（尽力而为，最多一份），没有有效版本返回 `ESP_ERR_NOMI_NOT_FOUND`，候选的 I/O 错误在无可用版本时返回；
  - 调用方提供容量至少为 `max_size` 的缓冲区与校验回调；该层不分配堆内存、不持有全局状态、不暴露 APP API，也不实现 JSON/schema 校验；
  - 不为其余 `core_storage`/`core_config` 公开 API 增加实现声明。
- 在 [05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) 顶部增加修订说明，并在 §7.2 步骤 1 前明确“写入前先按 §7.3 恢复目标既有状态；没有有效版本时从空状态开始”；在 §7.3 末尾明确“恢复成功后保留 `.bak`，并尽力删除 `.tmp`；清理 `.tmp` 失败不使已恢复的主文件回退”。保持恢复优先级 `.tmp` → `.bak`。
- 在 [ADR-0002](../../design/adr/0002-配置与数据持久化格式.md) 修正第 4 条恢复规则为“主文件有效则使用；主文件缺失/无效时先尝试校验通过的 `.tmp`，再尝试校验通过的 `.bak`”，并在标题信息后加修订说明（2026-12-30，与 05/07 对齐）。
- 在 [07-测试与验收规范](../../design/07-测试与验收规范.md) 的 `T-UNIT-RECOVER-01` 行补上 `tests/host/test_core_storage_managed.c`，说明覆盖主机受管文件写/恢复与故障注入；目标 FATFS 的真实断电/重启测试仍归 `T-COMP-ATOMIC-01`。
- 创建 `docs/design/traceability/storage.csv`，表头使用固定七列，并写入：

```csv
id,kind,title,design_ref,test_ref,status,notes
T-UNIT-RECOVER-01,test,受管文件原子写与恢复,docs/design/03-Core服务接口规范.md;docs/design/05-数据与存储格式规范.md;docs/design/07-测试与验收规范.md,tests/host/test_core_storage_managed.c,implemented,主机算法与故障注入已实现；无有效版本时调用方默认/丢弃/日志策略与 ESP-IDF FATFS/NVS、目标断电注入仍待后续计划
T-UNIT-PATH-01,test,存储路径与配额,docs/design/03-Core服务接口规范.md;docs/design/05-数据与存储格式规范.md;docs/design/07-测试与验收规范.md,,planned,不在本计划；由后续 core_storage 路径/配额与公共 API 计划实现
T-COMP-ATOMIC-01,test,真机原子写与恢复,docs/design/05-数据与存储格式规范.md;docs/design/07-测试与验收规范.md,,planned,需要 ESP-IDF/FATFS 目标环境与故障注入工具
```

- 在 [追溯表 README](../../design/traceability/README.md) 的“当前文件”加入 `storage.csv` 及其实现/待办边界说明。

- [ ] **Step 2: 同步入口与计划完成状态**

- [README.md](../../../README.md)：将本计划条目从“待评审/确认后执行”状态改为**已完成**，并在顶部当前状态与相关阶段描述中说明 `core_storage` 受管文件原子写/恢复主机层已落地并验证；继续明确固件、ESP-IDF 目标构建、NVS/FATFS、JSON、`core_config`、管理中心与 APP 尚未实现。
- [AGENTS.md](../../../AGENTS.md)：在“当前阶段”将本计划标记为已按 `executing-plans` 完成（2026-12-30），说明新增范围仅是 `core_storage` 受管文件内部层与主机测试；后续计划仍需用户确认，不要宣称目标板/持久化/配置引擎已实现。
- [docs/CONTEXT_HANDOFF.md](../../CONTEXT_HANDOFF.md)：更新顶部阶段、文档地图与“当前状态”中本计划的完成状态，记录主机 CTest 结果、设计门禁结果和仍待后续的 ESP-IDF/NVS/FATFS/JSON/core_config 范围。
- 本计划头 `评审状态` 改为执行完成（2026-12-30），并保留用户确认与执行方法说明。

状态文案必须与实际验证一致；未观测到的远端 CI 结果不得写成已通过。

- [ ] **Step 3: 提交前运行主机、Python 测试并检查空白**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_storage_managed
python3 -m unittest discover -s scripts/tests -v
git diff --check
```

Expected: 主机 CTest `100% tests passed, 0 tests failed out of 4`；测试程序输出 `OK: test_core_storage_managed`；Python 测试 `Ran 43 tests ... OK`；`git diff --check` 退出码 0。

- [ ] **Step 4: 提交本任务文档**

```bash
git add README.md AGENTS.md docs/CONTEXT_HANDOFF.md docs/design/03-Core服务接口规范.md docs/design/05-数据与存储格式规范.md docs/design/07-测试与验收规范.md docs/design/adr/0002-配置与数据持久化格式.md docs/design/traceability/README.md docs/design/traceability/storage.csv docs/superpowers/plans/2026-12-30-core-storage-managed-files.md
git diff --cached --check
git commit -m "docs: record managed storage recovery coverage"
```

- [ ] **Step 5: 对已提交分支运行完整设计门禁**

Run: `BASE=$(git merge-base main HEAD); python3 scripts/checks/run_all.py --repo-root . --base "$BASE" --head HEAD`

Expected: `OK: 5 checks passed`。把 `BASE` 和实际输出记入执行 ledger；若失败，按设计同步/链接/追溯规则修正并追加提交，不能放宽门禁。

---
