# ESP-IDF 6.0.2 目标启动与 NVS/FATFS 后端（2d-a） Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），已按 `executing-plans` 本地内联完成 Task 1–6 实现、目标构建与真实 ESP32-S3 设备验证（2026-12-31）；fresh whole-branch 评审结论 **With fixes — 0 Critical / 2 Important**，两项 Important 均已修复并在真机复验（提交 `96c03b3`，日志 `/tmp/nomi-device-4.log`、`/tmp/nomi-device-5.log`）；合并/推送与远端 CI 状态见最终报告与账本。
> 用户于 2026-12-31 指示：跳过 `host-tests` 的 Linux CI 复现，直接在 ESP-IDF/真实设备环境验证；需要连接设备时先告知。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 建立可在 ESP32-S3 上由 ESP-IDF 6.0.2 构建运行的目标工程，使用真实 NVS/FATFS/FreeRTOS 后端驱动 `core_storage` 与 `core_config`，并用片上自测固件验证启动、首次格式化、真实存储读写、受管恢复与重启持久化。

**Architecture:** 新增根 ESP-IDF 工程与 05 的分区表；`core_storage` 增加只在目标构建编译的 NVS/FATFS 适配器和内部目标初始化 API；`core_config` 使用真实 NVS 后端与真实受管 `config.json` 文件后端；`main/` 暂时作为目标自测入口（后续计划替换为 App Shell）。设备连接只在 Task 5 刷写/监视时需要，Task 1–4 与 6 只需要本机 ESP-IDF 6.0.2。

**Tech Stack:** ESP-IDF 6.0.2（`~/.espressif/v6.0.2/esp-idf`）、ESP32-S3、FreeRTOS、NVS、FATFS + wear levelling、C11、CMake/Ninja、现有主机 CTest。

