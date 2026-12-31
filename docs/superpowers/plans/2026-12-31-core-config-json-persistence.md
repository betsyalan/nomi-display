# core_config 注册、读取、patch 与 JSON/NVS 持久化 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），按 `executing-plans` 本地内联执行并完成实现与主机验证（2026-12-31）；最终 whole-branch review 与合并结果见提交历史/最终验证报告。
> 最终评审（2026-12-31）：With fixes — 0 Critical / 1 Important / 8 Minor。Important 已修复：读取时先识别 `format_version`/`schema_version`，高版本即使后续 header 缺省或形状改变仍按只读保留，绝不落入可写默认状态后被 patch 覆盖；新增核心/APP/codec RED→GREEN 回归。8 项 Minor 延后并记录于最终报告；主机层高版本识别受 8 KiB/16 KiB 读取上限限制，2d 目标后端/更高层须在写入前识别超限高版本文件，禁止覆盖。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 在主机可测层实现 03 §5 的 `core_config` 核心/APP 配置读取、APP schema 注册、带版本与 generation 的 patch、Core listener、JSON 编解码与 NVS/受管文件持久化；JSON 库采用用户于 2026-12-31 确认的 cJSON。

**Architecture:** `core_storage` 新增内部 NVS 门面（可注入后端）和 `/data/apps/<app_id>/config.json` 受管文件读写辅助；`core_config` 用 vendored cJSON v1.7.19 做格式层编解码，用文件内单例引擎保存核心配置快照、APP 配置快照、generation、read-only 状态与 listener；核心配置写 NVS `nomi_cfg/core`，APP 配置写受管文件，所有持久化失败保持旧内存值和旧 generation。本计划只做主机层，真实 FreeRTOS/NVS/FATFS 与目标构建由 2d 接入。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang 或 GCC；vendored cJSON v1.7.19（MIT）。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §5、§7.2；[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §4/§5/§7；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3；[ADR-0002](../../design/adr/0002-配置与数据持久化格式.md)。

## Scope and Decisions

- 本计划覆盖：核心配置 schema v1（03 §5.2 的 9 个字段）、核心配置读写/patch/listener、APP schema 注册与 APP 配置读写/patch/加载迁移、JSON 格式校验、NVS 与 APP 配置受管文件持久化。
- 用户确认：JSON 库使用 **cJSON v1.7.19**，以 MIT 许可证 vendored 到 `components/cjson/`，不依赖 ESP-IDF 自带副本；核心配置私有层封装 cJSON，其他组件不得直接 include 其私有 JSON 辅助。
- 不包含：`nomi.apps-state` / 启用/顺序/当前 APP（属于 App Shell 计划 3 的核心状态）；天气缓存（`core_weather`）；`core_log`；控制面协议/管理中心；App SDK 封装；真实 ESP-IDF/NVS/FATFS 后端与目标构建（2d）；FreeRTOS 锁/并发任务归属（2d；本层为单线程主机语义）。
- 关键持久化语义：
  - 核心 blob 缺失/JSON 或外层格式无效/NVS 读取失败 → 有效值回默认、generation=0、可写；`format_version > 1` 或 `schema_version` 高于支持版本 → **只读**，用默认/可识别字段，读取成功不报错，保留原 blob，任何非空 patch 返回 `ESP_ERR_NOMI_SCHEMA_VERSION`。
  - APP 配置缺失/完全损坏 → 默认值、generation=0；`schema_version` 低于注册版本 → 缺字段默认、非法字段默认、未知字段忽略、不自动重写，下一次成功 patch 写当前 schema；高于注册版本或 `format_version > 1` → 只读、拒绝 patch、不重写文件。
  - 所有 patch 先完成参数/schema/generation/值/重复 id/跨字段校验，再复制当前有效值做补丁，最后才序列化并持久化；持久化失败不改变内存有效值/generation，不调用 listener。
  - **空 patch**（`count == 0`）不写存储、不递增 generation、不调用 listener；仍校验 schema_version 与 expected_generation，成功返回当前 generation。
  - patch 中出现重复 id 返回 `ESP_ERR_NOMI_VALIDATION`。
  - 核心经纬度必须在**补丁应用后的最终状态**成对：只有一项存在（含只重置其中一项）返回 `VALIDATION`；加载到不完整对的 blob 时两项都视为未设置。
  - generation `UINT32_MAX` 时不再写入，patch 返回 `ESP_ERR_NOMI_CONFLICT` 并在 result 返回当前 `UINT32_MAX`（0 保留给尚无持久化配置）。
  - 序列化上限：核心 blob ≤8 KiB、APP 整个文件 ≤16 KiB、APP `values` ≤8 KiB；超过返回 `ESP_ERR_NOMI_QUOTA`，不写存储。
  - 读取的字符串/enum getter：`*inout_len` 是容量/输出实际字节数（含 NUL）；容量不足返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写回所需长度，不写 `out`。
  - 错误优先级（config 读写类）：未配置 → `NOT_READY`；非法参数/格式/类型/值 → `VALIDATION`；格式合法但 app 未注册/字段未知/核心可选字段未设置 → `NOT_FOUND`；版本不匹配/只读 → `SCHEMA_VERSION`；generation 冲突 → `CONFLICT`。
  - Core listener 在所有**成功且非空**的 patch 提交后按注册顺序调用，签名为 `(const char *app_id, void *ctx)`，核心 patch 传 `NULL`、APP patch 传 app_id；APP 的 `on_config` 不由本层触发（由 App Shell 后续消费 listener/APP 状态）。listener 不得重入 patch。
  - `core_config_configure` 加载核心 blob 失败按上面的 fallback 处理并返回 `ESP_OK`；只有配置结构/指针无效返回 `VALIDATION`，内存分配失败返回 `ESP_ERR_NO_MEM`。核心配置在无核心 NVS 时也可由 APP 注册正常使用。
  - `core_config_register_app` 要求 `core_storage` 已配置；若存储未配置返回 `NOT_READY` 且不注册部分状态。已配置存储但文件读取/恢复出现 I/O 错误时，APP 以默认值注册成功，后续读取走当前有效值，后续写入返回存储错误；高于版本的只读标记只在成功解析到版本时设置。
  - APP 配置 schema 使用既有 `core_config_validate_settings(..., max_count=32, require_defaults=true)`；APP `settings_version` 必须 ≥1；重复注册同一 app_id 返回 `VALIDATION`。
  - 错误码额外使用 ESP-IDF 标准 `ESP_ERR_NO_MEM`（host shim 增加 `#define ESP_ERR_NO_MEM 0x101`），不新增 `ESP_ERR_NOMI_*`。
  - 本层使用 malloc/realloc 持有 engine 快照与字符串（配置总大小受上限约束），不引入堆抽象；host 测试不模拟 OOM，除非后续计划加入分配器钩子。
  - cJSON 不得暴露给 APP/公共头；`config_json.c` 是 core_config 私有封装，必须在解析时拒绝尾部垃圾、重复 key、嵌入 NUL/`\u0000` 与非有限数，只接受固定 schema 的扁平标量。

## Review Focus

1. **畸形 JSON/边界输入** — 尾部垃圾、重复 key、嵌套 values、null/数组中非法值、嵌入 `\u0000`、非有限/超范围数字、超长字符串必须返回 `VALIDATION` 或按字段回退默认，不能崩溃、截断或把非法值写入；由 Task 3 的 JSON codec 测试和 Task 4/5 的加载测试覆盖。
2. **版本降级安全** — 高 `format_version`/`schema_version` 文件必须只读、保留原文、拒绝 patch；未知字段不得因“读取即回写”被丢弃；由 Task 4/5 覆盖。
3. **持久化失败原子性** — NVS set/commit 失败、APP 文件写入/空间检查失败时，内存有效值/generation 不变、listener 不调用、旧文件保持有效；空 patch 不写不递增；由 Task 4/5 覆盖。
4. **跨字段与可选字段** — 经纬度最终状态成对（包括加载不完整 blob、只重置一项）、核心可选字符串/NUMBER 未设置返回 `NOT_FOUND`、reset_to_default 恢复默认或清空；由 Task 4 覆盖。
5. **容量/溢出** — generation `UINT32_MAX`、APP 32 字段/values 8 KiB、核心 8 KiB、APP 文件 16 KiB、getter 缓冲不足；由 Task 2–5 覆盖。

## File Structure

- Create `components/cjson/{cJSON.c,cJSON.h,LICENSE,README.md,CMakeLists.txt}` — vendored cJSON v1.7.19（MIT，固定校验和）。
- Create `components/core_storage/src/storage_nvs.c` — 内部 NVS 门面（命名/长度校验、read/write/erase/commit）；修改 `components/core_storage/private_include/nomi/storage_internal.h`。
- Modify `components/core_storage/src/storage_path.c`、`components/core_storage/src/storage_app_api.c` — `/data/apps/<app_id>/config.json` 路径与受管读写辅助（复用现有 `storage_managed_file.c`、已配置的 work_buf/backend）。
- Create `components/core_config/src/config_core_schema.c`（核心 schema v1 + 常量）、`components/core_config/src/config_json.c`（cJSON 封装）、`components/core_config/src/config_engine.c`（configure/register/get/patch/listener）。
- Create `components/core_config/private_include/nomi/config_json.h`（JSON doc 类型与编解码接口）；修改 `components/core_config/private_include/nomi/config_internal.h` 与 `components/core_config/include/nomi/config.h`。
- Create tests: `tests/host/fake_nvs_backend.{h,c}`、`test_core_storage_nvs.c`、`test_core_storage_config_file.c`、`test_core_config_json.c`、`test_core_config_engine.c`；修改 `tests/host/CMakeLists.txt`、`tests/host/include/esp_err.h`、`tests/host/test_core_storage_path.c`。
- Docs sync（Task 6）：`docs/design/01-系统架构与线程模型.md`、`03-Core服务接口规范.md`、`05-数据与存储格式规范.md`、`07-测试与验收规范.md`、`docs/design/traceability/{framework.csv,README.md}`、`README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`。

## Global Constraints

- 只使用 C11 与标准库、项目内组件和 vendored cJSON；主机测试不依赖 ESP-IDF、网络或硬件。目标平台仍是 ESP-IDF 6.0.2，但本计划不执行 IDF 构建。
- 主机测试编译选项保持 `-Wall -Wextra -Werror -UNDEBUG`；所有新测试必须由 CTest 发现。
- 不修改既有 `core_storage` 公共文件 API 行为与既有 42/5/14 个测试的断言；APP 配置路径保留名由内部辅助使用，公共 APP API 仍拒绝 `config.json`。
- 所有 `ESP_ERR_NOMI_*` 名称/数值沿用 `nomi/errors.h`；仅向 host shim 增加标准 `ESP_ERR_NO_MEM`。
- 不提交构建产物、秘密、设备数据或真实密钥；cJSON 只 vendoring 上游声明文件与 MIT 许可证。
- TDD：每个任务先写测试并运行看到 RED，再写最小实现达到 GREEN；不得删除/放宽断言。每任务提交前运行 CTest；Task 6 完成前运行完整 CTest、Python 门禁测试、`run_all.py` 与 ASan/UBSan。
- 设计同步：Task 6 更新上述设计/追溯/状态文档；计划中的历史任务文本不回溯改写已提交历史。
- 子计划范围：不含 `nomi.apps-state`、天气缓存、App SDK、控制面/管理中心、真实目标后端或并发锁；这些留给后续计划。

---

### Task 1: core_storage 内部 NVS 门面与假 NVS 后端

**Files:**
- Modify: `components/core_storage/private_include/nomi/storage_internal.h`
- Create: `components/core_storage/src/storage_nvs.c`
- Create: `tests/host/fake_nvs_backend.h`, `tests/host/fake_nvs_backend.c`
- Create: `tests/host/test_core_storage_nvs.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Produces constants `CORE_STORAGE_NVS_NAME_MAX=15`, `CORE_STORAGE_NVS_KEY_MAX=15`, `CORE_STORAGE_NVS_BLOB_MAX=8192`。
- Produces `core_storage_nvs_backend_t`（`ctx`/`get_blob`/`set_blob`/`erase_key`/`commit`）与 `core_storage_nvs_read/write/erase`（签名见下）。`get_blob` 的 `*inout_len` 为容量/实际或所需长度，缓冲不足返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写回所需长度；缺失返回 `NOT_FOUND`。`set_blob`/`erase_key` 后由门面调用 `commit`。

- [ ] **Step 1: 在私有头加入 NVS 契约**

```c
#define CORE_STORAGE_NVS_NAME_MAX 15u
#define CORE_STORAGE_NVS_KEY_MAX 15u
#define CORE_STORAGE_NVS_BLOB_MAX (8u * 1024u)

typedef struct {
    void *ctx;
    esp_err_t (*get_blob)(void *ctx, const char *name, const char *key,
                          void *out, size_t *inout_len);
    esp_err_t (*set_blob)(void *ctx, const char *name, const char *key,
                          const void *data, size_t len);
    esp_err_t (*erase_key)(void *ctx, const char *name, const char *key);
    esp_err_t (*commit)(void *ctx);
} core_storage_nvs_backend_t;

esp_err_t core_storage_nvs_read(const core_storage_nvs_backend_t *backend,
                                const char *name, const char *key,
                                void *out, size_t *inout_len);
esp_err_t core_storage_nvs_write(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key,
                                 const void *data, size_t len);
esp_err_t core_storage_nvs_erase(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key);
```

- [ ] **Step 2: 写假 NVS 后端与失败的红测试**

`fake_nvs_backend_t` 保存最多 8 个 blob（name/key ≤15、value ≤8192），提供 `fake_nvs_init`、`fake_nvs_seed`、`fake_nvs_read`、`fake_nvs_absent`、`fake_nvs_equal`，以及 `fail_get`/`fail_set`/`fail_erase`/`fail_commit` 错误字段和 `get_calls`/`set_calls`/`erase_calls`/`commit_calls` 计数。测试至少覆盖：

```c
static int test_validation_and_name_limits(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    uint8_t buf[8];
    size_t len = sizeof buf;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "1234567890123456", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "1234567890123456", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(NULL, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", NULL, &len)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", NULL, 1)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", buf, 0)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", buf,
                                       CORE_STORAGE_NVS_BLOB_MAX + 1u)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fake.set_calls == 0 && fake.commit_calls == 0);
    return 0;
}

