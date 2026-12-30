# core_storage 受管文件评审遗留项修复 Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-30，选择立即修复全部 3 项），按 `executing-plans` 本地内联执行并完成（2026-12-30）。
> 最终评审校正（2026-12-30）：精确化 03 §7.2 错误优先级表述；补充 `file_size` 后端校验错误与假后端标志清除的回归断言；存储测试由 41 增至 42 个。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 修复 [受管文件计划](2026-12-30-core-storage-managed-files.md) 最终评审留下的 3 项 deferred minor：后端 `ESP_ERR_NOMI_VALIDATION` 被误当内容损坏、测试假后端 `corrupt_next_write` 在失败写入时被消耗、03 §7.2 的 `NOT_FOUND` 错误优先级表述不够精确。

**Architecture:** 在 `storage_managed_file.c` 内引入仅本文件可见的内容无效哨兵，使后端错误与校验器拒绝严格分离；修正 `fake_storage_backend.c` 的标志消耗语义；仅修正 03 §7.2 的文档表述并同步测试计数/状态。不改变公开头、公共错误码、02/03 既有 APP API 或目标层范围。

**Tech Stack:** C11、CMake ≥3.20、CTest、Clang 或 GCC、现有 Python 3 设计门禁。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §7.2、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §7、[07-测试与验收规范](../../design/07-测试与验收规范.md) §3；前序计划 [core_storage 受管文件主机基础](2026-12-30-core-storage-managed-files.md)。

## Scope

只修复 3 项评审遗留 minor，不新增功能：

1. 内部“内容无效”哨兵与后端错误分离：若后端从 `file_size`/`read_file` 返回 `ESP_ERR_NOMI_VALIDATION`，`load` 必须原样返回错误，不得把主文件改名为 `.corrupt`、不得回退候选，也不得把候选错误误报为 `NOT_FOUND`。
2. 假后端 `corrupt_next_write` 只在“下一次成功写入”生效；注入失败的写不消耗该标志。
3. 03 §7.2 明确：没有有效版本且无候选 I/O 错误时返回 `ESP_ERR_NOMI_NOT_FOUND`；存在候选 I/O 错误时返回该错误。

不包含：其他 Declined 项（ESP-IDF/NVS/FATFS 目标后端、真实断电注入、JSON/core_config/公共存储 API/路径配额等）。

## Global Constraints

- 只使用 C11 与 C 标准库；主机测试不依赖 ESP-IDF、网络或第三方 C 库。
- 所有主机 C 测试目标启用 `-Wall -Wextra -Werror -UNDEBUG`；CMake ≥3.20、Clang 或 GCC。
- 私有 sentinel 只存在于 `components/core_storage/src/storage_managed_file.c`，不得加入公共错误码头文件、不得从 `core_storage_managed_*` 返回给调用方，也不得占用公开 `ESP_ERR_NOMI_*` 数值空间。
- 不改变 `core_storage_managed_write/load` 的公开签名、不新增堆分配或全局状态、不修改 APP 公共 API 范围。
- 保持“恢复优先级 `.tmp` → `.bak`”和“写入前恢复”的已确认行为。
- 每个行为先写失败测试并运行看到 RED，再写最小实现；不得放宽/删除断言。完成前运行主机 CTest、Python 门禁测试、完整设计门禁与 ASan/UBSan。
- `build/` 仍被忽略；不提交构建产物、秘密或本机凭据。
- 设计同步：更新 03 §7.2 的表述、检查 07 与追溯表仍然准确，并更新本计划与状态文档中的测试计数/完成状态。

## Review Focus

1. **后端错误与内容无效分离** — 主文件读取/大小查询返回 `ESP_ERR_NOMI_VALIDATION` 时不得改名 `.corrupt` 或回退 `.bak`，必须原样返回；候选读取返回该错误码时不得被当作“无效候选”而返回 `NOT_FOUND`。由 Task 1 的 `test_load_backend_validation_error_on_main_returns_error`、`test_load_backend_validation_error_on_candidate_returns_error` 覆盖；实现只使用文件内私有哨兵识别校验器拒绝。
2. **假后端标志语义** — `fake_storage_corrupt_next_write` 被注入失败的写调用后必须保持置位，直到下一次成功写才翻转末字节并清除。由 Task 2 的 `test_fake_corrupt_flag_survives_failed_write` 覆盖。
3. **错误优先级文档** — 03 §7.2 同时说明“无有效版本返回 `NOT_FOUND`”与“候选 I/O 错误优先”，不得互相矛盾；现有 03/07/追溯表的范围声明不得扩大。由 Task 2 的文档检查与完整设计门禁覆盖。

## File Structure

- Modify `components/core_storage/src/storage_managed_file.c` — 私有内容无效哨兵与 `read_validated`/`load` 错误分类。
- Modify `tests/host/test_core_storage_managed.c` — 两个后端校验错误回归测试、一个假后端标志回归测试与计数更新。
- Modify `tests/host/fake_storage_backend.c` — 仅在成功写入时消耗 `corrupt_next_write`。
- Modify `docs/design/03-Core服务接口规范.md` — 精确化 §7.2 的错误优先级措辞。
- Modify `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md` — 计划入口、完成状态与主机测试计数（38 → 41）。
- Modify `docs/superpowers/plans/2026-12-30-core-storage-followups.md` — 仅在完成时更新本计划状态。