**Spec:** [01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §4；[03-Core服务接口规范](../../design/03-Core服务接口规范.md) §7.2；[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §2–§5/§7；[07-测试与验收规范](../../design/07-测试与验收规范.md) §4；[ADR-0002](../../design/adr/0002-配置与数据持久化格式.md)。

## Scope and Decisions

- 本计划是 2d 的第一个可验证切片（2d-a）：目标工程/分区/构建、真实 NVS 后端、真实 FATFS 挂载与文件后端、`core_config` 真实持久化接线、片上自测与重启持久化验证。
- 不包含：UI/App Shell/`nomi.apps-state`、网络/时间/天气、控制面/管理中心、产品 APP、真实屏幕/触摸；不改变主机测试语义或 2c 已完成范围。
- 不包含：需要可控电源夹具的**写入中物理断电**注入；本计划只做真实重启持久化、损坏/备份恢复与失败返回验证。物理断电注入和完整目标故障注入留作 2d-b（需确认电源夹具/测试台）。
- 用户已明确跳过 2c 的 `host-tests` Ubuntu CI 失败排查；本计划仍保持主机 CTest/Python/设计门禁本地通过，但不再以该远端失败作为本轮阻塞。2c 的 Important 修复与主机验证仍保留在 `main`。
- 目标硬件按 ESP32-S3、16 MiB Flash、05 §2.1 分区表；数据分区 `data` 为 3 MiB。实际开发板型号、控制台口（UART0 或 USB-Serial/JTAG）和串口设备名在 Task 5 连接设备时确认，必要时调整 `sdkconfig.defaults` 并记录。
- 环境现状（2026-12-31 核对）：ESP-IDF v6.0.2 已可用，使用既有激活脚本 `~/.espressif/tools/activate_idf_v6.0.2.sh`（Venv 位于 `~/.espressif/tools/python/v6.0.2/venv`，旧 dotii-display 项目也以此脚本构建/刷写）；不要运行 `install.sh` 重建环境，也不要用 `~/.espressif/v6.0.2/esp-idf/export.sh` 的缺省 venv 路径（该路径不存在）。激活时需临时关闭 shell 的 `nounset`（脚本内部引用未定义的 `ZSH_VERSION`）。
- `main/main.c` 在本计划中是**临时自测入口**，不是最终产品启动代码；最终 App Shell 由后续计划替换。自测固件使用测试专用 NVS 命名空间 `nomi_test` 保存阶段标记，不改变 `nomi_cfg`/`nomi_sec` 生产键布局。
- FATFS 挂载策略：只有 `data` 分区前导扇区全为 `0xFF`（空白/首次使用）时才允许 `format_if_mount_failed=true`；非空白分区挂载失败必须返回 `ESP_ERR_NOMI_STORAGE_IO`，不得自动格式化。
- 真实后端目标文件永远在目标构建编译；主机测试继续用假后端，不把 ESP-IDF 头文件带入主机测试。CMake 私有包含采用 IDF 的 `PRIV_INCLUDE_DIRS` + 仅 `core_config`/`main` 自身 `target_include_directories(... PRIVATE ...)` 的显式方式，不把 `private_include` 暴露为公共 `INCLUDE_DIRS`。
- 所有 flash/erase 操作只在 Task 5 执行；整片/分区擦除必须在执行前获得用户对设备和数据丢失的明确确认。默认测试使用专用测试设备。
- 错误码沿用 `nomi/errors.h`；目标适配器把后端/NVS/errno 错误映射为现有 `ESP_ERR_NOMI_*`（必要时 `ESP_ERR_NO_MEM`），不新增 API 版本。

## Review Focus

1. **挂载与首次格式化安全** — 空白分区才可格式化；非空白但挂载失败/损坏分区必须返回 `STORAGE_IO` 且保持数据不变；不得因自动格式化丢失旧数据。
2. **真实后端语义** — NVS 的 `*inout_len` 容量/所需长度、缺失键、`set+commit`/`erase+commit` 句柄生命周期与关闭；FATFS 的读写完整长度、`fflush/fsync/close`、`rename` 目标替换、幂等 `remove_file`、递归 `dir_stats`、`ensure_dir`、`free_space` 与 errno 映射。
3. **重启/持久化一致性** — 阶段标记只写测试 NVS 命名空间；重启后核心/APP 配置 generation/值保持；重启不重新格式化、不误删旧文件；自测失败时明确报告而非静默继续。
4. **构建/边界** — 主机 CTest 10/10 不受组件 CMake 影响；目标构建不把私有头暴露给 APP/SDK 公共 include；分区 CSV、Flash 16 MiB、factory 余量与 05 一致。
5. **设备/端口/控制台** — Task 5 必须先确认开发板/串口、Flash 容量与控制台输出；未确认前不刷写、不擦除；串口日志需能证明两阶段（首次写入→重启→持久化验证）结果。

## File Structure

- Create: `CMakeLists.txt`（根 ESP-IDF 工程）、`partitions.csv`、`sdkconfig.defaults`；修改 `.gitignore` 忽略 `sdkconfig`/`sdkconfig.old`/`managed_components/`。
- Create: `components/core_common/CMakeLists.txt`、`components/core_storage/CMakeLists.txt`、`components/core_config/CMakeLists.txt`（`cjson` 已有 CMake）。
- Create: `components/core_storage/private_include/nomi/storage_target.h`、`components/core_storage/target/nvs_target.c`、`components/core_storage/target/storage_target.c`。
- Create: `main/CMakeLists.txt`、`main/app_main.c`、`main/target_selftest.c`（或等价拆分；最终由后续 App Shell 替换）。
- Docs sync：`docs/design/01-系统架构与线程模型.md`、`03-Core服务接口规范.md`、`05-数据与存储格式规范.md`、`07-测试与验收规范.md`、`docs/design/traceability/README.md`/`storage.csv`、`README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划。

## Global Constraints

- 主机测试保持 10/10 CTest、`test_core_storage_managed` 42、`test_core_storage_path` 5、`test_core_storage_app` 14、NVS 4、config file 4、JSON 9、engine 17 个测试函数；不修改既有断言或测试假后端语义。
- 目标工具链固定 ESP-IDF 6.0.2；目标 `esp32s3`；Flash 16 MiB；分区表严格复制 05 §2.1（nvs 0x9000/0x6000、phy_init 0xF000/0x1000、factory 0x10000/0x600000、model 0x610000/0x410000、storage 0xA20000/0x2E0000、data 0xD00000/0x300000）。
- FATFS 使用 wear levelling 挂载、长文件名（LFN heap）、挂载点 `/data`；启动建立 `/data/apps`、`/data/weather`、`/data/system`；不挂载 `model`/`storage`。
- 不使用未定义格式写 `model`/`storage`；不启用 NVS Encryption/Flash Encryption/Secure Boot；不读取旧项目数据。
- 不提交生成文件 `sdkconfig`、`build/`、`managed_components/`、构建产物或设备日志中的秘密；不把本机绝对路径写入仓库。
- 目标自测不得修改真实 `nomi_sec`/Wi-Fi 凭据；测试只使用 `nomi_cfg`（核心配置）、APP 测试配置文件与 `nomi_test` 阶段标记。
- 设备连接、刷写和 erase-flash 都需要用户明确确认；Task 5 执行前报告端口、分区和将擦除的范围。未检测到设备时不得声称目标测试通过。
- 所有新的目标适配器代码先于运行在 Task 1–4 编译验证；片上测试在 Task 5 首次运行并记录真实串口输出。不得用主机假后端结果代替设备结果。
- 设计同步在 Task 6 提交；目标构建/设备验证结果写入 07、追溯表与状态文档。

---

### Task 1: ESP-IDF 目标工程骨架、分区与组件 CMake

**Files:**
- Create: `CMakeLists.txt`、`partitions.csv`、`sdkconfig.defaults`
- Modify: `.gitignore`
- Create: `components/core_common/CMakeLists.txt`、`components/core_storage/CMakeLists.txt`、`components/core_config/CMakeLists.txt`
- Create: `main/CMakeLists.txt`、`main/app_main.c`（最小启动日志）
- Modify: `tests/host/CMakeLists.txt` 仅当需要保持主机构建不受新 CMake 影响（预期不改）

**Interfaces:**
- Root project 名 `nomi_display`；组件目标源文件与 2c 主机源一致；`core_config` 需要通过自身私有 include 访问 `../core_storage/private_include`；`main` 需要访问 `core_storage`/`core_config` 私有头（仅通过 `PRIVATE` include 目录）。
- 目标应用此任务只打印芯片/IDF 版本并返回；不初始化存储。

- [ ] **Step 1: 补齐环境并验证 IDF 命令**

```bash
set +u
source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"
set -u
idf.py --version
xtensa-esp32s3-elf-gcc --version | head -1
```

Expected: `ESP-IDF v6.0.2`，esp32s3 编译器可用；若网络导致安装失败，停止并报告环境阻塞，不跳过。

- [ ] **Step 2: 写目标工程文件**

`CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nomi_display)
```

`partitions.csv` 复制 05 §2.1 的六行（从 `nvs` 到 `data`）；`sdkconfig.defaults`：

```text
CONFIG_IDF_TARGET="esp32s3"
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
CONFIG_FATFS_LFN_HEAP=y
```

`.gitignore` 增加 `sdkconfig`、`sdkconfig.old`、`managed_components/`。

组件 CMake：
- `core_common`：`idf_component_register(INCLUDE_DIRS "include")`
- `core_storage`：主机源 `storage_nvs.c`、`storage_managed_file.c`、`storage_path.c`、`storage_app_api.c`；`INCLUDE_DIRS "include"`；`PRIV_INCLUDE_DIRS "private_include"`；`REQUIRES core_common`；`PRIV_REQUIRES nvs_flash fatfs wear_levelling esp_partition`。Task 2/3 再加入目标源。
- `core_config`：源 `config_schema.c`、`config_value.c`、`config_core_schema.c`、`config_json.c`、`config_engine.c`；`INCLUDE_DIRS "include"`；`PRIV_INCLUDE_DIRS "private_include"`；`REQUIRES core_common`；`PRIV_REQUIRES core_storage cjson`；并在注册后加：
  `target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../core_storage/private_include")`。
- `main`：`idf_component_register(SRCS "app_main.c" INCLUDE_DIRS "" PRIV_REQUIRES core_storage core_config core_common nvs_flash fatfs cjson)`；再加两个 `target_include_directories(... PRIVATE .../core_storage/private_include .../core_config/private_include)`。

`main/app_main.c` 最小实现：

```c
#include "esp_log.h"
#include "esp_system.h"
#include "nomi/errors.h"
static const char *TAG = "nomi.target";
void app_main(void)
{
    ESP_LOGI(TAG, "NOMI target boot: core_common=%d", (int)ESP_OK);
}
```

- [ ] **Step 3: 构建目标工程**

```bash
export IDF_PATH="$HOME/.espressif/v6.0.2/esp-idf"
source "$IDF_PATH/export.sh"
idf.py -B build/target set-target esp32s3
idf.py -B build/target build
idf.py -B build/target size
```

Expected: 目标构建成功并生成 `build/target/nomi_display.bin`，`idf.py -B build/target size` 不超过 6 MiB factory；主机 `ctest --test-dir build/host` 仍为 10/10。主机测试占用 `build/host`，目标构建用 `build/target`，不要对根 `build/` 运行 IDF 的 fullclean。此时不需要设备。

- [ ] **Step 4: 提交**

```bash
git add CMakeLists.txt partitions.csv sdkconfig.defaults .gitignore \
  components/core_common/CMakeLists.txt components/core_storage/CMakeLists.txt \
  components/core_config/CMakeLists.txt main/CMakeLists.txt main/app_main.c
git commit -m "build: add ESP-IDF target project skeleton"
```

---

### Task 2: 真实 NVS 后端与目标 NVS 初始化

**Files:**
- Create: `components/core_storage/private_include/nomi/storage_target.h`
- Create: `components/core_storage/target/nvs_target.c`
- Modify: `components/core_storage/CMakeLists.txt`
- Modify: `main/app_main.c`（初始化 NVS + `core_config_configure` + 最小 NVS 冒烟；不挂载 FATFS）
- Possibly update `sdkconfig.defaults` for NVS if needed (expected no)

**Interfaces:**
- `storage_target.h` 至少声明：
```c
esp_err_t core_storage_target_nvs_init(void);
const core_storage_nvs_backend_t *core_storage_target_nvs_backend(void);
```
- `nvs_target.c` 使用 ESP-IDF `nvs_flash_init`/`nvs_open`/`nvs_get_blob`/`nvs_set_blob`/`nvs_erase_key`/`nvs_commit`/`nvs_close`，提供 `core_storage_nvs_backend_t`。由于 facade 的 `commit(void *ctx)` 没有命名空间参数，目标后端在一次 `set_blob`/`erase_key` 中保留打开的 `nvs_handle_t`，在 `commit` 中提交并关闭；失败立即关闭并清空挂起句柄。`get_blob` 使用临时只读句柄。
- 目标 NVS 后端 `get_blob` 先查询所需长度：`nvs_get_blob(handle,key,NULL,&required)`，缓冲不足设置 `*inout_len=required` 返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`，缺失返回 `ESP_ERR_NOMI_NOT_FOUND`；错误映射 `ESP_ERR_NVS_NOT_FOUND`→`NOT_FOUND`，`ESP_ERR_NVS_NOT_ENOUGH_SPACE`→`STORAGE_FULL`，其他→`STORAGE_IO`。
- `core_storage_target_nvs_init` 只调用 `nvs_flash_init`；遇到 `ESP_ERR_NVS_NO_FREE_PAGES`/`ESP_ERR_NVS_NEW_VERSION_FOUND` 返回错误，不自动擦除（设备测试首次使用 `idf.py erase-flash`，需用户确认）。

- [ ] **Step 1: 写目标 NVS 冒烟代码并编译**

在 `main/app_main.c` 中（或临时 `main/target_selftest.c`）在 Task 1 的日志后调用：

```c
ESP_ERROR_CHECK(core_storage_target_nvs_init());
core_config_config_t cfg = {.nvs = core_storage_target_nvs_backend()};
ESP_ERROR_CHECK(core_config_configure(&cfg));
uint32_t generation = 0;
ESP_ERROR_CHECK(core_config_get_core_generation(&generation));
ESP_LOGI(TAG, "NOMI target config generation=%" PRIu32, generation);
core_config_value_t value = {.id = "language", .type = CORE_CFG_TYPE_ENUM, .s = "en-US"};
core_config_patch_result_t result = {0};
ESP_ERROR_CHECK(core_config_core_patch(1, false, 0, &value, 1, &result));
ESP_LOGI(TAG, "NOMI target config patch generation=%" PRIu32, result.generation);
```

先运行目标构建，预期在 `core_storage_target_*` 未定义时链接失败（RED）；再实现 `nvs_target.c`/头文件并加入目标 CMake（GREEN 编译）。不在本任务声称片上冒烟通过；设备运行在 Task 5。

- [ ] **Step 2: 实现 NVS 适配器**

严格按 Interfaces 实现错误映射、句柄提交/关闭和不可用参数校验；不得改主机 `storage_nvs.c`/抽象接口。将 `target/nvs_target.c` 加入 `core_storage` 目标源。重新运行 `idf.py -B build/target build`，预期成功。

- [ ] **Step 3: 提交**

```bash
git add components/core_storage/private_include/nomi/storage_target.h \
  components/core_storage/target/nvs_target.c components/core_storage/CMakeLists.txt main/app_main.c
git commit -m "feat: add ESP-IDF NVS backend adapter"
```

---

### Task 3: FATFS 挂载、空白检测与真实文件后端

**Files:**
- Modify: `components/core_storage/private_include/nomi/storage_target.h`
- Create: `components/core_storage/target/storage_target.c`
- Modify: `components/core_storage/CMakeLists.txt`

**Interfaces:**
- `storage_target.h` 新增：
```c
esp_err_t core_storage_target_data_mount(void);
const core_storage_backend_t *core_storage_target_file_backend(void);
```
- `core_storage_target_data_mount`：用 `esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, "data")` 查找 `data`；读前导扇区判断是否全 `0xFF`。仅空白时 `esp_vfs_fat_spiflash_mount_rw_wl("/data","data", &mount_config, &wl_handle)` 且 `format_if_mount_failed=true`；非空白时 `format_if_mount_failed=false`，挂载失败返回 `ESP_ERR_NOMI_STORAGE_IO`，不改分区。成功后 `mkdir` 确保 `/data/apps`、`/data/weather`、`/data/system`，失败返回 `STORAGE_IO`；保留 `wl_handle` 到进程结束。日志不打印秘密。
- `storage_target.c` 的 `core_storage_backend_t` 八操作：
  - `file_size`/`read_file`：`stat`/`fopen` 完整读取，`ENOENT`→`NOT_FOUND`，短读/IO→`STORAGE_IO`。
  - `write_file`：完整写、`fflush`、`fsync`（若 VFS 返回 ENOSYS 记录一次并在 close 时以关闭结果为准，具体在实现注释中说明）、close，`ENOSPC`→`STORAGE_FULL`，其他→`STORAGE_IO`。
  - `remove_file`：缺失返回 `OK`（幂等），其他错误→`STORAGE_IO`。
  - `rename_file`：源缺失→`NOT_FOUND`；目标存在时先移除目标再 `rename`；失败→`STORAGE_IO`。
  - `dir_stats`：递归遍历普通文件，返回总字节/文件数；目录缺失→`NOT_FOUND`；错误传播为 `STORAGE_IO`。
  - `ensure_dir`：递归创建，已存在且为目录返回 `OK`。
  - `free_space`：`esp_vfs_fat_info("/data", &total, &free)`，失败→`STORAGE_IO`，返回 `free`。
- 所有路径必须经 VFS `/data`，不直接调用 flash 写接口；不访问 `/data` 之外目录。

- [ ] **Step 1: 写文件后端代码与目标构建验证**

先加入目标源并实现空白检测/挂载/目录创建；再实现八操作。`idf.py -B build/target build` 必须成功；主机 CTest 仍 10/10。Task 5 之前不能声称真实挂载/读写通过。

- [ ] **Step 2: 在 `main/app_main.c` 接线（为 Task 4 做准备）**

`app_main` 按顺序调用 `core_storage_target_nvs_init()`、`core_storage_target_data_mount()`，构造 `core_storage_config_t`（静态 64 KiB `work_buf`、真实文件 backend、`app_registered` 测试回调）并调用 `core_storage_configure`；再用真实 NVS backend 调用 `core_config_configure`。`app_registered` 回调只对测试注册的 app id 返回 true；不要把核心路径硬编码为某 APP 业务分支。

- [ ] **Step 3: 提交**

```bash
git add components/core_storage/private_include/nomi/storage_target.h \
  components/core_storage/target/storage_target.c components/core_storage/CMakeLists.txt \
  main/app_main.c