static int test_read_missing_and_buffer_too_small(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    TEST_ASSERT(fake_nvs_seed(&fake, "nomi_cfg", "core", "abcde", 5));
    uint8_t buf[8];
    size_t len = 8;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len) == ESP_OK);
    TEST_ASSERT(len == 5 && memcmp(buf, "abcde", 5) == 0);
    memset(buf, 0xEE, sizeof buf);
    len = 3;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_BUFFER_TOO_SMALL);
    TEST_ASSERT(len == 5);
    for (size_t i = 0; i < sizeof buf; ++i) {
        TEST_ASSERT(buf[i] == 0xEE);
    }
    len = 8;
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "missing", buf, &len)
                == ESP_ERR_NOMI_NOT_FOUND);
    return 0;
}

static int test_write_erase_commit_and_errors(void)
{
    fake_nvs_backend_t fake;
    fake_nvs_init(&fake);
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "abc", 3) == ESP_OK);
    TEST_ASSERT(fake.set_calls == 1 && fake.commit_calls == 1);
    TEST_ASSERT(fake_nvs_equal(&fake, "nomi_cfg", "core", "abc", 3));
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, "nomi_cfg", "core") == ESP_OK);
    TEST_ASSERT(fake.erase_calls == 1 && fake.commit_calls == 2);
    TEST_ASSERT(fake_nvs_absent(&fake, "nomi_cfg", "core"));
    fake.fail_set = ESP_ERR_NOMI_STORAGE_FULL;
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "new", 3)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake.commit_calls == 2);
    fake.fail_set = ESP_OK;
    fake.fail_commit = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_storage_nvs_write(&fake.backend, "nomi_cfg", "core", "new", 3)
                == ESP_ERR_NOMI_STORAGE_IO);
    fake.fail_commit = ESP_OK;
    fake.fail_get = ESP_ERR_NOMI_STORAGE_IO;
    size_t len = 8;
    uint8_t buf[8];
    TEST_ASSERT(core_storage_nvs_read(&fake.backend, "nomi_cfg", "core", buf, &len)
                == ESP_ERR_NOMI_STORAGE_IO);
    fake.fail_get = ESP_OK;
    fake.fail_erase = ESP_ERR_NOMI_STORAGE_IO;
    TEST_ASSERT(core_storage_nvs_erase(&fake.backend, "nomi_cfg", "core")
                == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake.commit_calls == 3);
    return 0;
}
```

- [ ] **Step 3: 运行测试看到 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`
Expected: 缺少 `storage_nvs.c` 或 `core_storage_nvs_*` 未定义，构建失败。

