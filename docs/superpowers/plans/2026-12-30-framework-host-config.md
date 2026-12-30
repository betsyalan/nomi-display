# 框架主机基础：配置 Schema 与单值校验 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-30），按 `executing-plans` 本地内联执行并完成（2026-12-30）；最终独立评审 2 项 Important 已修复并验证，结果见执行 ledger 与提交历史。
> 执行校正（2026-12-30）：Task 2 的 int 范围反例由 `min_int=11` 改为 `min_int=181`，以真正构造 `min>max`；见执行 ledger 的 Task 2 Ruling。
> 执行校正（2026-12-30）：Task 4 先运行 CTest/Python 测试，再提交本任务文件，然后运行 `run_all`；`check_docs_sync` 只读取已提交的 `base..HEAD`。见执行 ledger 的 Task 4 Ruling。
> 最终评审校正（2026-12-30）：Task 2 测试用有效默认值隔离非法 ENUM 选项值，并增加 `has_default=false` 的 INT/NUMBER 范围与有限性用例；见执行 ledger 的 Final 行。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定 `executing-plans` 本地内联执行。

**Goal:** 建立可主机编译和测试的框架第一块基础：`core_common` 错误码、`core_config` 设置 schema 校验与单值校验辅助函数，以及不依赖 ESP-IDF/硬件的 C11 主机测试与 CI。

**Architecture:** 本计划只交付两个无状态 C 组件的基础：`core_common` 提供 03 规定的错误码；`core_config` 提供 03 §5.1 的结构类型，以及 `nomi/config_internal.h` 中的纯校验函数，后续 `core_config` 注册/控制面/`app_sdk` 复用。`tests/host` 用 CMake/CTest、一个极小的 `TEST_ASSERT` 宏和测试用 `esp_err.h` shim 直接编译组件源文件；持久化、JSON、IDF 组件构建、App Shell/UI/Today 不在本计划内。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang 或 GCC、现有 Python 3 设计门禁与 GitHub Actions。

**Spec:** [01-系统架构与线程模型](../../design/01-系统架构与线程模型.md)、[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md)、[03-Core服务接口规范](../../design/03-Core服务接口规范.md)、[04-控制面协议规范](../../design/04-控制面协议规范.md)、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md)、[07-测试与验收规范](../../design/07-测试与验收规范.md)

## Scope and Follow-up Plans

完整框架覆盖独立子系统，不应塞进一份不可执行的大计划。本文件是建议拆分中的第 1 份，只产生一个可独立编译、可主机测试的配置校验基础，不产生可启动的固件。

建议后续独立计划（本文件不实现、不创建其文件）：

| 顺序 | 计划主题 | 主要内容 |
| --- | --- | --- |
| 2 | 目标启动与存储/配置持久化 | ESP-IDF 6.0.2 工程骨架、分区/挂载、NVS/FATFS 后端、受管原子写/恢复、`core_config` 注册/public patch API 与 JSON 编解码 |
| 3 | App SDK / Registry / App Shell 生命周期 | Descriptor 静态校验、注册表、生命周期/激活作用域、切换/回退、当前 APP 持久化 |
| 4 | `core_ui` 与共享 UI kit | LVGL/显示输入、主题/字体/安全区、UI 任务与线程安全投递 |
| 5 | `core_net` / `core_time` / `core_weather` | Wi-Fi/HTTPS、SNTP/时区/农历、天气源回退/缓存/订阅 |
| 6 | Today 原生 APP | Today 功能/UI/配置接入与真机验收 |
| 7 | 控制面与管理中心 | 协议方法、鉴权/限流、动态表单、动作、状态与刷写 |

本计划不包含：ESP-IDF 构建或目标板运行、NVS/FATFS/JSON、`core_config` 公开读写/patch/persistence API、`app_sdk`/Descriptor 校验、`App Shell`、`core_ui`、`core_net`/`core_time`/`core_weather`、Today、管理中心或任何 APP 代码。

## Global Constraints

- 只使用 C11 和 C 标准库；主机测试不依赖 ESP-IDF、网络、第三方 C 库或私有硬件。
- 主机工具链：CMake ≥3.20、CTest、Clang 或 GCC；目标平台为 ESP-IDF 6.0.2（但本计划不执行 IDF 构建）。
- 所有编译目标启用 `-Wall -Wextra -Werror -UNDEBUG`；编译器警告视为失败。
- 公共错误码定义在 `components/core_common/include/nomi/errors.h`，名称和数值与 03 §1.1 完全一致：`ESP_ERR_NOMI_BASE=0x20000`，其后 1..16 连续编号。
- `core_config` 的结构/枚举字段名和类型与 03 §5.1 完全一致；`core_common` 只依赖 `esp_err.h`，不依赖其他 `core_*`、`app_sdk`、`apps` 或 `app_shell`。
- 本计划只实现 03 未规定的内部校验辅助函数，写入 `nomi/config_internal.h`；它们不得暴露为 APP 公共 API，不得修改任何状态，不得持久化、不得访问文件系统/网络。
- 测试使用 `tests/host/include/esp_err.h` shim，仅存在于主机测试 include 路径；生产头文件继续使用 `<esp_err.h>`。shim 不得被安装到组件公共头目录。
- `build/` 继续由现有 `.gitignore` 忽略；测试源码不写入构建目录，提交中不得出现构建产物或秘密。
- TDD 按任务顺序执行：每项行为先写失败测试并运行看到 RED，再写最小实现；不得删除/放宽断言。完成前运行完整主机测试、现有 Python 门禁测试与设计门禁，并读取输出/退出码。
- 设计同步：本计划的代码位于 `components/`，会触发设计同步门禁；在执行的同一分支内更新 03、04、07 与追溯表（见 Task 4）。本计划不改变 10 的既有门禁规则。

## Review Focus