git commit -m "feat: add FATFS mount and target file backend"
```

---

### Task 4: 目标自测固件与重启持久化阶段

**Files:**
- Create: `main/target_selftest.c`（或与 `app_main.c` 等价拆分；需在 `main/CMakeLists.txt` 加入）
- Modify: `main/app_main.c`、`main/CMakeLists.txt`
- Possibly add target test helper source in `main/` only; no host test changes.

**Interfaces:**
- 自测使用真实 `core_storage`/`core_config` 及目标后端；测试专用 NVS namespace `nomi_test`（键名 ≤15），阶段标记只在自测中使用。
- 自测测试 APP schema（settings_version 2，5 字段）：bool `weather_enabled`、int `weather_refresh_minutes`、number `weather_latitude`、string `weather_location_name`、enum `language`，默认值与 2c fixture 对齐；APP id `today`。
- 片上输出固定前缀：`NOMI-TARGET-TEST phase=<n> <name>: PASS|FAIL`；失败累计；结束时打印 `NOMI-TARGET-TEST RESULT: PASS|FAIL`。阶段 0 完成写入后设置 `nomi_test`/`selftest_phase=1` 并打印 `NOMI-TARGET-TEST REBOOTING`，延时 1 秒调用 `esp_restart()`；阶段 1 只验证重启后的持久化并打印最终 PASS（不再次重启）。若阶段值异常/标记损坏，报告并停止，不循环重启。
- 目标测试至少覆盖：

| 测试 | 断言 |
| --- | --- |
| 首次启动/挂载 | `core_storage_target_init` 两步成功；`/data/apps`、`/data/weather`、`/data/system` 存在；空白 `data` 分区首次格式化 |
| 核心配置 | 默认值/generation 0；`core_config_core_patch` 写 `language=en-US`、`weather_refresh_minutes=60`；getter 立即反映；NVS 重新 configure 保持值/generation |
| APP 配置 | `core_config_register_app("today",2,...)` 成功；缺失文件回默认且不建文件；patch 写 `/data/apps/today/config.json`，全部字段与 generation 正确；空 patch 不改文件 |
| 真实文件存储 | 通过 `core_storage_write_file_atomic/read_file/delete_file` 在 `state`/`cache` 写入、读回、删除；缺失读取返回 `NOT_FOUND`；配额边界可用小文件验证 |
| 受管恢复 | 用 VFS 原始写构造损坏主文件 + 合法 `.bak`（或在主文件缺失时只放 `.bak`），重新 configure/register 后读回有效值并确认主文件恢复；不损坏测试配置永久丢失 |
| 重启持久化 | 阶段 0 写入核心/APP 配置后自动重启；阶段 1（同一固件、未擦除数据）验证 generation/值仍在且文件未丢失，打印最终 PASS |
| 未来版本只读 | 阶段 1 或阶段 0 末尾用 VFS 写入带更高 `format_version` 的最小 APP 文件到临时测试 app 目录/或仅 codec 测试；重新 register 后 patch 返回 `SCHEMA_VERSION` 且文件字节不变（若使用独立测试 app 目录，测试后保留或清理需记录） |

说明：`/data` 的测试数据属于专用测试固件；执行 Task 5 前须确认设备可擦除。测试不写入 `nomi_sec`/Wi-Fi 配置。

- [ ] **Step 1: 写目标自测代码并编译**

实现 API 初始化、测试 schema、测试函数与阶段状态机；先构建目标（不运行）。`idf.py -B build/target build` 必须成功；主机 CTest 保持 10/10。检查二进制/分区余量 `idf.py -B build/target size`。

- [ ] **Step 2: 静态检查与提交**

```bash
git diff --check
git add main/app_main.c main/target_selftest.c main/CMakeLists.txt
git commit -m "test: add target storage and config reboot self-test"
```

---

### Task 5: 设备连接、刷写与真实运行验证（需要用户连接设备）

**Files:**
- No source files expected; may modify `sdkconfig.defaults`/console config only if actual board requires, and record.

**Interfaces:**
- Task 5 开始前检查 `/dev/cu.usbmodem*`、`/dev/cu.usbserial*` 或 `ls /dev/ttyUSB*`；先向用户报告检测到的设备/端口，要求连接 ESP32-S3 并确认可擦除/刷写范围。**未检测到设备或用户未确认时停在此任务，不声称片上通过。**
- 若板子只暴露 USB-Serial/JTAG 且 UART0 无输出，按实际板子设置 `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`/相关 console 选项，重新构建并记录；不要猜测端口或静默切换。

- [ ] **Step 1: 探测设备与用户确认**

```bash
ls -1 /dev/cu.* /dev/tty.usb* 2>/dev/null || true
```

将端口、板型、Flash 16 MiB 与 `idf.py erase-flash` 的影响（擦除整个 Flash，包括 NVS/数据分区）告知用户并取得确认。测试前确认 `partitions.csv` 与 05 一致。

- [ ] **Step 2: 首次空白分区验证**

在用户确认后，使用专用测试设备：

```bash
set +u
source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"
set -u
idf.py -B build/target -p <PORT> erase-flash
idf.py -B build/target -p <PORT> flash monitor
```

预期：首次启动日志显示 `data` 分区为空并格式化成功，创建三个目录；阶段 0 测试成功、设置阶段标记并自动重启；阶段 1 在重启后验证持久化并打印 `NOMI-TARGET-TEST RESULT: PASS`。若失败，记录完整串口输出并回到 Task 2–4 修复后重试。

- [ ] **Step 3: 二次运行/幂等验证（不擦除）**

不擦除 Flash，再执行 `idf.py -B build/target -p <PORT> monitor`（或 `flash monitor`；纯监视不写 Flash），确认阶段 1/已持久化结果可见、数据分区不重新格式化、核心/APP 配置 generation/值保持；收集串口日志。若需要重跑阶段 0，必须先向用户确认擦除范围，不能擅自擦除。

- [ ] **Step 4: 记录结果**

将实际端口、板型、控制台配置、构建大小、首次格式化、阶段 0/1 结果、重启持久化结果写入执行账本/07/计划报告；不得把主机结果写成设备结果。

---

### Task 6: 文档/追溯同步、主机回归与最终评审

**Files:**
- Modify: `docs/design/01-系统架构与线程模型.md` — 目标工程目录/CMake 私有头访问约束、main 暂为自测入口、设备测试限制。
- Modify: `docs/design/03-Core服务接口规范.md` — 目标后端接口/初始化与错误映射、NVS 句柄提交语义、FATFS 挂载/格式化限制。
- Modify: `docs/design/05-数据与存储格式规范.md` — 实际挂载 API/耐磨挂载参数、空白检测方案、真实目标测试结果（首次格式化/重启持久化）。
- Modify: `docs/design/07-测试与验收规范.md` — 增补 T-COMP-NVS-01/T-COMP-FS-01/ T-COMP-CONFIG-01 当前主机+目标覆盖状态；真实断电注入仍 planned。
- Modify: `docs/design/traceability/{README.md,storage.csv}` — 记录目标 NVS/FATFS 主机/目标证据与未完成项；不要虚增“真机断电注入”为 implemented。
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划头部 — 2d-a 完成状态、测试结果、后续 2d-b/2d 完整计划说明；host-tests CI 已知问题按用户要求记录为未处理。
- If actual board/console/partition/Flash differs from assumptions: update 05/07/README/CONTEXT with measured values and rationale; do not silently diverge.

- [ ] **Step 1: 运行主机回归与目标构建回归**

```bash
cmake -S tests/host -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
python3 -m unittest discover -s scripts/tests -v
BASE=$(git merge-base origin/main HEAD)
python3 scripts/checks/run_all.py --repo-root . --base "$BASE" --head HEAD
cmake -S tests/host -B build/host-asan -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -g'
cmake --build build/host-asan
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 ctest --test-dir build/host-asan --output-on-failure
source "$HOME/.espressif/v6.0.2/esp-idf/export.sh"
idf.py -B build/target set-target esp32s3
idf.py -B build/target build
idf.py -B build/target size
git diff --check -- . ':(exclude)components/cjson'
```

Expected: 主机 CTest 10/10、Python 43、门禁 5/5、ASan/UBSan 10/10、目标 `idf.py -B build/target build` 成功、`idf.py -B build/target size` factory 余量记录；`git diff --check` 排除 vendored cJSON（已知上游空白）。

- [ ] **Step 2: 提交文档并进入评审**

```bash
git add docs/design/01-系统架构与线程模型.md docs/design/03-Core服务接口规范.md \
  docs/design/05-数据与存储格式规范.md docs/design/07-测试与验收规范.md \
  docs/design/traceability/README.md docs/design/traceability/storage.csv \
  README.md AGENTS.md docs/CONTEXT_HANDOFF.md \
  docs/superpowers/plans/2026-12-31-esp-idf-target-storage.md