- [ ] **Step 4: 实现 NVS 门面**

`storage_nvs.c` 只做参数/名称/键/长度校验、转发后端调用和 commit；不持有状态、不分配堆。`write` 先 `set_blob`，仅成功后才 `commit`；`erase` 同理。读失败/提交失败原样传播。新测试目标加入 `test_core_storage_nvs.c + fake_nvs_backend.c + storage_nvs.c`。

- [ ] **Step 5: 运行到 GREEN 并提交**

```bash
cmake -S tests/host -B build/host && cmake --build build/host
ctest --test-dir build/host --output-on-failure
git add components/core_storage/private_include/nomi/storage_internal.h \
  components/core_storage/src/storage_nvs.c tests/host/fake_nvs_backend.h \
  tests/host/fake_nvs_backend.c tests/host/test_core_storage_nvs.c tests/host/CMakeLists.txt
git commit -m "feat: add internal NVS storage facade"
```

---

### Task 2: core_storage 内部 APP 配置受管文件辅助

**Files:**
- Modify: `components/core_storage/private_include/nomi/storage_internal.h`
- Modify: `components/core_storage/src/storage_path.c`、`storage_app_api.c`
- Modify: `tests/host/test_core_storage_path.c`
- Create: `tests/host/test_core_storage_config_file.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Produces `CORE_STORAGE_APP_CONFIG_FILE_MAX (16u * 1024u)`、`core_storage_build_app_config_path(app_id, out, out_size)`、`core_storage_app_config_load(...)`、`core_storage_app_config_write(...)`（签名见下）。所有函数在 `core_storage` 未配置时返回 `NOT_READY`（路径构造函数除外）。

- [ ] **Step 1: 写路径与受管文件测试（RED）**

在 `test_core_storage_path.c` 增加：

```c
char config_path[CORE_STORAGE_MANAGED_PATH_MAX];
TEST_ASSERT(core_storage_build_app_config_path("today", config_path,
                                               sizeof config_path) == ESP_OK);
TEST_ASSERT(strcmp(config_path, "/data/apps/today/config.json") == 0);
char config_sentinel[4] = "XYZ";
TEST_ASSERT(core_storage_build_app_config_path("today", config_sentinel,
                                               sizeof config_sentinel)
            == ESP_ERR_NOMI_VALIDATION);
TEST_ASSERT(memcmp(config_sentinel, "XYZ", 3) == 0);
TEST_ASSERT(core_storage_build_app_config_path("bad id", config_path,
                                               sizeof config_path)
            == ESP_ERR_NOMI_VALIDATION);
```

新文件 `test_core_storage_config_file.c` 使用既有 `fake_storage_backend_t`、一个 64 KiB `work_buf` 和 `accept_any` 校验回调，覆盖：

```c
static int test_config_file_requires_storage_and_validates_args(void)
{
    size_t len = 16;
    uint8_t buf[16];
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_app_config_load("bad id", accept_any, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_load("today", NULL, NULL, buf, sizeof buf,
                                             &len, &source) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", "x", 1, accept_any, NULL)
                == ESP_ERR_NOMI_NOT_READY);
    TEST_ASSERT(core_storage_app_config_write("today", NULL, 1, accept_any, NULL)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_storage_app_config_write("today", work_buf, 1, accept_any, NULL)
                == ESP_ERR_NOMI_VALIDATION); /* overlaps configured work_buf */
    TEST_ASSERT(core_storage_app_config_write("today", write_buf,
                                              CORE_STORAGE_APP_CONFIG_FILE_MAX + 1u,
                                              accept_any, NULL) == ESP_ERR_NOMI_QUOTA);
    return 0;
}