1. **字符串/标签按字节度量** — `max_length=1..1024`、设置标签 1..64 字节、帮助 ≤160 字节（可空）、单位 ≤16 字节（可空）、选项标签 1..64 字节；UTF-8 多字节字符按 `strlen` 字节数计，不按字符数算。由 Task 2/3 的边界与中文/超长用例覆盖。
2. **无效默认值不得被归一化** — INT/NUMBER 默认值越界、NUMBER 的 NaN/Inf、STRING 默认值超长、ENUM 默认值不在选项内必须返回 `ESP_ERR_NOMI_VALIDATION`；实现不能偷偷改成范围边界或默认选项。由 Task 2 的 `test_int_and_number_rules`、`test_string_rules`、`test_enum_rules` 覆盖。
3. **字段数量与 APP 默认值约束** — `settings=NULL,count=0` 合法；`settings=NULL,count>0` 非法；`count > max_count` 非法；恰好 `count == max_count` 的合法 schema 通过；`require_defaults=true` 时任一 `has_default=false` 导致整体失败。由 Task 2 的 `test_accepts_valid_and_optional_schema`、`test_count_boundaries` 覆盖。
4. **值校验的 reset/类型/未知键** — `reset_to_default=true` 仍要求 `value->type` 等于 schema 类型；未知 id 在 patch-value 辅助函数中返回 `ESP_ERR_NOMI_VALIDATION`（不是读 API 的 `NOT_FOUND`）；重置值时不检查标量内容，但非重置值必须校验范围/长度/枚举/有限数。由 Task 3 的 `test_reset_rules`、`test_rejects_wrong_types_and_ranges` 覆盖。
5. **空指针与数量边界安全** — 空 settings/value/id、空 schema 选项/标签必须安全返回 `ESP_ERR_NOMI_VALIDATION`，不得崩溃或越界读；`count` 大于 `max_count` 时必须在遍历字段前失败。由 Tasks 1–3 的 null/count 输入用例覆盖；校验函数同时受 `const` 参数约束，必须保持无状态、不写回输入。

## File Structure

- Create `components/core_common/include/nomi/errors.h` — 03 §1.1 的 17 个错误码。
- Create `components/core_config/include/nomi/config.h` — 03 §5.1 的类型定义。
- Create `components/core_config/private_include/nomi/config_internal.h` — 本计划新增的纯校验辅助函数声明，仅内部使用。
- Create `components/core_config/src/config_schema.c` — `core_config_validate_settings`。
- Create `components/core_config/src/config_value.c` — `core_config_validate_value`。
- Create `tests/host/include/esp_err.h` — 主机测试用 IDF 错误类型 shim（仅测试 include 路径可见）。
- Create `tests/host/include/test_support.h` — `TEST_ASSERT` 宏。
- Create `tests/host/config_fixtures.h` — schema/值测试的共用法定设置。
- Create `tests/host/CMakeLists.txt` — 主机测试的 CMake/CTest 构建；只编译明确列出的源文件。
- Create `tests/host/test_core_common.c`、`tests/host/test_core_config_schema.c`、`tests/host/test_core_config_value.c` — C 测试程序。
- Create `.github/workflows/host-tests.yml` — 在 PR 和 push `main` 时运行 CMake/CTest 主机测试。
- Create `scripts/tests/test_host_workflow.py` — CI 工作流内容守卫。
- Create `docs/design/traceability/framework.csv` — 新增 schema/单值测试的追溯行。
- Modify `docs/design/traceability/README.md` — 当前文件列表加入 `framework.csv`。
- Modify `docs/design/03-Core服务接口规范.md` — 新增内部校验辅助函数契约，修正枚举选项/字符串长度矛盾。
- Modify `docs/design/04-控制面协议规范.md` — 修正 enum `options.value` 正则与选项标签规则。
- Modify `docs/design/07-测试与验收规范.md` — 记录主机测试工具决策。

不创建 `components/**/CMakeLists.txt`、`main/`、`apps/` 或任何 ESP-IDF 工程文件。

## Spec Decisions Requiring Confirmation

以下三项会随本计划一起提出并在 Task 4 同步到设计文档；评审本计划即确认这些决定：

1. **枚举选项值与语言设置冲突**：03 §5.1 与 04 的 schema 字段规则写成 `[a-z][a-z0-9_.-]{0,31}`，但 03 §5.2 的核心 `language` 选项是 `zh-CN`/`en-US`，按字面规则永远无法通过。决定：枚举选项 `value` 改为 `[A-Za-z][A-Za-z0-9_.-]{0,31}`（允许区域代码大写）；设置 `id` 仍为 `[a-z][a-z0-9_]{0,31}`，APP id 规则不变。更新 03 §5.1、04 字段规则，并让测试使用 `zh-CN`/`en-US` 验证。
2. **STRING `max_length` 下限冲突**：03 §5.1 只写 `<=1024`，04 字段规则写 `1..1024`。决定：按 04 使用 **1..1024 字节**；`0` 与 `1025` 都校验失败。更新 03 注释。
3. **选项标签未规定长度**：04 的示例有 `options[].label.zh-CN/en-US`，但文本未明确；决定：选项标签按普通标签同样要求**非空、各 ≤64 字节**（可 NULL 不接受），并在 03/04 中写明。此决定与现有 `label` 字段规则一致。

## Tasks

---

### Task 1: 主机测试骨架与 core_common 错误码

**Files:**
- Create: `tests/host/CMakeLists.txt`
- Create: `tests/host/include/test_support.h`
- Create: `tests/host/include/esp_err.h`
- Create: `tests/host/test_core_common.c`
- Create: `components/core_common/include/nomi/errors.h`

**Interfaces:**
- Consumes: 无。
- Produces: `TEST_ASSERT(condition)` 宏（在返回 `int` 的测试函数中失败时返回 1 并打印文件/行/表达式）；主机 shim `typedef int esp_err_t; #define ESP_OK 0; #define ESP_FAIL -1`；`ESP_ERR_NOMI_*` 宏；CTest target `test_core_common`。

- [ ] **Step 1: 写失败测试、测试骨架与 CMake**

创建 `tests/host/include/test_support.h`：

```c
#ifndef NOMI_HOST_TEST_SUPPORT_H
#define NOMI_HOST_TEST_SUPPORT_H

#include <stdio.h>

#define TEST_ASSERT(condition)                                               \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "%s:%d: assertion failed: %s\n", __FILE__,       \
                    __LINE__, #condition);                                   \
            return 1;                                                        \
        }                                                                    \
    } while (0)

#endif
```

创建 `tests/host/include/esp_err.h`：

```c
#ifndef NOMI_HOST_ESP_ERR_H
#define NOMI_HOST_ESP_ERR_H

typedef int esp_err_t;

#define ESP_OK 0
#define ESP_FAIL -1

#endif
```

创建 `tests/host/test_core_common.c`：