不修改 `components/core_storage/private_include/nomi/storage_internal.h` 的公开签名、错误码头文件、ESP-IDF 目标工程、JSON/core_config 或公共存储 API。

---

### Task 1: 私有内容无效哨兵与后端校验错误回归

**Files:**
- Modify: `components/core_storage/src/storage_managed_file.c`
- Modify: `tests/host/test_core_storage_managed.c`

**Interfaces:**
- Consumes: 现有 `read_validated`/`core_storage_managed_load` 与假后端故障注入。
- Produces: 文件内私有内容无效哨兵；`load` 对后端 `ESP_ERR_NOMI_VALIDATION` 原样返回、不修改磁盘。

- [ ] **Step 1: 写两个后端错误回归测试**

在 `test_core_storage_managed.c` 的 `main` 前加入以下测试，并把它们追加到 `tests[]`：

```c
static int test_load_backend_validation_error_on_main_returns_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json", "main", 4));
    TEST_ASSERT(fake_storage_equal(&fake, "/data/apps/today/config.json.bak", "old", 3));
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json.corrupt"));
    return 0;
}

static int test_load_backend_validation_error_on_candidate_returns_error(void)
{
    fixture_reset();
    core_storage_file_t file = make_file("/data/apps/today/config.json", validate_nonempty);
    TEST_ASSERT(fake_storage_seed(&fake, "/data/apps/today/config.json.tmp", "new", 3));
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_READ,
                                  "/data/apps/today/config.json.tmp",
                                  ESP_ERR_NOMI_VALIDATION, 0));
    TEST_ASSERT(core_storage_managed_load(&file, io_buf, sizeof io_buf, &out_len, &source)
                == ESP_ERR_NOMI_VALIDATION);
    TEST_ASSERT(out_len == 0);
    TEST_ASSERT(source == CORE_STORAGE_RECOVERY_SOURCE_NONE);
    TEST_ASSERT(fake_storage_absent(&fake, "/data/apps/today/config.json"));
    return 0;
}
```

- [ ] **Step 2: 运行测试观察 Task 1 RED**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`

Expected: 构建通过但 `test_core_storage_managed` FAIL。当前实现把主文件读取的 `ESP_ERR_NOMI_VALIDATION` 当成内容无效而返回候选恢复结果 `ESP_OK`/`BAK`；候选读取的同一错误被当成无效候选而返回 `ESP_ERR_NOMI_NOT_FOUND`。保存实际失败断言到 ledger。

- [ ] **Step 3: 实现文件内私有内容无效哨兵**

在 `storage_managed_file.c` 顶部加入仅本文件可见的内部哨兵（不得放入公共头或公开错误码范围），例如：

```c
#define CORE_STORAGE_INTERNAL_CONTENT_INVALID ((esp_err_t)0x7FFF0001)
```

然后：

- `read_validated` 只在 `size > file->max_size` 或 `file->validate(...) != ESP_OK` 时返回该私有哨兵；`file_size`/`read_file`/`read_len` 等后端错误原样返回。
- `load` 的主文件分支只在 `error == ESP_ERR_NOMI_NOT_FOUND` 或 `error == CORE_STORAGE_INTERNAL_CONTENT_INVALID` 时进入候选恢复；其他错误（包括后端 `ESP_ERR_NOMI_VALIDATION`）直接返回，且不删除/改名/恢复任何文件；仅内容无效哨兵触发 `.corrupt` 保留。
- 候选循环只把 `ESP_ERR_NOMI_NOT_FOUND` 与私有内容无效哨兵当作“此候选不可用并继续”；其他错误记入 `remembered_error` 并继续；无有效候选时返回记住的错误，否则返回 `NOT_FOUND`。
- 保证 `load` 不会把私有哨兵返回给调用方；`write` 的恢复调用继续把 `load` 的非 `ESP_OK`/`NOT_FOUND` 结果原样返回。
- 不修改公开签名、写入正常路径和恢复优先级。

- [ ] **Step 4: 运行测试观察 Task 1 GREEN**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_managed`

Expected: `100% tests passed, 0 tests failed out of 4`；测试函数总数为 40，失败计数为 0。

- [ ] **Step 5: Commit**

```bash
git add components/core_storage/src/storage_managed_file.c tests/host/test_core_storage_managed.c
git commit -m "fix: separate backend errors from invalid storage content"
```

---

### Task 2: 假后端标志语义、03 表述与收尾