static int test_config_file_write_load_recovery_and_generation(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_storage_app_config_write("today", "{\"a\":1}", 7, accept_any, NULL)
                == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json",
                                   "{\"a\":1}", 7));
    TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/apps/today") == 0);
    size_t len = 0;
    core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
    uint8_t out[CORE_STORAGE_APP_CONFIG_FILE_MAX];
    TEST_ASSERT(core_storage_app_config_load("today", accept_any, NULL, out, sizeof out,
                                             &len, &source) == ESP_OK);
    TEST_ASSERT(len == 7 && source == CORE_STORAGE_RECOVERY_SOURCE_MAIN);
    TEST_ASSERT(memcmp(out, "{\"a\":1}", 7) == 0);
    /* 写入失败不改主文件，且不留下新 .tmp */
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES + 6);
    TEST_ASSERT(core_storage_app_config_write("today", "{\"a\":2}", 7, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json",
                                   "{\"a\":1}", 7));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    /* 恢复顺序先于空间检查：合法 .tmp 在空间不足的写失败后仍恢复为主文件 */
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "old", 3));
    fake_storage_set_free_space(&fake, CORE_STORAGE_DATA_RESERVE_BYTES + 6);
    TEST_ASSERT(core_storage_app_config_write("today", "new", 3, accept_any, NULL)
                == ESP_ERR_NOMI_STORAGE_FULL);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.tmp"));
    return 0;
}
```

另覆盖：缺失文件 load 返回 `NOT_FOUND`；合法 `.tmp`/`.bak` 按既有受管恢复优先级返回 `source`；`free_space`/`ensure_dir` 后端错误原样返回；`ensure_dir` 失败不留新 `.tmp`；写入使用 `/data/apps/<id>` 父目录。

- [ ] **Step 2: 运行到 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`
Expected: 新函数未定义（或路径测试断言失败），构建/测试失败。

- [ ] **Step 3: 实现路径与受管文件辅助**

- `core_storage_build_app_config_path` 校验 app_id、探测 `snprintf(NULL, 0, "/data/apps/%s/config.json", app_id)`，容量不足不修改 `out`。
- `core_storage_app_config_load`：校验参数，构造 `core_storage_file_t{backend, path, max_size=16 KiB, validate, validate_ctx}`，调用 `core_storage_managed_load(out_buf, out_capacity, out_len, out_source)`。
- `core_storage_app_config_write`：`NOT_READY` 优先；校验 app_id/data/len/validate；`len > 16 KiB` 返回 `QUOTA`；data 与配置 `work_buf` 重叠返回 `VALIDATION`；先 `managed_load` 恢复目标（错误传播），再 `free_space("/data")` 要求 `free >= len + 64 KiB`（否则 `STORAGE_FULL`），再 `ensure_dir("/data/apps/<id>")`（错误传播），最后 `managed_write`；不统计 APP 配额（config.json 不属于 APP 配额），不修改公共 API。复用 `storage_app_api.c` 内的已配置状态，避免新全局状态；路径构造放在 `storage_path.c`。

- [ ] **Step 4: 运行到 GREEN 并提交**

```bash
cmake -S tests/host -B build/host && cmake --build build/host
ctest --test-dir build/host --output-on-failure
git add components/core_storage/private_include/nomi/storage_internal.h \
  components/core_storage/src/storage_path.c \
  components/core_storage/src/storage_app_api.c \
  tests/host/test_core_storage_path.c tests/host/test_core_storage_config_file.c \
  tests/host/CMakeLists.txt
git commit -m "feat: add managed app config file helper"
```

---

### Task 3: vendored cJSON 与配置 JSON codec

**Files:**
- Create: `components/cjson/cJSON.c`, `cJSON.h`, `LICENSE`, `README.md`, `CMakeLists.txt`
- Create: `components/core_config/private_include/nomi/config_json.h`
- Create: `components/core_config/src/config_json.c`
- Create: `tests/host/test_core_config_json.c`
- Modify: `tests/host/CMakeLists.txt`（include path 与测试目标）

**Interfaces:**
- 产生 `core_config_doc_t`、`core_config_doc_init_defaults`、`core_config_doc_free`、`core_config_doc_copy` 与 `core_config_json_encode_core/app`、`core_config_json_decode_core/app`。
- 常量 `CORE_CONFIG_CORE_BLOB_MAX=8192`、`CORE_CONFIG_APP_FILE_MAX=16384`、`CORE_CONFIG_APP_VALUES_MAX=8192`。

- [ ] **Step 1: 引入 cJSON v1.7.19**

从 `https://raw.githubusercontent.com/DaveGamble/cJSON/v1.7.19/{cJSON.c,cJSON.h,LICENSE}` 取得上游文件，SHA-256 必须为：

```text
cJSON.c 298581a04a36c0165da4b0aade235c23088cb2faa58651d720ea2f3706ed0b0d
cJSON.h 25b0145150d500498e4d209cec69c18c42cf818bffcc54690be3b895a2a16dee
LICENSE a36dda207c36db5818729c54e7ad4e8b0c6fba847491ba64f372c1a2037b6d5c
```

`components/cjson/README.md` 写入上游仓库/版本/三项校验和、MIT 许可证与“未经修改的 vendored 副本”；`LICENSE` 保留原文；`CMakeLists.txt` 为 ESP-IDF 组件声明（`idf_component_register(SRCS "cJSON.c" INCLUDE_DIRS ".")`，本计划不执行 IDF 构建）。`tests/host/CMakeLists.txt` 添加 cJSON include 路径，并把 `../../components/cjson/cJSON.c` 加入 Task 3/4 的测试目标。

- [ ] **Step 2: 写 JSON codec 测试并观察 RED**

`test_core_config_json.c` 使用 `config_fixtures.h` 的五字段 schema（bool/int/number/string/enum）。核心断言：