```c
#include <stdio.h>

#include "nomi/errors.h"
#include "test_support.h"

static int test_error_code_values(void)
{
    TEST_ASSERT(ESP_ERR_NOMI_BASE == 0x20000);
    TEST_ASSERT(ESP_ERR_NOMI_NOT_READY == ESP_ERR_NOMI_BASE + 1);
    TEST_ASSERT(ESP_ERR_NOMI_NOT_FOUND == ESP_ERR_NOMI_BASE + 2);
    TEST_ASSERT(ESP_ERR_NOMI_QUEUE_FULL == ESP_ERR_NOMI_BASE + 3);
    TEST_ASSERT(ESP_ERR_NOMI_BUFFER_TOO_SMALL == ESP_ERR_NOMI_BASE + 4);
    TEST_ASSERT(ESP_ERR_NOMI_VALIDATION == ESP_ERR_NOMI_BASE + 5);
    TEST_ASSERT(ESP_ERR_NOMI_SCHEMA_VERSION == ESP_ERR_NOMI_BASE + 6);
    TEST_ASSERT(ESP_ERR_NOMI_CONFLICT == ESP_ERR_NOMI_BASE + 7);
    TEST_ASSERT(ESP_ERR_NOMI_STORAGE_IO == ESP_ERR_NOMI_BASE + 8);
    TEST_ASSERT(ESP_ERR_NOMI_STORAGE_FULL == ESP_ERR_NOMI_BASE + 9);
    TEST_ASSERT(ESP_ERR_NOMI_QUOTA == ESP_ERR_NOMI_BASE + 10);
    TEST_ASSERT(ESP_ERR_NOMI_BUSY == ESP_ERR_NOMI_BASE + 11);
    TEST_ASSERT(ESP_ERR_NOMI_UNAVAILABLE == ESP_ERR_NOMI_BASE + 12);
    TEST_ASSERT(ESP_ERR_NOMI_TIMEOUT == ESP_ERR_NOMI_BASE + 13);
    TEST_ASSERT(ESP_ERR_NOMI_FORBIDDEN == ESP_ERR_NOMI_BASE + 14);
    TEST_ASSERT(ESP_ERR_NOMI_UNSUPPORTED == ESP_ERR_NOMI_BASE + 15);
    TEST_ASSERT(ESP_ERR_NOMI_SECRET_MISSING == ESP_ERR_NOMI_BASE + 16);
    return 0;
}

int main(void)
{
    if (test_error_code_values() != 0) {
        return 1;
    }
    printf("OK: test_core_common\n");
    return 0;
}
```

创建 `tests/host/CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.20)
project(nomi_host_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
enable_testing()

function(nomi_add_host_test name)
  add_executable(${name} ${ARGN})
  target_include_directories(${name} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_common/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_config/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../../components/core_config/private_include)
  target_compile_options(${name} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

nomi_add_host_test(test_core_common test_core_common.c)
```

- [ ] **Step 2: 运行测试确认 RED**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: 编译失败，原因是 `components/core_common/include/nomi/errors.h` 尚未存在（`No such file or directory`）；不能先写出该头文件。

- [ ] **Step 3: 实现 core_common 错误码头文件**

创建 `components/core_common/include/nomi/errors.h`，内容严格为 03 §1.1 的宏名和值：

```c
#ifndef NOMI_ERRORS_H
#define NOMI_ERRORS_H

#include "esp_err.h"

#define ESP_ERR_NOMI_BASE                 0x20000
#define ESP_ERR_NOMI_NOT_READY           (ESP_ERR_NOMI_BASE + 1)
#define ESP_ERR_NOMI_NOT_FOUND           (ESP_ERR_NOMI_BASE + 2)
#define ESP_ERR_NOMI_QUEUE_FULL          (ESP_ERR_NOMI_BASE + 3)
#define ESP_ERR_NOMI_BUFFER_TOO_SMALL    (ESP_ERR_NOMI_BASE + 4)
#define ESP_ERR_NOMI_VALIDATION          (ESP_ERR_NOMI_BASE + 5)
#define ESP_ERR_NOMI_SCHEMA_VERSION      (ESP_ERR_NOMI_BASE + 6)
#define ESP_ERR_NOMI_CONFLICT            (ESP_ERR_NOMI_BASE + 7)
#define ESP_ERR_NOMI_STORAGE_IO          (ESP_ERR_NOMI_BASE + 8)
#define ESP_ERR_NOMI_STORAGE_FULL        (ESP_ERR_NOMI_BASE + 9)
#define ESP_ERR_NOMI_QUOTA               (ESP_ERR_NOMI_BASE + 10)
#define ESP_ERR_NOMI_BUSY                (ESP_ERR_NOMI_BASE + 11)
#define ESP_ERR_NOMI_UNAVAILABLE         (ESP_ERR_NOMI_BASE + 12)
#define ESP_ERR_NOMI_TIMEOUT             (ESP_ERR_NOMI_BASE + 13)
#define ESP_ERR_NOMI_FORBIDDEN           (ESP_ERR_NOMI_BASE + 14)
#define ESP_ERR_NOMI_UNSUPPORTED         (ESP_ERR_NOMI_BASE + 15)
#define ESP_ERR_NOMI_SECRET_MISSING      (ESP_ERR_NOMI_BASE + 16)

#endif
```

- [ ] **Step 4: 重新构建并运行主机测试确认 GREEN**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: `100% tests passed, 0 tests failed out of 1`；`test_core_common` 打印 `OK: test_core_common`。

- [ ] **Step 5: Commit**

```bash
git add tests/host/CMakeLists.txt tests/host/include/test_support.h tests/host/include/esp_err.h tests/host/test_core_common.c components/core_common/include/nomi/errors.h
git commit -m "feat: add host test scaffold and core error codes"
```

---

### Task 2: core_config 类型与 schema 校验

**Files:**
- Create: `components/core_config/include/nomi/config.h`
- Create: `components/core_config/private_include/nomi/config_internal.h`
- Create: `components/core_config/src/config_schema.c`
- Create: `tests/host/config_fixtures.h`
- Create: `tests/host/test_core_config_schema.c`
- Modify: `tests/host/CMakeLists.txt`（加入 `test_core_config_schema` 目标）