git commit -m "docs: record ESP-IDF target storage verification"
```

之后按流程做 whole-branch review（fresh reviewer）；只修复 Critical/Important；记录 Rulings/Minors；合并 `main`、推送、核实远端 CI。设备结果以 Task 5 的真实串口证据为准，未连接设备时不得标记 2d 完成。

---

## Execution Results（2026-12-31）

- **Task 1–4**：提交 `a413606`（目标工程骨架与分区/组件 CMake）、`68d23ea`（真实 NVS 适配器）、`36bd1f6`（FATFS 挂载/空白检测与文件后端）、`387e252`（临时片上自测固件与两阶段重启持久化）。每个任务均运行目标构建与主机 CTest 10/10。
- **环境**：复用既有 ESP-IDF v6.0.2 激活脚本 `~/.espressif/tools/activate_idf_v6.0.2.sh`（venv 在 `~/.espressif/tools/python/v6.0.2/venv`），未重装环境；目标构建目录 `build/target`，主机测试 `build/host`。计划中 `export.sh` 的缺省 venv 路径不存在，已在计划中更正。
- **Task 5 设备**：用户确认整片擦除并刷写后，使用 `/dev/cu.usbmodem101`（ESP32-S3 QFN56 rev v0.2、8 MB PSRAM、16 MB Flash、USB-Serial/JTAG）执行 `erase-flash`、`flash`、`monitor`。首次运行使用默认 3584 字节 main 任务栈时，在 `test_app_config_persistence` 的 FATFS `stat` 处触发任务看门狗（核心配置测试此前已 PASS）；判断为栈不足（`core_config_configure`/解码路径的两个 `core_config_doc_t` 栈局部量约 1.8 KiB/个，叠加 FATFS 栈帧），在 `sdkconfig.defaults` 增加 `CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`（提交 `3f6f545`），重新构建、重新擦除并刷写后两阶段均通过。未测栈高水位。
- **Task 5 最终设备结果**：阶段 0 `directories`、`core-config-persistence`、`app-config-persistence`、`public-file-storage`、`managed-recovery`、`future-version-read-only` 全部 PASS，打印 `RESULT: PASS` 与 `REBOOTING`；自动重启后阶段 1 `reboot-persistence: PASS`、`RESULT: PASS`。不擦除再次监视启动，阶段 1 仍 PASS，且无 FATFS 格式化/挂载失败日志；首次启动日志确认空 `data` 分区先报 `No filesystem detected` 再格式化、挂载并建立三个目录。串口原始日志保存在本机临时目录（`/tmp/nomi-device-2.log`、`/tmp/nomi-device-3.log`，不提交仓库）。
- **构建/资源**：`idf.py -B build/target build` 成功；最终 `nomi_display.bin` 0x41110 字节（factory 0x600000，0x5beef0 / 96% 余量；评审修复前临时为 0x40890）；分区与 05 §2.1 一致。
- **主机/门禁回归**：主机 CTest 11/11（新增 `test_core_storage_target_dir_stats` 3 个回归用例）；ASan/UBSan（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）11/11；Python 43 项通过；`scripts/checks/run_all.py` 5/5 通过（base `eaad78e`）；`git diff --check`（排除 vendored cJSON）无输出。
- **未完成/不在 2d-a 范围**：写入中物理断电注入与完整目标故障注入（2d-b，需用户另行确认计划与电源夹具）；超限高版本文件写入前识别；FreeRTOS 并发锁；非空白挂载失败/IO 注入；配额/满/只读错误路径；`nomi.apps-state`、App SDK/App Shell/UI/网络/控制面与产品 APP。2c 远端 `host-tests` GitHub Actions 构建失败按用户明示跳过，保持未处理；本地主机测试通过。

---

### Whole-Branch Review（2026-12-31）

- 评审范围 `eaad78e..a93e047`，fresh 只读评审员；评审复查基线：主机 CTest 10/10、ASan/UBSan 10/10、Python 43、`run_all` 5/5、目标增量与干净构建成功；真机日志确认两阶段与不擦除二次启动。
- 结论：**With fixes — 0 Critical / 2 Important**（另记录 5 类 Minor/精确性项；无运行时 Critical 缺陷）。
- **Important 1（已修复，提交 `96c03b3`）**：`main/target_selftest.c` 的 APP 配置测试缺少计划要求的断言（注册后不建文件、全部 5 字段读回、空 patch 不改文件）。已补齐；空 patch 检查同时比较文件大小、mtime 与内容（等待 >2 秒以覆盖 FAT 2 秒时间戳分辨率）。修复后在提交 `96c03b3` 固件上按用户确认重新整片擦除并刷写，阶段 0/1 全部 PASS（`/tmp/nomi-device-4.log`）；不擦除二次启动阶段 1 PASS 且无重新格式化（`/tmp/nomi-device-5.log`）。
- **Important 2（已修复，提交 `96c03b3`）**：`components/core_storage/target/storage_target.c` 的 `dir_stats_recursive` 未区分 `readdir` 的目录结束与 I/O 错误（ESP-IDF `vfs_fat_readdir` 出错返回 NULL 并设置 errno），可能返回 OK 与部分统计。已改为每次调用前清零 errno，返回 NULL 且 errno 非 0 时按 errno 映射。先在独立最小测试中观察旧实现返回 `ESP_OK`（部分统计 4 字节/1 文件）而应返回 `STORAGE_IO`（RED），修复后 `EIO`→`STORAGE_IO`、`ENOSPC`→`STORAGE_FULL`、目录结束→`ESP_OK`（GREEN）；并固化为 `tests/host/test_core_storage_target_dir_stats.c`（3 个用例，CTest 11/11）。
- **Rulings / Minors（均不阻塞 2d-a，不重开任务）**：
  - `data_path_valid` 接受 `/data/../x`：当前调用方（`core_storage` 路径校验）已拒绝 `..`，判为防御纵深 Minor，延后到后续硬化。
  - `s_data_mounted` 在三个目录创建之前置位：目录创建失败时 `app_main` 的 `ESP_ERROR_CHECK` 中止/复位，不存在同次启动重试路径；判为 Minor，随启动降级/恢复计划处理。
  - Task 3 说明中的“fsync 返回 `ENOSYS`/`EINVAL` 时记录一次”未实现；当前静默忽略并与 03/05 文档一致，判为可接受 Minor，后续需要观测再补日志。
  - 文档精确性：已修正 `nvs_init` 先关闭待提交句柄、`dir_stats`/`ensure_dir` 错误措辞、05 中“不格式化/不擦除”的 wear-levelling 元数据例外、07/追溯表把公共测试文件误写为重启保留的表述。
  - 阶段标记异常时未打印 `RESULT: FAIL`、阶段 0 失败后需擦除才能重跑：保留现状并记录（测试固件仅用于 2d-a；擦除需用户确认）。
- 评审建议（后续）：多任务/并发写入前序列化或移除单一全局待提交 NVS 句柄；2d-b 增加非空白/损坏 FAT+WL 头、已有 `.bak` 轮换、配额/满、写入中物理断电注入。

---

## Verification Notes

- 本计划 2d-a 不含物理写入中断电注入；若用户需要，另开 2d-b 并准备可控电源夹具/测试台。该未完成项必须记录在结果与状态文档中。
- 目标构建不代替主机测试；主机 CTest 与目标集成测试都要有实际输出。
- 设备连接/刷写前先报告端口与擦除范围；未获确认不执行 `erase-flash` 或分区擦除。
- 如果 IDF 6.0.2 安装/网络失败，先报告阻塞，不用 6.1.1 或主机结果替代目标验证。