```c
static int test_encode_app_exact_and_decode_round_trip(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    core_config_doc_t doc;
    core_config_doc_init_defaults(settings, 5, &doc);
    doc.schema_version = 2;
    doc.generation = 3;
    char out[256];
    size_t out_len = 0;
    TEST_ASSERT(core_config_json_encode_app(&doc, settings, 5, out, sizeof out, &out_len)
                == ESP_OK);
    TEST_ASSERT(strcmp(out,
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":2,\"generation\":3,\"values\":{\"weather_enabled\":true,"
        "\"weather_refresh_minutes\":30,\"weather_latitude\":22.5,"
        "\"weather_location_name\":\"上海\",\"language\":\"zh-CN\"}}") == 0);
    core_config_doc_t decoded;
    TEST_ASSERT(core_config_json_decode_app((const uint8_t *)out, strlen(out), "today",
                                            settings, 5, 2, &decoded) == ESP_OK);
    TEST_ASSERT(!decoded.read_only && decoded.generation == 3 && decoded.schema_version == 2);
    TEST_ASSERT(decoded.values[0].b == true && decoded.values[1].i == 30);
    TEST_ASSERT(decoded.values[2].n == 22.5);
    TEST_ASSERT(strcmp(decoded.values[3].s, "上海") == 0);
    TEST_ASSERT(strcmp(decoded.values[4].s, "zh-CN") == 0);
    core_config_doc_free(&decoded);
    core_config_doc_free(&doc);
    return 0;
}

static int test_decode_rejects_malformed_and_embedded_nul(void)
{
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    const char *bad[] = {
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{}} trailing",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{\"language\":\"zh-CN\","
        "\"language\":\"en-US\"}}",
        "{\"format\":\"nomi.app-config\",\"format_version\":1,\"app_id\":\"today\","
        "\"schema_version\":1,\"generation\":1,\"values\":{\"weather_location_name\":\"a\\u0000b\"}}",
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        core_config_doc_t doc;
        TEST_ASSERT(core_config_json_decode_app((const uint8_t *)bad[i], strlen(bad[i]),
                                                "today", settings, 5, 1, &doc)
                    == ESP_ERR_NOMI_VALIDATION);
    }
    return 0;
}
```

其余测试用表驱动覆盖：

| 场景 | 期望 |
| --- | --- |
| core format 编码/解码；可选字段 `has_default=false` 未设置时 `values` 省略该键 | `OK`，核心 JSON 顶层顺序 |
| 字符串含引号/反斜杠/换行/中文；数字 22.5、负数和 0 | 编码合法 JSON，解码后字符串/数值一致 |
| 当前版本缺字段、已知字段类型错/null/嵌套/越界、未知 key | 缺/非法字段回默认，未知忽略，其余有效字段保留，整体 `OK` |
| `format` 错、`format_version` 0/缺失、`schema_version` 0/缺失、`generation` 负/超 `UINT32_MAX`/非整数、`app_id` 不匹配、`values` 非对象/缺失 | `VALIDATION` |
| 尾部垃圾、截断、顶层或 values 重复 key、嵌入 `\u0000`/原始 NUL | `VALIDATION` |
| `format_version>1` 或 `schema_version>支持版本` | `OK`、`read_only=true`、加载可识别字段、generation 保留、缺/非法字段默认 |
| 旧 schema（文件 1，支持 2） | `OK`、`read_only=false`、缺失/非法字段默认、未知忽略 |
| 编码输出缓冲不足 | `BUFFER_TOO_SMALL` 并写回所需长度 |
| 32 个字符串字段（每段 1000 字节）编码 | `ESP_ERR_NOMI_QUOTA`（values 超过 8 KiB；核心/APP 均覆盖） |
| 当前版本 values 序列化 >8 KiB、文件 >16 KiB | `VALIDATION`（核心 blob >8 KiB 亦同） |

`core_config_doc_t` 固定数组上限 32；`core_config_doc_init_defaults` 为每个 `has_default` 字段填默认，否则 `present=false`；`core_config_doc_copy` 复制 owned 字符串，`core_config_doc_free` 释放 owned 字符串并把指针清零。编码器使用 cJSON unformatted 输出，限制 values/file 大小；解码器用 `cJSON_ParseWithLengthOpts` 并额外检查解析位置只允许尾部 JSON 空白，使用 cJSON 构造/读取对象；不得把 cJSON 指针暴露到公共头。若 cJSON 解析失败/分配失败统一映射 `ESP_ERR_NOMI_VALIDATION`（解析失败）或 `ESP_ERR_NO_MEM`（可判定时）。本任务不加入 release 构建中未使用的 cJSON 特性补丁。

- [ ] **Step 3: 运行到 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`
Expected: `config_json.c`/新测试目标缺失或测试断言失败。

- [ ] **Step 4: 实现 codec 并运行到 GREEN**

实现 `config_json.h/c`；测试目标编译 `config_json.c + cJSON.c`。运行：

```bash
cmake -S tests/host -B build/host && cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_config_json
```

- [ ] **Step 5: 提交**

```bash
git add components/cjson components/core_config/private_include/nomi/config_json.h \
  components/core_config/src/config_json.c tests/host/test_core_config_json.c \
  tests/host/CMakeLists.txt
git commit -m "feat: add cJSON config codec"
```

---

### Task 4: 核心配置 schema、引擎、读取、patch 与 listener

**Files:**
- Create: `components/core_config/src/config_core_schema.c`
- Create: `components/core_config/src/config_engine.c`
- Modify: `components/core_config/include/nomi/config.h`（加入 03 §5.3 全部 getter 声明）
- Modify: `components/core_config/private_include/nomi/config_internal.h`
- Modify: `tests/host/include/esp_err.h`（`#define ESP_ERR_NO_MEM 0x101`）
- Create: `tests/host/test_core_config_engine.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- `config_internal.h` 新增（APP patch/register 声明按 03 §5.4 原文保留；APP 实现见 Task 5）：
```c
#include "nomi/storage_internal.h"
#define CORE_CONFIG_CORE_SCHEMA_VERSION 1u
typedef void (*core_config_listener_fn_t)(const char *app_id, void *ctx);
typedef struct { const core_storage_nvs_backend_t *nvs; } core_config_config_t;
const core_config_setting_t *core_config_core_schema(size_t *out_count);
esp_err_t core_config_configure(const core_config_config_t *config);
esp_err_t core_config_add_listener(core_config_listener_fn_t listener, void *ctx);
esp_err_t core_config_register_app(const char *app_id, uint32_t settings_version,
                                   const core_config_setting_t *settings, size_t count);