**Interfaces:**
- Consumes: `core_common/include/nomi/errors.h`（`esp_err_t`、`ESP_ERR_NOMI_VALIDATION`、`ESP_OK`）；03 §5.1 的 `core_cfg_type_t`、`core_cfg_option_t`、`core_config_setting_t`。
- Produces: `esp_err_t core_config_validate_settings(const core_config_setting_t *settings, size_t count, size_t max_count, bool require_defaults);`。返回 `ESP_OK` 或 `ESP_ERR_NOMI_VALIDATION`；空指针/空 id、非法类型、字段数量、重复 id、标签/帮助/单位长度、默认值、范围、枚举选项、`require_defaults` 任一失败均返回 `ESP_ERR_NOMI_VALIDATION`；不修改输入。它是 `nomi/config_internal.h` 的内部函数，不是 APP 公共 API。

**Schema decisions for this task:** 数值字段的 min/max 始终校验（`min<=max`；NUMBER 必须有限）；仅在 `has_default=true` 时检查默认值。STRING 的 `max_length` 只为 1..1024；`has_default=true` 时默认字符串必须非 NULL 且字节长度不超过 `max_length`。ENUM 的选项值为 `[A-Za-z][A-Za-z0-9_.-]{0,31}`、1..8 项、值唯一、标签非空且各 ≤64 字节；默认值必须等于某个 option 值。

- [ ] **Step 1: 写失败测试和 CMake 目标**

创建 `tests/host/config_fixtures.h`：

```c
#ifndef NOMI_HOST_CONFIG_FIXTURES_H
#define NOMI_HOST_CONFIG_FIXTURES_H

#include "nomi/config.h"

static const core_cfg_option_t fixture_language_options[] = {
    {.value = "zh-CN", .label_zh = "中文", .label_en = "Chinese"},
    {.value = "en-US", .label_zh = "English", .label_en = "English"},
};

static inline core_config_setting_t fixture_bool_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_enabled";
    setting.type = CORE_CFG_TYPE_BOOL;
    setting.has_default = true;
    setting.default_bool = true;
    setting.label_zh = "启用天气";
    setting.label_en = "Enable weather";
    return setting;
}

static inline core_config_setting_t fixture_int_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_refresh_minutes";
    setting.type = CORE_CFG_TYPE_INT;
    setting.has_default = true;
    setting.default_int = 30;
    setting.min_int = 10;
    setting.max_int = 180;
    setting.label_zh = "刷新间隔";
    setting.label_en = "Refresh interval";
    return setting;
}

static inline core_config_setting_t fixture_number_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_latitude";
    setting.type = CORE_CFG_TYPE_NUMBER;
    setting.has_default = true;
    setting.default_number = 22.5;
    setting.min_number = -90.0;
    setting.max_number = 90.0;
    setting.label_zh = "纬度";
    setting.label_en = "Latitude";
    return setting;
}

static inline core_config_setting_t fixture_string_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "weather_location_name";
    setting.type = CORE_CFG_TYPE_STRING;
    setting.has_default = true;
    setting.default_string = "上海";
    setting.max_length = 64;
    setting.label_zh = "位置";
    setting.label_en = "Location";
    return setting;
}

static inline core_config_setting_t fixture_enum_setting(void)
{
    core_config_setting_t setting = {0};
    setting.id = "language";
    setting.type = CORE_CFG_TYPE_ENUM;
    setting.has_default = true;
    setting.default_string = "zh-CN";
    setting.options = fixture_language_options;
    setting.option_count = 2;
    setting.label_zh = "语言";
    setting.label_en = "Language";
    return setting;
}

#endif
```

创建 `tests/host/test_core_config_schema.c`。测试函数均使用 `TEST_ASSERT`（失败返回 1）；必须包含以下断言与边界：