**Files:**
- Modify: `tests/host/fake_storage_backend.c`
- Modify: `tests/host/test_core_storage_managed.c`
- Modify: `docs/design/03-Core服务接口规范.md`
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`
- Modify: `docs/superpowers/plans/2026-12-30-core-storage-followups.md`

**Interfaces:**
- Consumes: Task 1 的私有哨兵与 40 个存储测试；现有假后端 API。
- Produces: 假后端仅在下一次成功写入时应用 `corrupt_next_write`；03 错误优先级精确表述；计划/状态文档完成记录。

- [ ] **Step 1: 写假后端标志语义回归测试**

在 `test_core_storage_managed.c` 的 `main` 前加入以下测试，并追加到 `tests[]`：

```c
static int test_fake_corrupt_flag_survives_failed_write(void)
{
    fixture_reset();
    const uint8_t data[] = {'g', 'o', 'o', 'd'};
    const uint8_t expected[] = {'g', 'o', 'o', (uint8_t)('d' ^ 0xff)};
    fake_storage_corrupt_next_write(&fake);
    TEST_ASSERT(fake_storage_fail(&fake, FAKE_STORAGE_OP_WRITE, "/data/fail",
                                  ESP_ERR_NOMI_STORAGE_IO, 0));
    TEST_ASSERT(fake.backend.write_file(fake.backend.ctx, "/data/fail", data,
                                        sizeof data) == ESP_ERR_NOMI_STORAGE_IO);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/fail", data, sizeof data));
    TEST_ASSERT(fake.backend.write_file(fake.backend.ctx, "/data/ok", data,
                                        sizeof data) == ESP_OK);
    TEST_ASSERT(fake_storage_equal(&fake, "/data/ok", expected, sizeof expected));
    return 0;
}
```

- [ ] **Step 2: 运行测试观察 Task 2 RED**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`

Expected: 构建通过但 `test_fake_corrupt_flag_survives_failed_write` FAIL：当前假后端的失败写入也会翻转末字节并清除标志，导致 `/data/fail` 不等于原始 `data`，且后续成功写不再被破坏。

- [ ] **Step 3: 修正假后端与 03 文档**

- 在 `tests/host/fake_storage_backend.c` 的 `fake_write_file` 中，仅当本次写入未被注入错误（`!injected`）时执行 `corrupt_next_write` 的末字节翻转与清除；注入错误的写仍保存传入字节并返回注入错误，但不消耗 `corrupt_next_write`。保持 `truncate_next_write`、`short_read_next` 和既有故障匹配行为不变。
- 在 `docs/design/03-Core服务接口规范.md` §7.2 将该条改为：

```text
- `core_storage_managed_load` 依次检查主文件、`.tmp`、`.bak`，返回有效数据与 `core_storage_recovery_source_t`；主文件内容无效时尽力保留一份 `.corrupt`；候选顺序固定 `.tmp` → `.bak`；没有有效版本且无候选 I/O 错误时返回 `ESP_ERR_NOMI_NOT_FOUND`，存在候选 I/O 错误时返回该错误。主文件读取/大小查询 I/O 错误不得当作内容无效。
```

- 不改变 03/05/07 的其他契约、追溯表状态或范围声明；如文档检查发现相关测试计数/状态 stale，按实际验证结果修正。

- [ ] **Step 4: 运行测试观察 Task 2 GREEN**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && ./build/host/test_core_storage_managed`

Expected: `100% tests passed, 0 tests failed out of 4`；测试函数总数为 41，失败计数为 0。

- [ ] **Step 5: 更新完成状态文档**

- 将 [README.md](../../../README.md) 本计划条目标为**已完成**（保留其仅修复三项遗留 minor 的范围说明）。
- 将 [AGENTS.md](../../../AGENTS.md) 本计划条目标为已按 `executing-plans` 完成（2026-12-30）。
- 更新 [docs/CONTEXT_HANDOFF.md](../../CONTEXT_HANDOFF.md) 文档地图与当前状态中的本计划完成状态，并把主机测试计数由 38 更新为 41；仍保留目标/JSON/core_config/公共 API 尚未实现的边界。
- 将本计划头状态改为执行完成（2026-12-30）；必须与实际验证一致，不写未观测的远端 CI 结果。

- [ ] **Step 6: 提交前运行完整主机、Python 与空白检查**

Run:

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
./build/host/test_core_storage_managed
python3 -m unittest discover -s scripts/tests -v
git diff --check
```

Expected: 主机 CTest `4/4`，存储测试 41 个用例全部通过；Python 测试 `Ran 43 tests ... OK`；`git diff --check` 退出码 0。

- [ ] **Step 7: 提交本任务**

```bash
git add tests/host/fake_storage_backend.c tests/host/test_core_storage_managed.c docs/design/03-Core服务接口规范.md README.md AGENTS.md docs/CONTEXT_HANDOFF.md docs/superpowers/plans/2026-12-30-core-storage-followups.md
git diff --cached --check
git commit -m "fix: align storage fake and error precedence documentation"
```

- [ ] **Step 8: 对已提交分支运行完整设计门禁**

Run: `BASE=$(git merge-base main HEAD); python3 scripts/checks/run_all.py --repo-root . --base "$BASE" --head HEAD`

Expected: `OK: 5 checks passed`。把 `BASE` 和实际输出记入执行 ledger；若失败，修正并追加提交，不放宽门禁。

---