esp_err_t core_config_app_patch(...); /* 03 原签名，Task 5 实现 */
esp_err_t core_config_core_patch(...); /* 03 原签名 */
```
- 核心 schema 常量/字段：v1 版本 1，9 字段：`language`（enum，默认 `zh-CN`，选项 `zh-CN`/`en-US`）、`timezone`（enum，默认 `Asia/Shanghai`，选项 `Asia/Shanghai`/`UTC`）、`weather_enabled`（bool 默认 true）、`weather_provider`（enum 默认 `auto`，选项 `auto`/`tencent`/`open_meteo`）、`weather_latitude`（可选 number -90..90）、`weather_longitude`（可选 number -180..180）、`weather_location_name`（可选 string max_length 64）、`weather_units`（enum 默认 `metric`，选项 `metric`/`imperial`）、`weather_refresh_minutes`（int 默认 30，10..180，unit `min`）。每项按 03 §5.2 填 label_zh/label_en，选项标签用对应中英文稳定短标签（如“语言/Language”“简体中文/Simplified Chinese”“设置时区/Time zone”等），help 可 NULL；`option_count`、`default_*` 按类型填写。
- 核心 JSON 持久化格式见 05 §4.2：NVS namespace `nomi_cfg`、key `core`、`format="nomi.core-config"`、`format_version=1`、当前 schema_version=1、generation、values（可选未设置字段省略）。
- `core_config_configure` 首次/重配置清空旧 apps/listeners；加载核心 blob；`core_config_add_listener` 追加。
- 读取 getter 语义见 Plan 的 Scope and Decisions。

- [ ] **Step 1: 写核心引擎 RED 测试**

`test_core_config_engine.c` 使用 `fake_nvs_backend_t`、`config_fixtures.h` 和 `test_support.h`；配置 helper：

```c
static fake_nvs_backend_t nvs;
static core_config_config_t make_core_config(void)
{
    core_config_config_t config = {0};
    config.nvs = &nvs.backend;
    return config;
}
static int fixture_reset(void)
{
    fake_nvs_init(&nvs);
    core_config_config_t config = make_core_config();
    return core_config_configure(&config) == ESP_OK ? 0 : 1;
}
```

至少覆盖以下函数：

```c
static int test_not_ready_configure_and_default_getters(void)
{
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", &b) == ESP_ERR_NOMI_NOT_READY);
    core_config_config_t bad = {0};
    TEST_ASSERT(core_config_configure(&bad) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_config_get_core_bool("weather_enabled", &b) == ESP_OK && b == true);
    TEST_ASSERT(core_config_get_core_int("weather_refresh_minutes", &i) == ESP_OK && i == 30);
    TEST_ASSERT(core_config_get_core_string("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "zh-CN") == 0 && len == 6);
    TEST_ASSERT(core_config_get_core_number("weather_latitude", &n)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_bool("language", &b) == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_get_core_bool("unknown", &b) == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_core_generation(&generation) == ESP_OK && generation == 0);
    return 0;
}

static void listener_a(const char *app_id, void *ctx) { ...记录 app_id/顺序... }

static int test_core_patch_persists_generation_and_notifies(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    TEST_ASSERT(core_config_add_listener(listener_a, &record_a) == ESP_OK);
    TEST_ASSERT(core_config_add_listener(listener_b, &record_b) == ESP_OK);
    core_config_value_t v = {.id = "language", .type = CORE_CFG_TYPE_ENUM,
                             .s = "en-US"};
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_core_patch(1, false, 0, &v, 1, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == 1);
    TEST_ASSERT(core_config_get_core_string("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    TEST_ASSERT(fake_nvs_read(&nvs, "nomi_cfg", "core", blob, &blob_len));
    TEST_ASSERT(strstr((char *)blob, "\"generation\":1") != NULL);
    TEST_ASSERT(strstr((char *)blob, "\"language\":\"en-US\"") != NULL);
    TEST_ASSERT(record_a.count == 1 && record_a.app_id == NULL);
    TEST_ASSERT(record_b.count == 1);
    /* 重新 configure 从 NVS 读回 */
    TEST_ASSERT(fixture_reload_keeping_nvs() == 0);
    TEST_ASSERT(core_config_get_core_string("language", buf, &len) == ESP_OK);
    TEST_ASSERT(strcmp(buf, "en-US") == 0);
    return 0;
}
```

其余测试表：

| 场景 | 期望 |
| --- | --- |
| 未知 id、错误类型、越界/超长/枚举非法、`values==NULL,count>0`、重复 id、result NULL | `VALIDATION`，内存/NVS/生成计数不变 |
| schema_version 不为 1 | `SCHEMA_VERSION`，result 当前 generation/schema_version |
| read-only 高版本 blob | `SCHEMA_VERSION`，不写 NVS，原内容不变 |
| expected_generation 不匹配 | `CONFLICT`，result 当前 generation，不写 |
| 空 patch（count=0） | `ESP_OK`，不写/不递增/不调用 listener；仍检查 schema/expected_generation |
| 设置并 reset_to_default：有默认值字段回默认；可选字段清除（随后 getter `NOT_FOUND`，JSON values 省略） | `OK` |
| 经纬度成对：先两值成功；只设一项/只清一项/原状态配对后清一项 | `VALIDATION`；两项同清成功；从 NVS 加载不完整对时两项未设置 |
| 持久化 set 失败 / commit 失败 | 原错误传播，旧值/旧 generation 不变，listener 不调用 |
| generation=UINT32_MAX 的 blob 再 patch | `CONFLICT`，result generation=UINT32_MAX，不写 |
| 核心 blob：缺失、坏 JSON、错 format、values 非对象、读 I/O 错、>8 KiB 缓冲小 | configure `OK`，默认值/generation 0，可随后 patch |
| 核心 blob `format_version=2` 或 `schema_version=2` | configure `OK`，可识别字段/默认值，read_only，patch `SCHEMA_VERSION`，原 blob 不变 |
| getter 缓冲不足 | `BUFFER_TOO_SMALL`，写回所需长度（含 NUL），不写 out |
| `core_config_configure` 无效配置（NULL/缺 get/set/commit） | `VALIDATION`，不覆盖此前有效配置 |
| `core_config_core_schema(&count)` | 返回 9 字段的 v1 schema，且 `core_config_validate_settings(schema, count, 32, false) == ESP_OK` |

- [ ] **Step 2: 运行到 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`
Expected: `core_config_configure`/`core_config_core_patch` 等符号未定义或新测试失败。

- [ ] **Step 3: 实现核心 schema/engine**

- `config_core_schema.c` 定义静态 schema 表与 `core_config_core_schema()`；用 `core_config_validate_settings(table, 9, 32, false)` 的语义自检常量（可在实现时手动确认）。
- `config_engine.c` 持有单例（`configured`、NVS 指针、`core_config_doc_t`、APP 表与 listener 表）。`configure` 校验指针，构造新核心快照并加载 NVS；加载错误按 Scope fallback；成功后替换旧状态、清空旧 apps/listeners。错误配置不改变旧状态。
- `core_config_core_patch` 按 Scope 顺序执行；用 `core_config_json_encode_core` 得到 blob（输出缓冲 8 KiB）；NVS write 成功后才替换快照、递增 generation、写 result、调用 listeners。`core_config_doc_copy` 用于副本；所有临时字符串释放。
- 读取 getter 按 Scope 的错误优先级和缓冲语义实现；核心 schema/标签/默认/范围使用 `config_core_schema.c`。
- 本任务实现核心 API；APP 注册/patch/getter 在 Task 5 补齐（公共头声明可先全部加入）。

- [ ] **Step 4: 运行到 GREEN 并提交**

```bash
cmake -S tests/host -B build/host && cmake --build build/host
ctest --test-dir build/host --output-on-failure
git add components/core_config/include/nomi/config.h \
  components/core_config/private_include/nomi/config_internal.h \
  components/core_config/src/config_core_schema.c \
  components/core_config/src/config_engine.c \
  tests/host/include/esp_err.h tests/host/test_core_config_engine.c \
  tests/host/CMakeLists.txt
git commit -m "feat: add core config engine and core patch semantics"
```

---

### Task 5: APP 配置注册、加载、读取与 patch

**Files:**
- Modify: `components/core_config/src/config_engine.c`
- Create/extend: `tests/host/test_core_config_engine.c`（或拆 `test_core_config_app.c`；本计划使用同一目标并记录所有函数）
- Modify: `tests/host/CMakeLists.txt`（如新增目标）

**Interfaces:**
- 实现 03 §5.4 的 `core_config_register_app`、`core_config_app_patch` 与 03 §5.3 的 APP getter；使用 Task 2 的 `core_storage_app_config_load/write` 与 Task 3 codec。
- APP 文件格式见 05 §5：`format="nomi.app-config"`、`format_version=1`、`app_id`、`schema_version`、`generation`、`values`（全部 schema 字段）。

- [ ] **Step 1: 写 APP 引擎 RED 测试**

使用 `fake_storage_backend_t` 配置 `core_storage`（64 KiB work_buf、app 注册回调返回 true）和 `fake_nvs_backend_t` 配置 `core_config`；用 `fixture_*_setting()` 组成 APP schema（`settings_version` 使用 2 以覆盖旧文件迁移）。测试至少覆盖：

```c
static int test_register_defaults_and_read_validation(void)
{
    TEST_ASSERT(fixture_reset() == 0);
    core_config_setting_t settings[] = {
        fixture_bool_setting(), fixture_int_setting(), fixture_number_setting(),
        fixture_string_setting(), fixture_enum_setting(),
    };
    TEST_ASSERT(core_config_register_app("today", 2, settings, 5) == ESP_OK);
    bool b = false;
    TEST_ASSERT(core_config_get_app_bool("today", "weather_enabled", &b) == ESP_OK && b);
    TEST_ASSERT(core_config_get_app_generation("today", &generation) == ESP_OK
                && generation == 0);
    TEST_ASSERT(core_config_get_app_schema_version("today", &version) == ESP_OK
                && version == 2);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    TEST_ASSERT(core_config_get_app_bool("unknown", "weather_enabled", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "unknown", &b)
                == ESP_ERR_NOMI_NOT_FOUND);
    TEST_ASSERT(core_config_get_app_bool("today", "language", &b)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(core_config_register_app("today", 2, settings, 5)
                == ESP_ERR_NOMI_VALIDATION);
    return 0;
}

static int test_app_patch_writes_full_file_and_generation(void)
{
    /* fixture 同上，listener 记录 app_id */
    core_config_value_t patch[] = {
        {.id = "weather_refresh_minutes", .type = CORE_CFG_TYPE_INT, .i = 60},
        {.id = "weather_enabled", .type = CORE_CFG_TYPE_BOOL, .b = false},
    };
    core_config_patch_result_t result = {0};
    TEST_ASSERT(core_config_app_patch("today", 2, false, 0, patch, 2, &result) == ESP_OK);
    TEST_ASSERT(result.generation == 1 && result.schema_version == 2);
    TEST_ASSERT(core_config_get_app_int("today", "weather_refresh_minutes", &i) == ESP_OK
                && i == 60);
    TEST_ASSERT(fake_storage_find(&fake, "/data/apps/today/config.json") != NULL);
    TEST_ASSERT(record.count == 1 && strcmp(record.app_id, "today") == 0);
    /* 文件包含全部 5 个 schema 字段，generation=1，schema_version=2 */
    ...
}
```

其余测试表：

| 场景 | 期望 |
| --- | --- |
| 未配置 storage 时 register_app | `NOT_READY`，APP 未注册 |
| 非法 app_id、settings_version=0、schema 校验失败、重复 app_id | `VALIDATION` |
| 既有合法配置文件：register 加载值/generation/schema_version；`get_app_*` 正确 | 不重写文件 |
| 配置缺失 | 默认值、generation=0，不创建文件 |
| 配置合法但 `.tmp`/`.bak` 可恢复；主 JSON 损坏且无备份 | 恢复有效值/或默认值，损坏主文件尽力保留 `.corrupt`，不阻塞注册 |
| 旧 schema（文件 1，注册 2）：缺字段默认、非法字段默认、未知忽略；不自动重写；下一次 patch 写 schema_version=2、generation=旧值+1（旧 0 则 1） | 读取立即生效 |
| 高 schema（文件 3，注册 2）或 format_version=2 | 只读，值用可识别/默认，patch `SCHEMA_VERSION`，文件字节不变 |
| app patch 成功：全字段写入、generation 递增、listener 按 order 收到 app_id、result 更新 | 新文件 generation 1 或旧+1 |
| 空 patch | 不写文件、不递增、不调用 listener，仍校验 schema/expected |
| expected_generation 冲突 / schema_version 参数不匹配 / read-only | `CONFLICT`/`SCHEMA_VERSION`/`SCHEMA_VERSION`，result 当前 generation/schema，不写 |
| 未知 key、类型错、范围/长度/枚举失败、重复 id、values NULL count>0 | `VALIDATION`，旧值/旧文件不变 |
| `reset_to_default` APP 字段 | 回默认值，下一次成功 patch 持久化 |
| APP 文件写入失败（`FAKE_STORAGE_OP_WRITE` on `.tmp` 等）/空间不足/set-commit 失败 | 原错误传播，旧值/generation/listener 不变，旧主文件保持 |
| APP values >8 KiB（32 个 string 字段、每字段 1000 字节 patch） | `QUOTA`，不写文件/不改值 |
| generation UINT32_MAX 的配置文件再 patch | `CONFLICT`，result 当前 generation，不写 |
| `get_app_*`：坏 app_id 格式、未知 app、未知 key、类型错、NULL 参数、字符串缓冲不足 | 分别 `VALIDATION`/`NOT_FOUND`/`NOT_FOUND`/`VALIDATION`/`VALIDATION`/`BUFFER_TOO_SMALL`（写回所需长度） |
| `core_config_get_app_schema_version` | 返回注册的 DESCRIPTOR 版本，不受旧文件 schema 影响 |
| 空 APP schema（`settings=NULL,count=0`）注册/空 patch | 注册成功；`values` 为空对象；空 patch 不写文件；非空 patch 的未知 key 返回 `VALIDATION` |

- [ ] **Step 2: 运行到 RED**

Run: `cmake -S tests/host -B build/host && cmake --build build/host`
Expected: APP API 未实现（未定义符号）或测试断言失败。

- [ ] **Step 3: 实现 APP 引擎**

- `register_app` 校验顺序：`NOT_READY`（core_config 未配置）→ 参数/app_id/版本/schema/重复校验 → 加载文件（storage 未配置 `NOT_READY` 时不留下 app 状态；其他加载错误按 Scope 回退默认或只读）→ 建立 entry（schema 静态指针、app_id 拷贝、有效 doc、generation、read_only）并追加。
- 文件校验回调调用 `core_config_json_decode_app`，因此损坏/高版本文件在 `core_storage_managed_load` 恢复判定中按 05 规则处理；高版本文件仍返回 `OK` 给存储层以保留原文。
- `app_patch` 按 Scope 顺序：target/schema/read-only/expected → 验证并复制 → 应用 → 无跨字段 → 编码（values/file 上限）→ `core_storage_app_config_write`（传入同一 app validator/ctx）→ 成功才替换快照、递增 generation、listener、result；空 patch 提前返回。
- APP getter 的错误优先级、字符串缓冲语义与核心 getter 一致；使用 `core_storage_app_id_valid` 区分非法格式与未注册。
- 重新 configure 清空 app 表与 listener；任务 5 完成后运行完整 CTest。

- [ ] **Step 4: 运行到 GREEN 并提交**

```bash
cmake -S tests/host -B build/host && cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_config_engine
git add components/core_config/src/config_engine.c \
  tests/host/test_core_config_engine.c tests/host/CMakeLists.txt
git commit -m "feat: add app config registration and managed persistence"
```

---

### Task 6: 设计/追溯/状态同步与完整验证

**Files:**
- Modify: `docs/design/01-系统架构与线程模型.md` — 组件目录加入 `components/cjson/`（vendored cJSON v1.7.19，MIT）；ARC-01 依赖表注明 `core_config` 可使用 vendored cJSON（私有封装，不作为公共 API）。
- Modify: `docs/design/03-Core服务接口规范.md` — 修订记录加 2026-12-31；§5.3/§5.4 加入新内部 API（`core_config_configure`、`core_config_add_listener`、`core_config_core_schema`）、listener 签名/调用时机、核心 schema v1 与 JSON 限制、加载只读/失败/generation/重复 id/跨字段/空 patch/大小上限/错误优先级实现说明；把 API-23 第 6 条改成与 05/07 一致的“版本不匹配/对高版本文件 patch 返回 `SCHEMA_VERSION` 不修改文件；加载高版本文件只读并返回有效默认/可识别值”；§7.2 用当前 `storage_internal.h` 完整刷新代码块并补充 NVS 门面/受管 APP 配置文件辅助的错误与恢复顺序。
- Modify: `docs/design/05-数据与存储格式规范.md` — 修订记录；§4.2/§5 补充核心/APP 读取的默认/只读/保留/迁移/大小上限（`QUOTA`）与配置写入原子性说明；明确 `core_config` 使用内部 NVS/受管文件接口，不自行拼路径。
- Modify: `docs/design/07-测试与验收规范.md` — 修订记录和 TEST-01 当前测试列表加入新 C 测试目标；T-UNIT-SCHEMA-02/03 写明主机层已实现与对应测试文件；记录实际 CTest 目标/函数数量与 ASan/UBSan/门禁证据。
- Modify: `docs/design/traceability/framework.csv` + `README.md` — `T-UNIT-SCHEMA-01` 保持 implemented；`T-UNIT-SCHEMA-02` 改为 implemented；新增 `T-UNIT-SCHEMA-03` implemented；`test_ref` 指向 `tests/host/test_core_config_engine.c`（必要时含 JSON 测试）；notes 标明真实目标 NVS/FATFS 与端到端仍归后续计划。
- Modify: `README.md` — 当前状态、计划入口新增 `docs/superpowers/plans/2026-12-31-core-config-json-persistence.md`（完成后标记已完成）；许可证一节注明 vendored cJSON MIT 及目录。
- Modify: `AGENTS.md`、`docs/CONTEXT_HANDOFF.md` — 当前阶段、计划状态、测试计数、后续计划说明（2c 完成，2d 仍待确认；JSON 库选型已由用户于 2026-12-31 确认 cJSON）。
- Modify: 本计划头部状态（执行/评审结果、实际测试计数与 review 结论）。

- [ ] **Step 1: 同步文档与追溯**

按上面的文件清单更新；所有新增设计说明使用中文并链接到实际代码/测试路径。不要修改历史计划或已完成的旧提交文本。核对 03 §7.2 中嵌入的 `storage_internal.h` 代码块与当前文件逐字一致（至少包含 Task 1/2 新声明）。

- [ ] **Step 2: 全量验证**

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_storage_managed
./build/host/test_core_storage_path
./build/host/test_core_storage_app
./build/host/test_core_storage_nvs
./build/host/test_core_storage_config_file
./build/host/test_core_config_json
./build/host/test_core_config_engine
python3 -m unittest discover -s scripts/tests -v
BASE=$(git merge-base main HEAD)
python3 scripts/checks/run_all.py --repo-root . --base "$BASE" --head HEAD
cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
cmake --build build/host-asan
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure
git diff --check
```

Expected: CTest 10/10（实际测试函数数量在 ledger 与 07 中记录）；Python 43 项通过；`run_all.py` 通过现有 5 项；ASan/UBSan 10/10；`git diff --check` 无输出。任何失败先修复再声称完成，不得跳过/放宽断言。

- [ ] **Step 3: 提交并进入最终评审**

```bash
git add docs/design/01-系统架构与线程模型.md docs/design/03-Core服务接口规范.md \
  docs/design/05-数据与存储格式规范.md docs/design/07-测试与验收规范.md \
  docs/design/traceability/framework.csv docs/design/traceability/README.md \
  README.md AGENTS.md docs/CONTEXT_HANDOFF.md \
  docs/superpowers/plans/2026-12-31-core-config-json-persistence.md
git commit -m "docs: record core_config JSON persistence coverage"
```

然后在独立评审中检查整条分支，修复 Important 项，记录 RED/GREEN 与 sanitizer 证据，再合并 `main`、推送并确认远端 CI。评审通过前不得把分支标记为已完成；评审后如需修复，只做修复与验证，不重新打开已完成任务范围。

---

## Verification Notes

- 每个任务提交前至少运行 `cmake --build build/host && ctest --test-dir build/host --output-on-failure` 并读取输出。
- 最终验证必须在提交后的 clean worktree 状态运行；ASan/UBSan 使用 `ASAN_OPTIONS=detect_leaks=0`。
- 记录 RED 证据（针对旧源码/缺少符号或断言失败的实际输出），不得只写“应该失败”。
- 完成后按 `finishing-a-development-branch` 合并/清理；计划确认前不开始实现。