```c
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "config_fixtures.h"
#include "nomi/config.h"
#include "nomi/config_internal.h"
#include "test_support.h"

static const size_t kMaxCount = 32;

static int test_accepts_valid_and_optional_schema(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    TEST_ASSERT(core_config_validate_settings(settings, 5, kMaxCount, true) == ESP_OK);
    TEST_ASSERT(core_config_validate_settings(NULL, 0, kMaxCount, true) == ESP_OK);

    core_config_setting_t optional = fixture_bool_setting();
    optional.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&optional, 1, kMaxCount, false) == ESP_OK);
    TEST_ASSERT(core_config_validate_settings(&optional, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_count_boundaries(void)
{
    core_config_setting_t one = fixture_bool_setting();
    TEST_ASSERT(core_config_validate_settings(NULL, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 2, 1, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 1, 0, false) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_settings(&one, 1, kMaxCount, false) == ESP_OK);

    core_config_setting_t too_many[33];
    for (size_t i = 0; i < 33; ++i) {
        too_many[i] = fixture_bool_setting();
    }
    TEST_ASSERT(core_config_validate_settings(too_many, 33, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    core_config_setting_t thirty_two[32];
    char ids[32][8];
    for (size_t i = 0; i < 32; ++i) {
        int written = snprintf(ids[i], sizeof(ids[i]), "s%02zu", i);
        TEST_ASSERT(written > 0 && written < (int)sizeof(ids[i]));
        thirty_two[i] = fixture_bool_setting();
        thirty_two[i].id = ids[i];
    }
    TEST_ASSERT(core_config_validate_settings(thirty_two, 32, kMaxCount, true) == ESP_OK);
    return 0;
}

static int test_rejects_bad_ids_and_duplicates(void)
{
    core_config_setting_t s = fixture_bool_setting();
    char max_id[33];
    memset(max_id, 'a', 32);
    max_id[32] = '\0';
    s.id = max_id;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);

    char too_long_id[34];
    memset(too_long_id, 'a', 33);
    too_long_id[33] = '\0';
    const char *bad_ids[] = {"", "Show", "1show", "show-seconds", "show.seconds", too_long_id};
    for (size_t i = 0; i < sizeof(bad_ids) / sizeof(bad_ids[0]); ++i) {
        s = fixture_bool_setting();
        s.id = bad_ids[i];
        TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    }

    core_config_setting_t duplicate[2] = {fixture_bool_setting(), fixture_bool_setting()};
    TEST_ASSERT(core_config_validate_settings(duplicate, 2, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_bad_types_and_text(void)
{
    core_config_setting_t s = fixture_bool_setting();
    s.type = (core_cfg_type_t)99;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    char max_label[65];
    char too_long_label[66];
    char max_help[161];
    char too_long_help[162];
    char max_unit[17];
    char too_long_unit[18];
    memset(max_label, 'a', 64);
    max_label[64] = '\0';
    memset(too_long_label, 'a', 65);
    too_long_label[65] = '\0';
    memset(max_help, 'a', 160);
    max_help[160] = '\0';
    memset(too_long_help, 'a', 161);
    too_long_help[161] = '\0';
    memset(max_unit, 'a', 16);
    max_unit[16] = '\0';
    memset(too_long_unit, 'a', 17);
    too_long_unit[17] = '\0';

    s = fixture_bool_setting();
    s.label_zh = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.label_zh = "";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.label_zh = max_label;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.label_zh = too_long_label;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_bool_setting();
    s.label_en = "";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);

    s = fixture_bool_setting();
    s.help_zh = max_help;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.help_zh = too_long_help;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.help_zh = NULL;
    s.unit = max_unit;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.unit = too_long_unit;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_int_and_number_rules(void)
{
    core_config_setting_t s = fixture_int_setting();
    s.min_int = 181;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_int_setting();
    s.default_int = 9;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_int = 181;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_int = 10;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.default_int = 180;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.has_default = false;
    s.default_int = 999;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);

    s = fixture_number_setting();
    s.min_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.max_number = INFINITY;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = 1.0;
    s.max_number = 0.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = NAN;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.max_number = INFINITY;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.min_number = 1.0;
    s.max_number = 0.0;
    s.has_default = false;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = INFINITY;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = -91.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s = fixture_number_setting();
    s.default_number = 90.0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.has_default = false;
    s.default_number = NAN;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    return 0;
}

static int test_string_rules(void)
{
    core_config_setting_t s = fixture_string_setting();
    s.max_length = 0;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.max_length = 1025;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.max_length = 1;
    s.default_string = "a";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.max_length = 1024;
    s.default_string = "上海";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.max_length = 3;
    s.default_string = "中";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    s.default_string = "中文";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_string = "abcd";
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.default_string = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    s.has_default = false;
    s.default_string = NULL;
    TEST_ASSERT(core_config_validate_settings(&s, 1, kMaxCount, false) == ESP_OK);
    return 0;
}

static int test_enum_rules(void)
{
    core_config_setting_t e = fixture_enum_setting();
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);

    e.options = NULL;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    e = fixture_enum_setting();
    e.option_count = 0;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, false) == ESP_ERR_NOMI_VALIDATION);
    e = fixture_enum_setting();
    e.default_string = "fr";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);

    core_cfg_option_t options[2] = {
        fixture_language_options[0], fixture_language_options[1],
    };
    e = fixture_enum_setting();
    e.options = options;
    e.default_string = "zh-CN";
    options[1].value = "Bad";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[1].value = "zh-CN";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[1].value = "en-US";
    options[0].label_zh = NULL;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_zh = "中文";
    options[0].label_en = "";
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_en = "Chinese";
    char max_option_label[65];
    char too_long_option_label[66];
    memset(max_option_label, 'a', 64);
    max_option_label[64] = '\0';
    memset(too_long_option_label, 'a', 65);
    too_long_option_label[65] = '\0';
    options[0].label_zh = max_option_label;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[0].label_zh = too_long_option_label;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[0].label_zh = "中文";

    const char *invalid_option_values[] = {"", "-bad", "bad value", "bad!", "中文"};
    for (size_t i = 0; i < sizeof(invalid_option_values) / sizeof(invalid_option_values[0]); ++i) {
        options[1].value = invalid_option_values[i];
        TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    }
    char max_option_value[33];
    char too_long_option_value[34];
    memset(max_option_value, 'a', 32);
    max_option_value[32] = '\0';
    memset(too_long_option_value, 'a', 33);
    too_long_option_value[33] = '\0';
    options[1].value = max_option_value;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    options[1].value = too_long_option_value;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    options[1].value = "en-US";

    core_cfg_option_t many[9];
    char values[9][4];
    for (size_t i = 0; i < 9; ++i) {
        int written = snprintf(values[i], sizeof(values[i]), "v%zu", i);
        TEST_ASSERT(written > 0 && written < (int)sizeof(values[i]));
        many[i].value = values[i];
        many[i].label_zh = "选项";
        many[i].label_en = "Option";
    }
    e = fixture_enum_setting();
    e.options = many;
    e.option_count = 9;
    e.default_string = values[0];
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_ERR_NOMI_VALIDATION);
    e.option_count = 8;
    TEST_ASSERT(core_config_validate_settings(&e, 1, kMaxCount, true) == ESP_OK);
    return 0;
}

int main(void)
{
    int failed = 0;
    failed |= test_accepts_valid_and_optional_schema();
    failed |= test_count_boundaries();
    failed |= test_rejects_bad_ids_and_duplicates();
    failed |= test_rejects_bad_types_and_text();
    failed |= test_int_and_number_rules();
    failed |= test_string_rules();
    failed |= test_enum_rules();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_config_schema\n");
    return 0;
}
```

修改 `tests/host/CMakeLists.txt`，在 `nomi_add_host_test(test_core_common ...)` 后加入：

```cmake
nomi_add_host_test(test_core_config_schema
  test_core_config_schema.c
  ../../components/core_config/src/config_schema.c)
```

- [ ] **Step 2: 运行测试确认 RED**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: 构建失败，原因是 `components/core_config/include/nomi/config.h`、`config_internal.h` 和 `config_schema.c` 尚未实现（或 `test_core_config_schema` 找不到源文件）；不得先写实现。

- [ ] **Step 3: 实现 config.h、config_internal.h 与 config_schema.c**

创建 `components/core_config/include/nomi/config.h`：完整定义 03 §5.1 的以下类型，字段名和类型不加改动：

```c
#ifndef NOMI_CONFIG_H
#define NOMI_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"

typedef enum {
    CORE_CFG_TYPE_BOOL = 0,
    CORE_CFG_TYPE_INT,
    CORE_CFG_TYPE_NUMBER,
    CORE_CFG_TYPE_STRING,
    CORE_CFG_TYPE_ENUM
} core_cfg_type_t;

typedef struct {
    const char *value;
    const char *label_zh;
    const char *label_en;
} core_cfg_option_t;

typedef struct core_config_setting {
    const char *id;
    core_cfg_type_t type;
    bool has_default;
    bool default_bool;
    int32_t default_int;
    double default_number;
    const char *default_string;

    int32_t min_int, max_int;
    double min_number, max_number;
    uint32_t max_length;

    const core_cfg_option_t *options;
    uint8_t option_count;

    const char *unit;
    const char *label_zh;
    const char *label_en;
    const char *help_zh;
    const char *help_en;
} core_config_setting_t;

typedef struct {
    const char *id;
    bool reset_to_default;
    core_cfg_type_t type;
    bool b;
    int32_t i;
    double n;
    const char *s;
} core_config_value_t;

typedef struct {
    uint32_t generation;
    uint32_t schema_version;
} core_config_patch_result_t;

#endif
```

创建 `components/core_config/private_include/nomi/config_internal.h`（本任务只声明 schema 校验，Task 3 再加 `core_config_validate_value`）：

```c
#ifndef NOMI_CONFIG_INTERNAL_H
#define NOMI_CONFIG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "nomi/config.h"

esp_err_t core_config_validate_settings(const core_config_setting_t *settings,
                                        size_t count,
                                        size_t max_count,
                                        bool require_defaults);

#endif
```

实现 `components/core_config/src/config_schema.c`：按 Interfaces 的语义逐项校验，使用 03 的 schema 约束与上面的 Schema decisions；不要修改输入，不依赖 `esp_err_t` 以外未在核心头里定义的宏。实现要求：

- 先校验 `count > max_count`、`count > 0 && settings == NULL`，再做字段遍历（这样数量错误不会读取越界字段）。
- 设置 id 用 `^[a-z][a-z0-9_]{0,31}$` 的手写 ASCII 校验（字符与长度，不依赖 locale）；重复 id 用 `strcmp` 检查。
- 类型必须落在 `CORE_CFG_TYPE_BOOL..CORE_CFG_TYPE_ENUM`；未知类型返回校验错误。
- `label_zh`/`label_en` 非空、字节长度 ≤64；`help_*` 为 NULL 或字节长度 ≤160；`unit` 为 NULL 或字节长度 ≤16。
- `require_defaults` 为真时，每个字段的 `has_default` 必须为真（0 个字段时循环不触发，合法）。
- 默认/范围：INT `min<=max` 且默认落在闭区间；NUMBER `min/max/default` 必须 `isfinite`、`min<=max`、默认（若存在）落在闭区间；STRING `1 <= max_length <= 1024` 且默认（若存在）非 NULL 且字节长度 ≤`max_length`；BOOL 无附加约束；ENUM options 非 NULL、选项 1..8、值符合 `[A-Za-z][A-Za-z0-9_.-]{0,31}` 且唯一、标签非空 ≤64、默认（若存在）非 NULL 且等于某个选项值。
- 只有 `has_default=true` 才校验默认字段；`has_default=false` 时忽略默认值字段（不读取/比较它们）。
- 返回 `ESP_OK` 或 `ESP_ERR_NOMI_VALIDATION`，不写全局变量。

- [ ] **Step 4: 运行主机测试确认 GREEN**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: `100% tests passed, 0 tests failed out of 2`，并且 `test_core_config_schema` 打印 `OK: test_core_config_schema`。

- [ ] **Step 5: Commit**

```bash
git add components/core_config/include/nomi/config.h components/core_config/private_include/nomi/config_internal.h components/core_config/src/config_schema.c tests/host/config_fixtures.h tests/host/test_core_config_schema.c tests/host/CMakeLists.txt
git commit -m "feat: validate configuration schemas"
```

---

### Task 3: 单值校验（值类型、范围、长度、枚举、reset）

**Files:**
- Create: `components/core_config/src/config_value.c`
- Modify: `components/core_config/private_include/nomi/config_internal.h`（声明 `core_config_validate_value`）
- Create: `tests/host/test_core_config_value.c`
- Modify: `tests/host/CMakeLists.txt`（加入 `test_core_config_value` 目标）

**Interfaces:**
- Consumes: 03 §5.1 的 `core_config_setting_t`/`core_config_value_t`；`core_common` 的 `ESP_ERR_NOMI_VALIDATION`/`ESP_OK`；Task 2 的 `nomi/config.h` 与已校验 schema 约定。
- Produces: `esp_err_t core_config_validate_value(const core_config_setting_t *settings, size_t count, const core_config_value_t *value);`。只有 `ESP_OK`/`ESP_ERR_NOMI_VALIDATION`；未知 id、空 id、错误 type、非重置值的范围/长度/枚举/有限数失败均返回 `ESP_ERR_NOMI_VALIDATION`。不检查 patch 重复项、跨字段规则（如经纬度成对）、generation、持久化；这些由后续 `core_config` patch 计划实现。

- [ ] **Step 1: 写失败测试**

创建 `tests/host/test_core_config_value.c`：

```c
#include <math.h>
#include <stdio.h>

#include "config_fixtures.h"
#include "nomi/config.h"
#include "nomi/config_internal.h"
#include "test_support.h"

static int test_accepts_valid_values(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = true};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 10};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.i = 180;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = -90.0};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.n = 90.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "上海"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "zh-CN"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value.s = "en-US";
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    return 0;
}

static int test_reset_rules(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {
        .id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT,
        .reset_to_default = true, .i = 9999,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){
        .id = "weather_location_name", .type = CORE_CFG_TYPE_STRING,
        .reset_to_default = true, .s = NULL,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_OK);
    value = (core_config_value_t){
        .id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_STRING,
        .reset_to_default = true,
    };
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_wrong_types_and_ranges(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_value_t value = {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 9};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.i = 181;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value = (core_config_value_t){.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_STRING};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    value = (core_config_value_t){.id = "weather_latitude", .type = CORE_CFG_TYPE_NUMBER, .n = NAN};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = INFINITY;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = -91.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.n = 91.0;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    value = (core_config_value_t){.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "fr"};
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = NULL;
    TEST_ASSERT(core_config_validate_value(settings, 5, &value) == ESP_ERR_NOMI_VALIDATION);

    core_config_setting_t short_string = fixture_string_setting();
    short_string.max_length = 3;
    core_config_setting_t short_settings[] = {short_string};
    value = (core_config_value_t){.id = "weather_location_name", .type = CORE_CFG_TYPE_STRING, .s = "中"};
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_OK);
    value.s = "中文";
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = "abcd";
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.s = NULL;
    TEST_ASSERT(core_config_validate_value(short_settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_rejects_bad_ids_and_pointers(void)
{
    core_config_setting_t settings[] = {fixture_bool_setting()};
    core_config_value_t value = {.id = "unknown", .type = CORE_CFG_TYPE_BOOL, .b = true};
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.id = NULL;
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    value.id = "weather_enabled";
    TEST_ASSERT(core_config_validate_value(NULL, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_value(settings, 1, NULL) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_validate_value(NULL, 0, &value) == ESP_ERR_NOMI_VALIDATION);
    value = (core_config_value_t){
        .id = "weather_enabled", .type = CORE_CFG_TYPE_INT, .reset_to_default = true,
    };
    TEST_ASSERT(core_config_validate_value(settings, 1, &value) == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

int main(void)
{
    int failed = 0;
    failed |= test_accepts_valid_values();
    failed |= test_reset_rules();
    failed |= test_rejects_wrong_types_and_ranges();
    failed |= test_rejects_bad_ids_and_pointers();
    if (failed != 0) {
        return 1;
    }
    printf("OK: test_core_config_value\n");
    return 0;
}
```

在 `tests/host/CMakeLists.txt` 的 `nomi_add_host_test(test_core_config_schema ...)` 后加入：

```cmake
nomi_add_host_test(test_core_config_value
  test_core_config_value.c
  ../../components/core_config/src/config_value.c)
```

- [ ] **Step 2: 运行测试确认 RED**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: 构建失败，原因是 `core_config_validate_value` 未声明/未实现，或 `config_value.c` 尚未存在；不得先写实现。

- [ ] **Step 3: 实现 config_value.c 与内部声明**

在 `nomi/config_internal.h` 中加入：

```c
esp_err_t core_config_validate_value(const core_config_setting_t *settings,
                                     size_t count,
                                     const core_config_value_t *value);
```

实现 `components/core_config/src/config_value.c`：

- `settings == NULL && count > 0`、`value == NULL`、`value->id == NULL/空`、`count == 0` 都返回 `ESP_ERR_NOMI_VALIDATION`。
- 按 `value->id` 在 schema 中查找唯一 setting；找不到返回校验错误（不是 `ESP_ERR_NOMI_NOT_FOUND`）。不要修改 schema/value。
- `value->type` 必须等于 setting 的 type；即使 `reset_to_default=true` 也先校验 type，不匹配返回校验错误。
- `reset_to_default=true` 且 type 匹配时直接返回 `ESP_OK`，不读取/校验 `b`/`i`/`n`/`s`。
- 非重置：BOOL 通过；INT 校验闭区间；NUMBER 校验 `isfinite` 与闭区间；STRING 校验 `s != NULL` 且 `strlen(s) <= max_length`；ENUM 校验 `s` 等于某个 option value。其他类型返回校验错误。
- 不检查 `settings` 中重复 id、不检查跨字段约束、不写全局状态。只使用 `nomi/config.h` 的字段和 C 标准库。

- [ ] **Step 4: 运行主机测试确认 GREEN**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: `100% tests passed, 0 tests failed out of 3`，并且 `test_core_config_value` 打印 `OK: test_core_config_value`。

- [ ] **Step 5: Commit**

```bash
git add components/core_config/src/config_value.c components/core_config/private_include/nomi/config_internal.h tests/host/test_core_config_value.c tests/host/CMakeLists.txt
git commit -m "feat: validate single configuration values"
```

---

### Task 4: CI、设计文档、追溯与完整验证

**Files:**
- Create: `scripts/tests/test_host_workflow.py`
- Create: `.github/workflows/host-tests.yml`
- Modify: `docs/design/03-Core服务接口规范.md`
- Modify: `docs/design/04-控制面协议规范.md`
- Modify: `docs/design/07-测试与验收规范.md`
- Modify: `docs/design/traceability/README.md`
- Create: `docs/design/traceability/framework.csv`

**Interfaces:**
- Consumes: Tasks 1–3 的主机测试和源码；现有设计门禁与 CI 约定。
- Produces: 在 PR 与 push `main` 上运行 CMake/CTest 的主机测试工作流；03/04/07 与本计划决定的同步文本；追溯表新增 schema/单值测试行。

- [ ] **Step 1: 写主机 CI 工作流的内容测试**

创建 `scripts/tests/test_host_workflow.py`：

```python
import unittest
from pathlib import Path

WORKFLOW = Path(__file__).resolve().parents[2] / ".github" / "workflows" / "host-tests.yml"


class HostTestsWorkflowTests(unittest.TestCase):
    def test_host_workflow_runs_host_c_tests(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        required = [
            "name: host-tests",
            "pull_request:",
            "push:",
            "branches: [main]",
            "permissions:",
            "contents: read",
            "cmake -S tests/host -B build/host",
            "cmake --build build/host",
            "ctest --test-dir build/host --output-on-failure",
        ]
        for item in required:
            with self.subTest(item=item):
                self.assertIn(item, text)


if __name__ == "__main__":
    unittest.main()
```

Run:

```bash
python3 -m unittest discover -s scripts/tests -p 'test_host_workflow.py' -v
```

Expected: FAIL/ERROR，因为 `.github/workflows/host-tests.yml` 尚不存在。

- [ ] **Step 2: 创建主机测试工作流**

创建 `.github/workflows/host-tests.yml`：

```yaml
name: host-tests

on:
  pull_request:
  push:
    branches: [main]

permissions:
  contents: read

jobs:
  host-tests:
    runs-on: ubuntu-latest
    steps:
      - name: Check out repository
        uses: actions/checkout@v4

      - name: Configure host tests
        run: cmake -S tests/host -B build/host

      - name: Build host tests
        run: cmake --build build/host

      - name: Run host tests
        run: ctest --test-dir build/host --output-on-failure
```

- [ ] **Step 3: 运行主机与工作流测试确认 GREEN**

Run:

```bash
python3 -m unittest discover -s scripts/tests -p 'test_host_workflow.py' -v
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Expected: `test_host_workflow_runs_host_c_tests` PASS；CTest `100% tests passed, 0 tests failed out of 3`。

- [ ] **Step 4: 同步设计文档与追溯**

修改 `docs/design/03-Core服务接口规范.md`：

- 顶部修订行追加：`> 修订（2026-12-30）：枚举选项值允许大小写 ASCII；STRING max_length 为 1..1024；补充内部 schema/单值校验辅助函数。`
- `core_cfg_option_t` 的 `value` 注释改为 `稳定 ASCII 值；[A-Za-z][A-Za-z0-9_.-]{0,31}`；为 `label_zh`/`label_en` 注明非空、各 ≤64 字节。
- `core_config_setting_t.max_length` 注释改为 `STRING 必填，1..1024 字节`。
- 在 API-20 后增加“实现辅助（内部）”小节，声明：
  - `esp_err_t core_config_validate_settings(const core_config_setting_t *settings, size_t count, size_t max_count, bool require_defaults);`
  - 语义：按 API-20 校验；`settings=NULL,count=0` 合法；`count>max_count` 或 `settings=NULL,count>0` 返回 `ESP_ERR_NOMI_VALIDATION`；`require_defaults` 为真时每个字段必须有默认；返回 `ESP_OK`/`ESP_ERR_NOMI_VALIDATION`；无状态、不修改输入；具体正文按本计划 Task 2 的规则。
  - `esp_err_t core_config_validate_value(const core_config_setting_t *settings, size_t count, const core_config_value_t *value);`
  - 语义：单值校验；未知 id 返回 `ESP_ERR_NOMI_VALIDATION`；`reset_to_default=true` 仍检查 type；不做 patch 合并、重复项、跨字段、generation、持久化；具体规则按 Task 3。
  - 明确这两个函数位于 `nomi/config_internal.h`，不是 APP 公共 API；不改变 API-21..25 的公开契约。

修改 `docs/design/04-控制面协议规范.md`：

- 字段规则表中的 `options` 行改为：`enum` 必须提供 1..8 项，`value` 为 `[A-Za-z][A-Za-z0-9_.-]{0,31}` 且唯一，`label` 必填 `zh-CN`/`en-US` 且各 ≤64 字节。
- 不改 `id` 规则、`max_length` 的 `1..1024` 规则或其它字段规则。

修改 `docs/design/07-测试与验收规范.md`：

- 主机单元测试行的工具列改为：`C11 + CMake/CTest（tests/host）+ 轻量 TEST_ASSERT；mock 依赖`。
- 不修改目标组件测试使用 ESP-IDF Unity 的规划；不把本计划未实现的 T-UNIT-SCHEMA-02 标为已完成。

创建 `docs/design/traceability/framework.csv`，内容为表头 + 2 行：

```csv
id,kind,title,design_ref,test_ref,status,notes
T-UNIT-SCHEMA-01,test,设置 schema 校验,docs/design/03-Core服务接口规范.md;docs/design/04-控制面协议规范.md;docs/design/07-测试与验收规范.md,tests/host/test_core_config_schema.c,implemented,schema 校验辅助与主机测试已实现；core_config 注册/持久化与 APP Descriptor 集成后续
T-UNIT-SCHEMA-02,test,配置 patch 语义,docs/design/03-Core服务接口规范.md;docs/design/07-测试与验收规范.md,tests/host/test_core_config_value.c,planned,单值校验辅助与测试已实现；patch 合并/generation/跨字段/持久化仍待后续计划
```

修改 `docs/design/traceability/README.md` 的“当前文件”节，在 `guardrails.csv` 行后加入：

```markdown
- `framework.csv`：登记 `T-UNIT-SCHEMA-01`（`implemented`：schema 校验辅助与主机测试）与 `T-UNIT-SCHEMA-02`（`planned`：单值校验子集已有测试；patch 合并/跨字段/持久化待后续）。
```

- [ ] **Step 5: 运行完整测试与设计门禁**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
python3 -m unittest discover -s scripts/tests -v
python3 scripts/checks/run_all.py --repo-root . --base "$BASE_SHA" --head HEAD
```

取执行开始时 ledger 记录的分支 base 作为 `BASE_SHA`。Expected:

- CTest：`100% tests passed, 0 tests failed out of 3`；
- Python tests：PASS，failures/errors 为 0；
- `run_all`：`OK: 5 checks passed`（含 docs sync；本分支有 03/04/07 的设计更新）；
- YAML 工作流语义：`host-tests.yml` 触发 PR/push 并运行三个 CMake/CTest 命令。

如果 docs sync 或其它门禁失败，修复并重新运行，不能跳过/放宽检查。不要在此步骤声称 GitHub Actions 已实际运行；首次远端结果以推送后实际运行记录为准。

- [ ] **Step 6: Commit**

```bash
git add .github/workflows/host-tests.yml scripts/tests/test_host_workflow.py docs/design/03-Core服务接口规范.md docs/design/04-控制面协议规范.md docs/design/07-测试与验收规范.md docs/design/traceability/README.md docs/design/traceability/framework.csv
git commit -m "ci: run host tests and record config validation coverage"
```

---

## Spec Coverage and Deferred Scope

| 规格/要求 | 本计划对应 | 状态 |
| --- | --- | --- |
| API-20：schema 字段数量、类型、默认、范围、标签/帮助/单位、枚举规则 | Task 2 的 `core_config_validate_settings` 与 `test_core_config_schema.c`；`T-UNIT-SCHEMA-01` 标记为 implemented | 只覆盖校验辅助；注册/Descriptor 集成在后续计划 |
| API-23 中“单个 value 的未知键/类型/范围/长度/枚举/reset”校验 | Task 3 的 `core_config_validate_value` 与 `test_core_config_value.c`；`T-UNIT-SCHEMA-02` 保持 planned | 不覆盖 patch 合并、重复键、generation、持久化、跨字段约束 |
| 03 的公共类型与 `core_common` 错误码 | Task 1/2 的头文件与断言 | 完成本计划所声明的类型/错误码 |
| 01 ARC-01/05 依赖方向、无 APP 私有头 | 本计划所有组件源文件只包含 Core/标准库头；Task 4 设计门禁 | 由用户落地后的 `check_boundaries` 验证 |
| 07 测试工具与自动化 | Task 1–4 的主机 CMake/CTest、host-tests workflow | 目标板/ESP-IDF Unity 不在本计划内 |
| 设计文档与追溯同步 | Task 4 的 03/04/07/traceability 更新 | 同级分支内完成 |

**明确不在本计划**：`core_config` 完整 public API、NVS/FATFS/JSON 持久化、config patch 合并/跨字段约束、`app_sdk` 描述符校验、`app_registry`/`app_shell`、`core_ui`、`core_net`/`core_time`/`core_weather`、Today、管理中心、ESP-IDF 工程/目标构建/分区/刷写与任何 APP 代码。后续计划按 Scope 节列出的顺序分别用 `writing-plans` 编写并评审。
