# core_weather：设备直连天气、缓存、刷新与订阅（4c） Implementation Plan

> 评审/执行状态：**已获用户确认（2026-12-31，含 BigDataCloud 反查省市与天气启动前移）**；按 `executing-plans` 在独立 worktree 本地内联执行并逐步 TDD；**实现、目标构建与真机验证已完成（2026-12-31；最终干净代码提交 `4e1b578`）**；Task 7 文档已同步；Task 8 首次 fresh review 为 0 Critical / 5 Important / 8 Minor（With fixes），Important 修复已提交并经复核 **Ready to merge（0 Critical / 0 Important）**；已 ff 合并 `main`（`6e658bf`）并推送；`design-guards` 成功，`host-tests` 已知 `Build host tests` 失败按用户指示不调查。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 实现 [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §6 的 `core_weather`：读取 `core_config` 天气设置、加载 `/data/weather/cache.json`、按位置/网络/时间条件刷新腾讯天气或 Open-Meteo、失败有界退避并保留最后有效快照、提供 `core_weather_get_snapshot/request_refresh/subscribe/unsubscribe` 与 `app_weather_subscribe/unsubscribe`，并为后续 Today 提供设备直连天气数据。不实现 Today UI、控制面或管理中心。

**Architecture:** 新增 `components/core_weather`：公开 `nomi/weather.h`（03 §6 冻结类型/四个 API），内部纯 C `weather_parse.c`（Open-Meteo/Tencent/BigDataCloud 响应解析与归一化）、`weather_cache.c`（05 §6 缓存 JSON 编解码/校验）、`weather_provider.c`（URL 构建/反向地理编码/腾讯→Open-Meteo 回退）、`weather_service.c`（快照状态机、刷新/退避、订阅、scope 取消与清理）及 `weather_config.c`（`core_config` listener）。`core_storage` 增加 `/data/weather/cache.json` 的受管原子读写 helper；`core_ui` 作用域增加内部 cleanup/cancel 能力以支持订阅生命周期。目标 `target/weather_task_esp.c` 创建 `weather` 任务（栈 8192、优先级 3、核 0、TWDT），通过核心公开 API 取网络/时间/存储/HTTP；`app_sdk` 转出 `nomi/weather.h` 并提供 `app_weather_subscribe/unsubscribe`（APP 不直接访问 `core_net`）。

**Tech Stack:** C11、ESP-IDF 6.0.2、vendored cJSON v1.7.19（仅 `core_weather` 私有实现）、`core_net` 受控 HTTPS、`core_time`、`core_config`、`core_storage`、`core_ui` scope、FreeRTOS、CMake/CTest、ASan/UBSan、ESP32-S3 设备 `/dev/cu.usbmodem101`。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §6（API-26..30）、§5.2；[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §6（缓存格式）、§7（受管原子写/恢复）；[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §3/§4.1/§5/§9；[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §3.1/§9；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3/§4/§5/§8；[Today 功能设计](../../apps/today/功能设计.md) §3.3。

## Global Constraints

- 只实现 `core_weather`、必要的 `core_storage`/`core_ui`/`app_sdk` 扩展、目标天气任务与文档；**不实现** Today UI、启动器/系统页面、控制面、`core_log`、动作线程或管理中心；APP 仍不得直接调用 `core_net`/`core_control`（`app_sdk` 不转出 `nomi/net.h`）。
- 公共类型/枚举/字段严格按 03 §6；`get_snapshot` 任意任务非阻塞；`request_refresh` 任意任务非阻塞；`subscribe/unsubscribe` 仅 UI 任务；回调只在 UI 任务执行、指针只在回调期间有效。无数据返回 `ESP_OK` 且 `available=false`，用 `last_error` 表达原因；`fresh` 在系统时间无效时必须为 false。
- 刷新策略：`weather_enabled=false` 不请求；`auto` 先腾讯、失败回退 Open-Meteo；强制 provider 不跨源；手动刷新合并进行中请求；只有位置已设置、WiFi/IP 就绪且系统时间有效才发请求；失败有界退避 1/5/15 分钟封顶（Phase 0 可校准）；失败保留最后有效缓存并置 `last_error`；成功才写缓存。
- 天气缓存 `/data/weather/cache.json` ≤8 KiB，格式/版本/字段按 05 §6；经纬度必须匹配当前配置（容差 1e-6 度）；位置变化后旧缓存不得作为新位置数据；缓存写入/恢复必须走 `core_storage` 受管原子接口，`core_weather` 不直接拼路径或调用 FATFS。
- 提供方适配器全部私有实现；不把原始响应正文、位置隐私、凭据或 URL 查询写入日志；测试夹具使用脱敏/合成数据。真实网络验证只用本机忽略的测试 WiFi 与公开测试坐标；不提交凭据/真实位置/响应正文。
- 计划确认后，温度/风速缓存统一 SI（°C、km/h）；`weather_units` 仅影响 Today 展示，不改变缓存/快照单位。天气任务必须订阅并喂 TWDT，HTTP 等待不得无限阻塞。
- 目标启动顺序调整：为让 Today 激活时 `get_snapshot`/`subscribe` 已可用，`app_main` 在 `core_net_target_start()` 后、`core_ui_start()` 前启动 `core_weather_target_start()`；同步更新 01 §4.1（步骤 9 天气前移）与实现状态，不改变其他服务顺序。
- 刷写不擦除 NVS/data；TDD 先 RED 后 GREEN；完成前跑全部门禁、fresh review、合并 `main`、推送与 CI；已知 2c 远端 `host-tests` Linux 构建失败按用户指示不调查。

## Review Focus

- **提供方与位置隐私**：腾讯 `wis.qq.com` 的 province/city 只能由经纬度经 BigDataCloud 反查得到，不得把 `weather_location_name` 当请求参数；自动回退只在腾讯失败时发生，强制 provider 不跨源；URL 编码/长度/响应上限/超时/非 200/畸形 JSON 都要有明确错误；日志不泄露响应正文、精确位置或凭据。
- **缓存/位置一致性**：缓存格式/版本/必填/可选字段、NaN/Inf 拒绝、8 KiB 上限、位置容差、位置变化失效、损坏/`.bak`/`.tmp` 恢复、缓存写失败不覆盖内存最后快照、跨重启 fresh/stale；天气缓存 helper 不共享 `g_storage.work_buf`（使用自己的 8 KiB verify 缓冲），`core_storage` 后端跨服务并发锁仍为后续事项（当前仅天气任务写缓存）。
- **刷新状态机**：enabled/位置/网络/时间四条件、首次抓取、手动刷新合并、成功/失败/超时/解析/存储错误映射、1/5/15 分钟退避封顶与成功后重置、刷新中配置变化使旧结果失效、`fresh` 动态计算、时间无效不得 fresh。
- **订阅/线程/生命周期**：subscribe/unsubscribe 仅 UI 任务、初始与最终快照可达、合并/丢弃中间快照、同一订阅不并发、unsubscribe 后无新回调、scope 销毁自动取消、回调启动后取消、无 UAF/泄漏、调用方 storage 生命周期、锁外投递、不反向获取锁。
- **目标/资源与边界**：`weather` 任务栈 8192/优先级 3/核 0、TWDT、启动不等待网络成功、HTTP 阻塞只在 weather 任务、缓存/响应缓冲（8 KiB，不能放在 8 KiB 栈上）、`app_sdk` 只转出 `nomi/weather.h`、core_weather→core_net/time/config/storage/ui 依赖无环、CMake/私有头边界、目标镜像/DIRAM/堆/PSRAM/stack/flushes。
- **测试与证据**：主机测试不使用真实 WiFi/密码/外部网络；真实设备只验证公开测试坐标与本地 WiFi；T-INT-WEATHER-01 只按实际覆盖标 implemented/partial；不把 fixture 结果写成真实设备通过；不提前声称 Today 完成。

---

## Scope and Decisions

### 1. 提供方接口决策（需用户确认）

03 §6 目前只冻结“腾讯优先、Open-Meteo 回退”，但没有给出精确 URL/字段；07 §8 将 fixture 留给天气实现/PoC 冻结。当前 `core_config` 只有 `weather_latitude`/`weather_longitude`/`weather_location_name`，且 `weather_location_name` 明确“仅供显示，不参与请求必需参数”。因此计划采用**无密钥、无自定义请求头**的实现：

- **Open-Meteo**（按经纬度）：
  `https://api.open-meteo.com/v1/forecast?latitude=<%.4f>&longitude=<%.4f>&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,wind_direction_10m&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto`
- **腾讯天气**（`wis.qq.com/weather/common`）：
  1. 先用 BigDataCloud 无密钥反向地理编码
     `https://api.bigdatacloud.net/data/reverse-geocode-client?latitude=<%.4f>&longitude=<%.4f>&localityLanguage=zh`
     取 `principalSubdivision` 与 `city`（`city` 为空回退 `locality`；`principalSubdivision` 为空回退 `city`；两者都空则腾讯适配失败）。
  2. 再请求
     `https://wis.qq.com/weather/common?source=pc&weather_type=observe%7Cforecast_24h&province=<percent-encoded>&city=<percent-encoded>`
     只使用 `observe` 的 `degree/humidity/weather/weather_code/wind_power/wind_direction_name/update_time` 与 `forecast_24h["0"]` 的 `day_weather/day_weather_code/min_degree/max_degree`。
- 两个提供方均通过 `core_net_http_get`（`accept="application/json"`、`timeout_ms=8000`、响应缓冲/上限 8192 字节、证书包校验、禁重定向）；不发送 `Referer`/`User-Agent` 自定义头（实测 `wis.qq.com` 不要求）。`http_status != 200` 视为 `PROVIDER`；超时映射 `TIMEOUT`；解析失败映射 `PARSE`。
- 腾讯的原始天气码使用响应中的 `day_weather_code`（回退 `observe.weather_code`）解析为整数；条件用中文描述映射到 `core_weather_cond_t`；`provider_condition_code` 未知为 -1。
- **这是本计划唯一需要额外确认的第三方依赖**：BigDataCloud 仅用于把经纬度解析成腾讯接口要求的省市名，不保存/写入用户配置，不用于展示（`location_name` 仍来自配置）。若你希望改为腾讯 LBS 天气 API + 配置密钥，或本轮只做 Open-Meteo、把腾讯适配留到后续，请在确认时说明；否则按上述 URL/字段冻结 fixture。

### 2. 公共 API 与调用方存储

03 §6 的 `core_weather_sub_t` 只有前置声明，但“存储由调用方提供”要求它能被调用方分配。本计划在 `nomi/weather.h` 定义完整句柄存储（字段视为私有）：

```c
typedef struct {
    void *node;        /* core_weather 私有节点；调用方不得访问 */
    uint32_t token;    /* 订阅令牌；调用方不得访问 */
} core_weather_sub_t;
```

函数签名保持 03 §6 不变：`core_weather_get_snapshot`、`core_weather_request_refresh`、`core_weather_subscribe`、`core_weather_unsubscribe`。`app_sdk.h` 转出 `nomi/weather.h` 并新增：

```c
esp_err_t app_weather_subscribe(app_ctx_t *ctx, core_weather_cb_t cb,
                                void *user_ctx, core_weather_sub_t *sub);
esp_err_t app_weather_unsubscribe(core_weather_sub_t *sub);
```

`core_weather_sub_t` 由 APP 在激活期间持有；`subscribe` 在 UI 任务调用并注册 scope cleanup，`unsubscribe` 在 UI 任务调用；scope 销毁自动取消订阅且不要求调用方在销毁后再访问句柄。

### 3. 快照/缓存/刷新口径

- 内部 `core_weather_settings_t`：`enabled`、`provider`（auto/tencent/open_meteo）、`has_location`、`latitude`、`longitude`、`location_name[64]`、`refresh_minutes`（10..180，默认 30）。`weather_location_name` 配置值最长 64 字节（getter 需要 65 字节缓冲）；写入 settings/snapshot/cache 的 NUL 结尾字段时 UTF-8 安全截断到 **63 字节**（03 snapshot `char[64]` 的容量上限），缓存 `location.name` 同步校验 ≤63 字节。`weather_units` 不进入请求/缓存单位，展示层自行转换。
- `observed_at`：Open-Meteo 由 `current.time`（ISO 本地时间）+ `utc_offset_seconds` 换算 UTC 秒；腾讯由 `observe.update_time`（YYYYMMDDHHMM，按 UTC+8）换算；缺失/非法为 0。
- `valid_until` 在成功抓取时按 `fetched_at + refresh_minutes*60` 写入缓存；`fresh = available && time_valid && now_epoch < valid_until`，每次 `get_snapshot` 动态计算。缓存位置匹配容差 1e-6 度；provider 不同但位置相同允许作为最后有效数据加载（05 §6）。
- 启动/配置绑定后：加载缓存（缺失/损坏/位置失配丢弃），然后等待条件；没有可用缓存且条件未满足时 `last_error` 为 `LOCATION_UNSET`/`WAITING_NETWORK`/`WAITING_TIME`。有可用数据且未到期时不抓取；到期/手动刷新且条件满足时抓取。
- 抓取中 `fetching=true`；同一时刻最多一个请求。成功：更新快照、写缓存、`last_error=NONE`、写缓存失败仅置 `STORAGE`、重置退避、按刷新周期安排下一次。失败：保留最后有效数据（若有）、按 `PROVIDER`/`PARSE`/`TIMEOUT`/`STORAGE`/`UNSUPPORTED` 置 `last_error`、退避 1/5/15 分钟封顶；手动刷新合并进行中的请求，不并发第二个请求。
- 配置 listener：`app_id != NULL` 忽略；重新加载 `weather_enabled/provider/latitude/longitude/location_name/refresh_minutes`。位置变化立即清除旧位置可用数据（不把旧缓存标成新位置）；provider/刷新/开关变化重新安排；抓取期间配置变化使旧结果作废（generation/请求令牌），不得把旧位置结果写回。
- 缓存字段/省略规则按 05 §6；编码前校验有限数/范围/字符串长度/最大 8 KiB；未知可选字段省略，不写 NaN/Infinity/null；损坏/高版本/位置失配丢弃并等待重新抓取，不阻塞启动。

### 4. 线程/任务与内部扩展

- `core_weather` 服务使用内部锁保护快照/设置/订阅列表；**持锁只做内存复制/状态更新，不持锁调用 HTTP、scope 投递或 `core_config`**。天气任务循环：`core_weather_service_step()` → `esp_task_wdt_reset()` → `vTaskDelay(1000 ms)`；步骤内检查条件并在满足时执行同步 HTTP（只在 weather 任务阻塞）。
- `core_weather` 订阅节点上限 `CORE_WEATHER_SUB_MAX 8`；超过返回 `ESP_ERR_NOMI_QUEUE_FULL`。订阅服务使用服务自有节点/令牌，scope cleanup/cancel 与节点生命周期由服务管理，回调不得引用调用方已释放的存储。
- 目标 `target/weather_task_esp.c` 实现 `core_weather_target_start()`：构造端口（锁、`now_ms`、`time_valid`、`now_epoch`、`network_ready`、HTTP、缓存读写、scope 操作），`core_weather_service_init()`、`core_weather_config_bind()`、`core_weather_service_start()`，创建任务（8192/3/核 0）并订阅 TWDT。HTTP/解析/缓存缓冲使用堆或静态 8192 字节，不放在任务栈。
- `core_storage` 新增内部 helper（不进入公共 `nomi/storage.h`）：
  `core_storage_weather_cache_load(validate, validate_ctx, out_buf, out_capacity, out_len, out_source)`、
  `core_storage_weather_cache_write(data, len, validate, validate_ctx)`；
  路径固定 `/data/weather/cache.json`，max 8192；写入使用 helper 内专用 8 KiB verify 缓冲（不共享 `g_storage.work_buf`），写入前检查 `/data` 剩余空间 `len + 64 KiB` 保留；`core_storage` 后端并发锁仍为后续事项。
- `core_ui` 新增内部作用域能力（仅 `nomi/ui_internal.h`，不进公开 `nomi/ui.h`）：
  `core_ui_scope_add_cleanup(scope, fn, arg)`、`core_ui_scope_remove_cleanup(scope, fn, arg)`、`core_ui_scope_cancel(scope, cb, arg)`；cleanup 最多 8 项，`scope_destroy` 清理队列后在锁外调用 cleanup；`cancel` 从队列移除匹配的待处理回调。天气订阅用这些保证 unsubscribe/scope 销毁后无新回调且无 UAF。
- 测试夹具：`tests/host/weather_fixtures.h` 保存合成/脱敏的 Open-Meteo、Tencent、BigDataCloud、缓存成功/失败 JSON；不在仓库提交真实位置/凭据/完整响应日志。
- 目标验证需要本地测试 WiFi（已有 `.local-context/wifi-test.txt` 本机凭据）；临时自测只使用公开测试坐标（计划用 `31.2304,121.4737`），验证 Open-Meteo、腾讯/BigDataCloud、缓存/重启，自测源码不提交、日志不打印凭据/完整响应。

### 5. 测试/验收计数

- 新增主机测试 5 个：`test_core_storage_weather_cache`、`test_core_weather_parse`、`test_core_weather_provider`、`test_core_weather_service`、`test_core_weather_config` → CTest **25 → 30**；扩展 `test_core_ui_scope`（cleanup/cancel）与 `test_app_sdk`（天气 wrapper）；ASan/UBSan 30/30；Python 仍 45；门禁 5/5。
- 目标构建无 warning/error；记录镜像/DIRAM/堆/PSRAM/stack/flushes；真机成功路径、缓存重启与至少一次 provider 失败/回退（若可通过临时自测或 host fixture 达成）记录到 07 §4 与计划，未覆盖项明确列出。
- `T-UNIT-WEATHER-01`（主机）目标 implemented；`T-INT-WEATHER-01` 按真机实际证据标 implemented/partial（真机不覆盖全部失败/断网/时间无效组合时保持 partial）；`T-INT-OFFLINE-02` 不因天气首版自动标通过。Today UI 仍不在本计划。

---

### Task 1: `core_storage` 天气缓存受管读写 helper + 主机测试

**Files:**
- Modify: `components/core_storage/private_include/nomi/storage_internal.h`
- Modify: `components/core_storage/CMakeLists.txt`
- Create: `components/core_storage/src/storage_weather_cache.c`
- Create: `tests/host/test_core_storage_weather_cache.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- Produces: `CORE_STORAGE_WEATHER_CACHE_MAX (8u * 1024u)`; `core_storage_weather_cache_load(core_storage_validate_fn_t validate, void *validate_ctx, void *out_buf, size_t out_capacity, size_t *out_len, core_storage_recovery_source_t *out_source)`; `core_storage_weather_cache_write(const void *data, size_t len, core_storage_validate_fn_t validate, void *validate_ctx)`。两者路径固定 `/data/weather/cache.json`，使用 `core_storage_managed_load/write`。
- Consumes: 既有 `g_storage` 后端/work_buf 与 `core_storage_managed_load/write`。

- [x] **Step 1: 写失败测试**
  ```c
  uint8_t buf[CORE_STORAGE_WEATHER_CACHE_MAX];
  size_t len = sizeof buf;
  core_storage_recovery_source_t source = CORE_STORAGE_RECOVERY_SOURCE_NONE;
  TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, buf, sizeof buf, &len, &source)
              == ESP_ERR_NOMI_NOT_READY);
  TEST_ASSERT(core_storage_weather_cache_write("x", 1, accept_any, NULL)
              == ESP_ERR_NOMI_NOT_READY);
  /* fixture_reset 后： */
  TEST_ASSERT(core_storage_weather_cache_load(NULL, NULL, buf, sizeof buf, &len, &source)
              == ESP_ERR_NOMI_VALIDATION);
  TEST_ASSERT(core_storage_weather_cache_load(accept_any, NULL, buf, sizeof buf, &len, &source)
              == ESP_ERR_NOMI_NOT_FOUND);
  uint8_t big[CORE_STORAGE_WEATHER_CACHE_MAX + 1u];
  TEST_ASSERT(core_storage_weather_cache_write(big, sizeof big, accept_any, NULL)
              == ESP_ERR_NOMI_QUOTA);
  TEST_ASSERT(core_storage_weather_cache_write("x", 1, accept_any, NULL) == ESP_OK);
  TEST_ASSERT(fake_storage_equal(&fake, "/data/weather/cache.json", "x", 1));
  TEST_ASSERT(strcmp(fake.last_ensured_path, "/data/weather") == 0);
  ```
  另断言：剩余空间 `< len + 64 KiB`→`STORAGE_FULL` 且主文件不变；`fake_storage_corrupt_next_write`/截断失败不覆盖；`.tmp`/`.bak` 恢复源与损坏主文件改名 `.corrupt`（复用受管文件行为）；verify 缓冲不占用 `core_storage.work_buf`。
- [x] **Step 2: 运行 RED**
  Run: `cmake -S tests/host -B build/host && cmake --build build/host`
  Expected: 新测试目标因缺 `storage_weather_cache.c`/符号失败（记录缺源或未定义符号）。
- [x] **Step 3: 实现 helper**
  按 `storage_app_api.c` 的 `app_config_load/write` 模式实现：`!g_configured`→NOT_READY；参数校验；`len > 8 KiB`→QUOTA；`free_space < len + 64 KiB`→STORAGE_FULL；`ensure_dir("/data/weather")`；`core_storage_managed_load/write`；write 使用 helper 内专用 8 KiB verify 缓冲；path 固定常量，不接受 app_id。
- [x] **Step 4: 运行 GREEN 并回归**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`；Expected: CTest **26/26**。
- [x] **Step 5: 提交**
  `git add components/core_storage tests/host && git commit -m "feat: add weather cache storage helper"`

### Task 2: 公共天气模型、解析/归一化与缓存 codec

**Files:**
- Create: `components/core_weather/include/nomi/weather.h`
- Create: `components/core_weather/private_include/nomi/weather_internal.h`
- Create: `components/core_weather/private_include/nomi/weather_parse.h`
- Create: `components/core_weather/private_include/nomi/weather_cache.h`
- Create: `components/core_weather/src/weather_parse.c`
- Create: `components/core_weather/src/weather_cache.c`
- Create: `components/core_weather/CMakeLists.txt`
- Create: `tests/host/weather_fixtures.h`
- Create: `tests/host/test_core_weather_parse.c`
- Modify: `tests/host/CMakeLists.txt`

**Interfaces:**
- `nomi/weather.h`：03 §6 的 `core_weather_cond_t`/`core_weather_provider_t`/`core_weather_error_t`/`core_weather_snapshot_t`/回调与四个 API；完整 `core_weather_sub_t { void *node; uint32_t token; }`；包含 `nomi/errors.h`、`nomi/ui.h`（仅 `core_ui_scope_t` 声明）。
- 内部 `weather_observation_t`：`condition`、`provider_condition_code`、`temperature_c`、`temp_min_c`、`temp_max_c`、`humidity_pct`、`wind_speed_kmh`、`wind_direction_deg`、`observed_at`。
- Produces:
  - `esp_err_t weather_parse_open_meteo(const uint8_t *json, size_t len, weather_observation_t *out);`
  - `esp_err_t weather_parse_tencent(const uint8_t *json, size_t len, weather_observation_t *out);`
  - `esp_err_t weather_parse_geocode(const uint8_t *json, size_t len, char *province, size_t province_cap, char *city, size_t city_cap);`
  - `const char *weather_condition_to_string(core_weather_cond_t condition);`
  - `bool weather_condition_from_string(const char *text, core_weather_cond_t *out);`
  - `const char *weather_provider_to_string(core_weather_provider_t provider);`
  - `bool weather_provider_from_string(const char *text, core_weather_provider_t *out);`
  - `enum`/helper condition mapping for WMO code and Tencent description.
  - `esp_err_t weather_cache_decode(const uint8_t *json, size_t len, core_weather_cache_t *out);`
  - `esp_err_t weather_cache_encode(const core_weather_cache_t *cache, uint8_t *out, size_t cap, size_t *out_len);`
  - `esp_err_t weather_cache_validate(const uint8_t *data, size_t len, void *ctx);`
  - `weather_provider_fetch` 的 `location_name`（Task 3）：`settings->location_name` 非空用配置值；为空且腾讯成功时用反查 city；否则空串；缓存 location.name 使用同一值。
  - `core_weather_cache_t` 字段与 05 §6 一一对应（`provider`、`location` lat/lon/name、`fetched_at`、`observed_at`、`valid_until`、`condition`、`provider_condition_code`、温度/高低温/湿度/风速/风向、`has_*` 可选标记）。

- [x] **Step 1: 写失败测试**（`tests/host/weather_fixtures.h` 用合成/脱敏 JSON）
  ```c
  weather_observation_t obs = {0};
  TEST_ASSERT(weather_parse_open_meteo((const uint8_t *)WEATHER_OPEN_METEO_OK,
                                       strlen(WEATHER_OPEN_METEO_OK), &obs) == ESP_OK);
  TEST_ASSERT(obs.condition == CORE_WEATHER_COND_OVERCAST);
  TEST_ASSERT(obs.provider_condition_code == 3);
  TEST_ASSERT(obs.temperature_c == 7.2f && obs.temp_min_c == 3.7f
              && obs.temp_max_c == 12.2f);
  TEST_ASSERT(obs.humidity_pct == 83 && obs.wind_direction_deg == 336);
  TEST_ASSERT(obs.observed_at == EPOCH_2026_12_31_18_15_LOCAL);

  TEST_ASSERT(weather_parse_tencent((const uint8_t *)WEATHER_TENCENT_OK,
                                    strlen(WEATHER_TENCENT_OK), &obs) == ESP_OK);
  TEST_ASSERT(obs.condition == CORE_WEATHER_COND_OVERCAST);
  TEST_ASSERT(obs.provider_condition_code == 2);
  TEST_ASSERT(obs.temperature_c == 7.0f && obs.temp_min_c == 6.0f
              && obs.temp_max_c == 12.0f);
  TEST_ASSERT(obs.humidity_pct == 75 && obs.wind_speed_kmh == 24.0f
              && obs.wind_direction_deg == 180);
  ```
  另断言：
  - 缺 `current`/`temperature_2m`/`weather_code`/`observe.degree`/`forecast_24h["0"]` → 非 OK；非法 JSON/非对象/数值超范围 → 非 OK；未知 WMO/中文描述→`UNKNOWN`、`provider_condition_code=-1`；缺失可选高低温→`isnan`、缺失风向→`0xFFFF`、缺失湿度→0。
  - 描述映射至少覆盖：晴→CLEAR、多云/少云/晴间多云→PARTLY_CLOUDY、阴→OVERCAST、阵雨→SHOWER、小雨/中雨/大雨/暴雨→RAIN、雨夹雪/冻雨→SLEET、小雪/中雪/大雪→SNOW、雾/浓雾→FOG、霾/扬沙→HAZE、雷阵雨/冰雹→THUNDERSTORM、大风→WINDY、未知→UNKNOWN；WMO 0/1/2/3/45/48/51-57/61-67/71-77/80-86/95-99 映射断言。
  - `weather_parse_geocode`：`principalSubdivision`+`city`、`city` 缺失回退 `locality`、province 缺失回退 `city`、两者缺失失败。
  - 缓存 codec 往返：provider/condition/位置/所有可选字段；未知可选字段省略；`provider_condition_code` -1；拒绝 NaN/Inf/空 JSON/错误 format/高版本/缺必需字段/非法 condition/超 8 KiB；`weather_cache_validate` 对合法数据 OK、非法数据非 OK；location.name 超过 63 字节拒绝；64 字节 UTF-8 位置名安全截断到 63 字节（测试用多字节边界）。
- [x] **Step 2: 运行 RED**
  Run: `cmake -S tests/host -B build/host && cmake --build build/host`
  Expected: 缺 `test_core_weather_parse`/源文件或符号。
- [x] **Step 3: 实现模型/解析/缓存**
  cJSON 只出现在 `weather_parse.c`/`weather_cache.c` 私有实现；使用 `cJSON_ParseWithLengthOpts` + 严格类型/有限数/字段范围；编码使用 cJSON 输出后检查长度 ≤8192；未知可选字段不输出。`weather_parse.c` 不依赖 FreeRTOS/LVGL/网络。
- [x] **Step 4: 运行 GREEN**
  Expected: CTest **27/27**；目标（后续 Task 6 再加 target 源）暂不构建。
- [x] **Step 5: 提交**
  `git commit -m "feat: add weather model parsing and cache codec"`

### Task 3: 提供方适配器（Open-Meteo、腾讯/BigDataCloud、auto 回退）

**Files:**
- Create: `components/core_weather/private_include/nomi/weather_provider.h`
- Create: `components/core_weather/src/weather_provider.c`
- Create: `tests/host/test_core_weather_provider.c`
- Modify: `tests/host/CMakeLists.txt`
- Modify: `components/core_weather/CMakeLists.txt`（加入源文件）

**Interfaces:**
- `typedef esp_err_t (*weather_http_get_fn_t)(void *ctx, core_net_http_get_t *io);`（定义于 `weather_internal.h`，供 provider/service 共用）
- `typedef struct { core_weather_provider_t provider; weather_observation_t observation; char location_name[64]; } weather_provider_result_t;`
- `esp_err_t weather_provider_fetch(weather_provider_setting_t requested, const core_weather_settings_t *settings, weather_http_get_fn_t http_get, void *http_ctx, uint8_t *response_buf, size_t response_cap, weather_provider_result_t *out);`
- 内部 URL builder（`weather_provider_build_open_meteo_url`、`weather_provider_build_geocode_url`、`weather_provider_build_tencent_url`）与 percent-encode helper；provider 结果填充 `provider`/`location_name` 由调用方/配置决定（腾讯空 location_name 回退反查 city）。

> **实现裁决（4c）**：公共 `core_weather_provider_t` 按 03 §6 只有 `NONE`/`TENCENT`/`OPEN_METEO`，没有 `auto`；内部 `core_weather_settings_t.provider` 使用 `weather_provider_setting_t`（`WEATHER_PROVIDER_AUTO`/`TENCENT`/`OPEN_METEO`），快照/缓存继续使用公共枚举。`weather_provider_fetch` 接收内部 setting 枚举，结果 `provider` 为实际成功来源。

- [x] **Step 1: 写失败测试**
  ```c
  /* fake http 记录 io->url/accept/timeout_ms 并按顺序返回 fixture */
  TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_OPEN_METEO,
              &settings, fake_http, &fake, response, sizeof response,
              &result) == ESP_OK);
  TEST_ASSERT(result.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
  TEST_ASSERT(strstr(fake.last_url, "latitude=31.2304&longitude=121.4737") != NULL);
  TEST_ASSERT(fake.last_timeout_ms == 8000);
  TEST_ASSERT(strcmp(fake.last_accept, "application/json") == 0);

  TEST_ASSERT(weather_provider_fetch(WEATHER_PROVIDER_AUTO,
              &settings, fake_http, &fake, response, sizeof response,
              &result) == ESP_OK);
  TEST_ASSERT(fake.http_calls == 2); /* BigDataCloud + Tencent */
  TEST_ASSERT(strstr(fake.urls[1], "province=%E6%B5%8B%E8%AF%95%E7%9C%81") != NULL);
  TEST_ASSERT(strstr(fake.urls[1], "weather_type=observe%7Cforecast_24h") != NULL);
  ```
  另断言：Open-Meteo URL 精确字段/顺序；经纬度负值/4 位小数；腾讯 URL percent-encoding（中文、空格）、URL 超过 512→错误；非 200、`ESP_ERR_NOMI_TIMEOUT`、响应超 cap、畸形 JSON 映射错误；auto 下腾讯 geocode/腾讯请求失败→继续 Open-Meteo 并返回 Open-Meteo 结果；强制 `WEATHER_PROVIDER_TENCENT` 不调用 Open-Meteo；强制 `WEATHER_PROVIDER_OPEN_METEO` 不调用腾讯；两者失败返回最后 Open-Meteo 错误；非法 provider→`ESP_ERR_NOMI_UNSUPPORTED`；无自定义请求头（只设置 Accept）。
- [x] **Step 2: RED**
  Expected: 缺 `weather_provider` 目标/符号。
- [x] **Step 3: 实现**
  固定 URL/编码/缓冲区/超时；HTTP 调用前清零 result；geocode 结果只保留内存；不打印响应；auto 只在腾讯失败（含 geocode）时回退；provider 结果不带 `available/fresh/fetching`。
- [x] **Step 4: GREEN**
  Expected: CTest **28/28**。
- [x] **Step 5: 提交**
  `git commit -m "feat: add weather provider adapters"`

### Task 4: 天气服务状态机、刷新/退避、缓存、快照

**Files:**
- Create: `components/core_weather/src/weather_service.c`（或拆 `weather_state.c`，但保持单职责）
- Modify: `components/core_weather/private_include/nomi/weather_internal.h`
- Create: `tests/host/include/fake_weather_port.h`
- Create: `tests/host/fake_weather_port.c`
- Create: `tests/host/test_core_weather_service.c`
- Modify: `tests/host/CMakeLists.txt`
- Modify: `components/core_weather/CMakeLists.txt`

**Interfaces:**
- `core_weather_settings_t` 定义于 `weather_internal.h`（字段见 Scope §3）。
- `core_weather_port_t` 字段：
  `ctx`、`lock`/`unlock`、`now_ms`、`time_valid`、`now_epoch`、`network_ready`、`http_get`、`cache_load(ctx, buf, cap, out_len)`、`cache_write(ctx, data, len)`、`is_ui_task`、`scope_post`、`scope_cleanup_add`、`scope_cleanup_remove`、`scope_cancel`。
- 服务内部 API：
  `core_weather_service_init(const core_weather_port_t *port)`、`core_weather_service_shutdown()`、`core_weather_service_start()`、`esp_err_t core_weather_service_step()`、`core_weather_service_apply_settings(const core_weather_settings_t *settings)`、`core_weather_service_get_settings(core_weather_settings_t *out)`（内部测试/诊断）；公共 API 委托给服务。
- 公共 `core_weather_get_snapshot/request_refresh` 在本任务实现；`subscribe/unsubscribe` 在 Task 5 实现但服务结构预留节点列表/投递钩子。

- [x] **Step 1: 写失败测试**（`fake_weather_port_t` 可设 settings/cache/http/network/time/epoch/now_ms，并提供 `fake_weather_scope_process`/`fake_weather_scope_destroy`/`fake_weather_scope_cancel` 模拟 scope 队列与清理）
  ```c
  TEST_ASSERT(core_weather_service_init(NULL) == ESP_ERR_NOMI_VALIDATION);
  TEST_ASSERT(core_weather_get_snapshot(&snap) == ESP_ERR_NOMI_NOT_READY);
  /* 初始化、apply 默认设置、无缓存、无网络 */
  TEST_ASSERT(core_weather_get_snapshot(&snap) == ESP_OK);
  TEST_ASSERT(!snap.available && !snap.fresh && snap.last_error
              == CORE_WEATHER_ERROR_WAITING_NETWORK);
  /* 网络/时间就绪后 step 抓取 fixture，成功 */
  TEST_ASSERT(core_weather_service_step() == ESP_OK);
  TEST_ASSERT(core_weather_get_snapshot(&snap) == ESP_OK);
  TEST_ASSERT(snap.available && snap.fresh && snap.provider == CORE_WEATHER_PROVIDER_OPEN_METEO);
  TEST_ASSERT(snap.temperature_c == 7.2f
              && strcmp(snap.location_name, "测试市") == 0);
  TEST_ASSERT(fake.cache_written && fake.cache_len <= 8192);
  ```
  另断言：
  - `enabled=false`/`has_location=false`/`network_ready=false`/`time_valid=false` 对应不请求与 `LOCATION_UNSET`/`WAITING_NETWORK`/`WAITING_TIME`；无缓存时 `available=false`；`fresh` 在 `time_valid=false` 强制 false。
  - 缓存加载：有效且位置匹配→available/fresh/fields；`now>=valid_until`→fresh=false；位置差 `>1e-6`→丢弃；损坏/高版本/缺失→丢弃且继续启动；provider 不同但位置匹配→加载。
  - 成功：`fetched_at`、`observed_at`、`valid_until=fetched_at+refresh_minutes*60`、缓存写入；失败（provider timeout/parse/non-200）保留最后数据且 `last_error` 正确、不写缓存；退避序列 1/5/15/15 分钟封顶，成功重置。
  - 手动刷新：到期前触发一次；抓取中再调用不产生第二个请求；条件不满足不请求。
  - 配置变化：位置变化清空旧数据并立即安排；provider/refresh 变化安排刷新；抓取中 apply_settings 后旧响应被丢弃、不写缓存，随后按新设置重试；`request_refresh` 不持锁调用 HTTP。
- [x] **Step 2: RED**
- [x] **Step 3: 实现状态机/端口**
  锁只保护内存；HTTP/缓存/scope 在锁外；用 generation 丢弃旧结果；`get_snapshot` 按当前时间计算 fresh；`fetching` 正确；参数/未初始化错误码。
- [x] **Step 4: GREEN**
  Expected: CTest **29/29**。
- [x] **Step 5: 提交**
  `git commit -m "feat: add weather service state machine"`

### Task 5: 配置绑定、订阅/scope 生命周期与 app_sdk 天气 wrapper

**Files:**
- Modify: `components/core_ui/private_include/nomi/ui_internal.h`
- Modify: `components/core_ui/src/ui_scope.c`
- Modify: `tests/host/test_core_ui_scope.c`
- Create: `components/core_weather/private_include/nomi/weather_config.h`
- Create: `components/core_weather/src/weather_config.c`
- Modify: `components/core_weather/src/weather_service.c` + `nomi/weather_internal.h`（订阅/回调）
- Create: `tests/host/test_core_weather_config.c`
- Modify: `tests/host/test_core_weather_service.c`（订阅/取消/scope 清理）
- Modify: `tests/host/test_app_sdk.c`
- Modify: `components/app_sdk/include/app_sdk.h`、`components/app_sdk/src/app_sdk.c`、`components/app_sdk/CMakeLists.txt`
- Modify: `tests/host/CMakeLists.txt`、`components/core_weather/CMakeLists.txt`

**Interfaces:**
- `core_ui` 内部：`typedef void (*core_ui_scope_cleanup_fn_t)(void *arg);`；`core_ui_scope_add_cleanup(scope, fn, arg)`、`core_ui_scope_remove_cleanup(scope, fn, arg)`、`core_ui_scope_cancel(scope, cb, arg)`；cleanup 上限 `CORE_UI_SCOPE_CLEANUP_MAX 8`；仅 UI 任务调用 add/remove/cancel（无效任务返回 `NOT_READY`）；destroy 在移除 scope/清空队列后锁外调用 cleanup。
- `core_weather_config_bind()`/`core_weather_config_unbind()`：加载全部天气核心设置（缺失/非法可选坐标为未设置；provider/refresh 默认回退），注册 `core_config` listener；`app_id != NULL` 忽略；listener 只调用 `core_weather_service_apply_settings`，不阻塞/不访问 UI。
- 公共 `core_weather_subscribe(scope, cb, user_ctx, sub)`/`core_weather_unsubscribe(sub)`：
  - 订阅校验 `scope/cb/sub`、UI 任务、`sub` 未激活；成功返回后初始快照最终可达；sub 由调用方提供；scope cleanup 自动取消；回调在 UI 任务、合并/丢弃中间快照；unsubscribe 后无新回调；队列取消避免已释放 sub 的 UAF。
  - 服务节点/令牌与公开 `{node,token}` 句柄如实现在 Scope §2；订阅数上限（计划 8）满返回 `ESP_ERR_NOMI_QUEUE_FULL`。
- `app_sdk.h` 包含 `nomi/weather.h`；`app_weather_subscribe(ctx, cb, user_ctx, sub)` 委托 `core_weather_subscribe(ctx->scope, ...)`（ctx/scope 空→VALIDATION）；`app_weather_unsubscribe(sub)` 委托。
- `core_weather` CMake `REQUIRES core_common core_config core_net core_time core_storage core_ui`；`PRIV_REQUIRES cjson`；`target_include_directories PRIVATE` 加入 core_config/core_storage/core_ui 的 `private_include`（不进入公共 include）；`app_sdk` CMake 加 `core_weather`。

- [x] **Step 1: 写失败测试**
  ```c
  /* core_ui_scope */
  TEST_ASSERT(core_ui_scope_add_cleanup(scope, cleanup, &arg) == ESP_OK);
  core_ui_scope_destroy(scope);
  TEST_ASSERT(arg.calls == 1);
  /* weather service（fake scope） */
  TEST_ASSERT(core_weather_subscribe(scope, cb, &arg, &sub) == ESP_OK);
  TEST_ASSERT(core_weather_unsubscribe(&sub) == ESP_OK);
  fake_weather_scope_process(&fake); TEST_ASSERT(cb_calls == 0); /* 取消后无回调 */
  /* scope destroy 自动取消 */
  TEST_ASSERT(core_weather_subscribe(scope2, cb, &arg, &sub2) == ESP_OK);
  fake_weather_scope_destroy(&fake, scope2);
  fake_weather_scope_process(&fake); TEST_ASSERT(cb_calls == 0);
  /* parent cleanup / queue cancel / 上限 / 并发回调 coalescing */
  ```
  - `test_core_weather_config`：实际 `core_config` + fake NVS/服务 fake，bind 后 get_settings 与默认/已保存值一致；patch `weather_enabled/provider/latitude/longitude/location_name/refresh_minutes` 后 settings 更新；位置变化清空可用数据并安排刷新；app_id 非空 listener 不触发；unbind 后不再应用。
  - `test_app_sdk`：无效 ctx/weather subscription 返回 VALIDATION；有效 ctx 的 `app_weather_subscribe` 经真实 service 成功、scope 处理回调、unsubscribe。
  - 断言 `core_weather_get_snapshot`/`request_refresh` 不持锁调用 HTTP；订阅回调不在 service 锁内；unsubscribe 返回后队列中无该订阅回调；scope cleanup 仅调用一次。
- [x] **Step 2: RED**
- [x] **Step 3: 实现 scope cleanup/cancel、配置绑定、订阅、app_sdk wrapper**
  遵守锁顺序；订阅节点不得在 unsubscribe 返回后仍引用调用方 storage；scope cleanup 在 destroy 后释放服务节点；`core_ui_scope_cancel` 移除匹配队列项；清理/取消顺序通过 ASan 测试。
- [x] **Step 4: GREEN**
  Expected: CTest **30/30**；`test_core_ui_scope`/`test_app_sdk` 扩展用例通过。
- [x] **Step 5: 提交**
  `git commit -m "feat: wire weather config subscriptions and sdk"`

### Task 6: 目标天气任务、`app_main` 接线与真机验证

**Files:**
- Create: `components/core_weather/private_include/nomi/weather_target.h`
- Create: `components/core_weather/target/weather_task_esp.c`
- Modify: `components/core_weather/CMakeLists.txt`（target 源 + 目标依赖/include）
- Modify: `main/app_main.c`、`main/CMakeLists.txt`
- Modify: `components/app_sdk/CMakeLists.txt`（若 Task 5 未完成）

**Interfaces:**
- `core_weather_target_start(void)`：构造端口、`core_weather_service_init`、`core_weather_config_bind`、`core_weather_service_start`、创建 `weather` 任务（8192/3/0，TWDT）；返回错误不崩溃，app_main 只记录 warning。
- 目标端口：`now_ms=esp_timer_get_time()/1000`；`time_valid`/`now_epoch` 从 `core_time_get_status` + `time(NULL)`（仅 time_valid 时取 epoch）；`network_ready` 从 `core_net_get_status` GOT_IP+ip_ready；HTTP=`core_net_http_get`；缓存=`core_storage_weather_cache_load/write`；scope=`core_ui_scope_*`（含内部 cleanup/cancel）；锁用独立 critical section/portMUX；缓存/响应缓冲 8192 字节在堆/静态，不在 8 KiB 任务栈。
- `main/app_main.c` 在 `core_net_target_start` 之后、`core_ui_start` 之前调用 `core_weather_target_start()`；`main/CMakeLists.txt` 加 `core_weather` 与私有 include。

- [x] **Step 1: 实现目标任务/接线**
- [x] **Step 2: 主机回归与目标构建**
  Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`（30/30）；目标 `idf.py -B build/target build` 无 warning/error；记录镜像/DIRAM/堆/PSRAM/stack/flushes。
- [x] **Step 3: 真机验证（不擦除 NVS/data；本地测试 WiFi 凭据不打印/不提交）**
  使用临时未提交自测（只使用公开测试坐标 `31.2304,121.4737`）：
  1. 启动/重启：`core_weather` 启动/无 panic/WDT；`weather` 任务栈高水位；`smoke`/App Shell 正常。
  2. 条件等待：无网络/无时间状态不请求；有本地 WiFi + SNTP 后触发。
  3. Open-Meteo 成功：临时 patch provider=`open_meteo` + 测试坐标，`request_refresh`，`get_snapshot` 记录 `available/fresh/provider/condition/temperature/humidity/wind`，不打印完整响应/位置隐私。
  4. 腾讯成功：patch provider=`tencent`，等待 BigDataCloud+`wis.qq.com` 解析成功，记录归一化字段与 `provider_condition_code`；不打印完整响应。
  5. 缓存/重启：确认 `/data/weather/cache.json` 写入（记录长度/来源即可），重启后缓存加载/available/fresh；缓存内容不提交。
  6. 若验证失败（TLS/证书/第三方接口变化/无 WiFi），记录具体日志并如实标未验，不修改计划成功结论；不得擦除 NVS/data。
  7. 完成后删除临时自测入口并刷回干净固件（记录新固件哈希）、复验启动/重启；凭据/临时位置/响应正文不入库。
- [x] **Step 4: 记录目标/设备证据与资源；提交**
  `git commit -m "feat: start weather target task"`（如代码在 Task 5/6 合并按实际）。

### Task 7: 规范/文档/追溯同步

**Files:**
- Modify: `docs/design/03-Core服务接口规范.md` §6（实现状态/提供方细节/缓存/刷新/订阅/限制；更正 `core_weather_sub_t` 句柄存储说明）
- Modify: `docs/design/01-系统架构与线程模型.md` §3.2/§4.1/§5.1/§9（core_weather 目标源/依赖、cjson 仅私有、天气前移启动、任务/资源实测）
- Modify: `docs/design/02-App框架与SDK规范.md` §2/§3.1/§9.6（app_sdk weather.h/app_weather_*、4c 状态）
- Modify: `docs/design/05-数据与存储格式规范.md` §6（缓存实现/验证口径）
- Modify: `docs/design/07-测试与验收规范.md` §3/§4/§5/§8/§9（T-UNIT-WEATHER-01/T-INT-WEATHER-01 状态、4c 证据、计数 30/30、fixture 待冻结项更新）
- Modify: `docs/design/traceability/framework.csv`、`docs/design/traceability/README.md`
- Modify: `docs/design/README.md`（资源/状态行）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`
- Modify: 本计划 Execution Results/Review 状态；如需更正 4a/4b 指向天气/启动顺序的旧句，记录变更

- [x] **Step 1: 更新文档/追溯**
  必须写清：提供方端点/字段/fixture 冻结、BigDataCloud 依赖、无密钥/无自定义头、缓存 8 KiB/位置容差、天气任务 8192/3/0、app_main 启动顺序调整、`T-UNIT-WEATHER-01` implemented、`T-INT-WEATHER-01` 按真机覆盖 partial/implemented、未验证项（Today/控制面/失败注入/时间无效/断网等）、测试计数 30/30、目标镜像/DIRAM/设备日志/资源。
- [x] **Step 2: 门禁与提交**
  `python3 scripts/checks/check_links.py --repo-root .`、`check_traceability.py`、`python3 scripts/checks/run_all.py --base a4e6ffd --head HEAD`；`git commit -m "docs: record core weather implementation and verification"`。

### Task 8: 全量验证、fresh 评审、合并与 CI

**Files:** 无新增；按评审修复修改相关文件。

- [x] **Step 1: 分支最终验证**
  Host CTest **30/30**、ASan/UBSan **30/30**、Python 45、`run_all.py` 5/5；目标构建无 warning/error；`git diff --check`；扫描凭据/临时自测/构建产物/真实位置不入库；记录设备最终固件/日志/资源。
- [x] **Step 2: Fresh whole-branch review**
  审查范围 `a4e6ffd..HEAD`，重点：provider 回退/字段/fixture、缓存/位置匹配、刷新状态机/退避/generation、订阅/scope 生命周期/UAF/锁顺序、目标任务/TWDT/启动顺序/边界、文档是否夸大真机/失败覆盖。Critical/Important 修复并回归；review 结论写入计划。
- [x] **Step 3: 合并/推送/CI/收尾**
  `git merge --ff-only` 到 `main`；`main` 复跑主机/ASan/Python/门禁/目标构建；推送；轮询 `design-guards`（成功）与 `host-tests`（已知 `Build host tests` 失败按用户指示不调查）；更新账本、`todo_write` 与最终报告。

---

## Execution Results（2026-12-31）

- **提交**：Task 1–6 代码提交为 `1a65e6d`（缓存 helper）、`9ee8f01`（模型/解析/缓存 codec）、`2b9d0f5`（提供方）、`d481d0c`（服务状态机）、`5643888`（配置/订阅/SDK）、`9c36e1b`（目标天气任务）；真机 TWDT 校准 `c9fdccc`；天气栈/内存统计日志 `bc99b11`；评审修复 `4e1b578`（订阅/生命周期/解析加固与回归）。基线 `7d9734c`，工作分支 `core-weather`。
- **主机与门禁**：CTest **30/30**（新增 `test_core_weather_parse` 6 个、`test_core_weather_provider` 4 个、`test_core_weather_service` 16 个、`test_core_weather_config` 3 个；`test_core_ui_scope` 9 个、`test_app_sdk` 7 个）；ASan/UBSan **30/30**（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）；Python **45**；`check_links.py`/`check_traceability.py` 通过；`run_all.py --base a4e6ffd --head HEAD` 在 Task 7 提交后复跑并在 Task 8 最终复跑；`git diff --check`（排除 vendored cJSON）无输出。评审修复后的测试计数与 ASan 结果以该修复提交后的复跑为准。
- **目标构建**：`idf.py -B build/target build` 成功且无 warning/error；最终干净代码镜像 **1,789,920 字节 / 0x1b4fe0**，factory 余量 **0x44b020 / 约 72%**，DIRAM **260,913/341,760（76.34%）**；`sdkconfig.defaults` 设置 `CONFIG_ESP_TASK_WDT_TIMEOUT_S=15`，未启用 `CONFIG_ESP_TASK_WDT_PANIC`。
- **真机（ESP32-S3，`/dev/cu.usbmodem1101`，未擦除 NVS/data）**：评审修复后临时未提交自测（不含 WiFi 凭据；只使用公开测试坐标 `31.2304,121.4737`，日志 `/tmp/nomi-4c-review-dev-bootB2.log`/`-cache.log`）验证真实 Open-Meteo（`available=1 fresh=1 provider=2 temp=6.6 min=3.7 max=12.2 hum=82 wind=17.5 dir=332 err=0`）与腾讯（BigDataCloud+`wis.qq.com`，`available=1 fresh=1 provider=1 temp=7.0 min=6.0 max=12.0 hum=74 wind=16.0 dir=0 err=0`）；缓存重启 `cache_reboot_verified=1`（provider=1 腾讯），临时测试配置恢复默认（`after_reset available=0`）；最终干净固件 `4e1b578` 启动/重启 `nomi.weather: started`、默认配置 generation=16 不请求、`SNTP sync ok`、无 panic/WDT/错误（`/tmp/nomi-4c-final-clean-boot1.log`/`-boot2.log`）。该次上电的一次 SNTP 首次超时后重试成功；最终干净启动/重启均为 SNTP sync ok。自测源文件与 `main` 接线已删除，NVS/data 保留。
- **TWDT 裁决与证据**：首次 5 s TWDT 在 Open-Meteo HTTPS/证书包校验约 8.6 s 时触发 `weather` 任务日志（当时仅日志/回溯，未 panic）；按 ARC-29 Phase 0 校准全局超时为 **15 s**，保持订阅并在 HTTP、缓存 load/write 前后和主循环前后喂狗；修复后全量复验无 WDT/panic/错误。此校准同时影响 UI/未来任务，已在 01 ARC-29/ARC-30 与 07 §4 记录。
- **资源**：`weather` 任务栈高水位真实抓取后剩余 **2628 字节/8192**（默认不抓取 6944–6952）；`ui` 1124–1212；默认 `heap_free≈6300744–6300824`、`psram_free≈6241472`，抓取期间 `heap_free≈6295316`、`psram_free≈6240976`；`flushes=1`。日志保存在本机 `/tmp`（`/tmp/nomi-4c-final-clean-boot1.log`/`-boot2.log`、`/tmp/nomi-4c-review-dev-bootB2.log`/`-cache.log`、`/tmp/nomi-4c-review-dev-bootA.log`），不提交仓库。
- **实现裁决/偏差**：内部 `weather_provider_setting_t`（AUTO/TENCENT/OPEN_METEO）与公共 `core_weather_provider_t`（NONE/TENCENT/OPEN_METEO）分离；增加 `weather stats stack_hwm/heap_free/psram_free` 周期日志；缓存读取/写入使用独立 8 KiB verify 缓冲；`weather_units` 未实现；panic 行为未改。上述已在 03 §6.2/01/05/07 同步。
- **未验证/限制**：auto 的真实腾讯失败回退、强制 provider 失败、TLS 证书/时间无效拒绝、错误密码、断网/AP 不可达、手动刷新合并、定时刷新/1-5-15 分钟退避与 stale/error 展示、长跑/写入中物理断电、Today UI、控制面、`core_log`、启动器/系统页面与动作线程均未覆盖；`T-INT-WEATHER-01` 保持 `planned`/部分，不能作为 Phase 1 完成证据。
- **Review（2026-12-31）**：首次 fresh whole-branch reviewer 结论 **With fixes，0 Critical / 5 Important / 8 Minor**。Important：订阅最新快照与队列满重试、回调 `fresh`、scope/退订后写已释放调用方存储、unsubscribe 的 UI 校验与 scope 错误传播、JSON 嵌套深度（8 KiB 栈）。均以先失败测试后修复处理并提交 `4e1b578`；新增 `test_core_weather_service` 的 coalescing/queue-full/非 UI 退订/scope 错误/释放后清理、`test_core_weather_config` UTF-8 截断等回归；Minor 处理见 03 §6.2/07 §4；复核指出的 API-27 句柄清零/自动清理不写回文句已修正。**复核结论：Ready to merge，0 Critical / 0 Important**；剩余仅非阻塞 Minor（daily null/去重发布/深度扫描字符串跳过等额外断言、真实 core_ui 错误分支不可达、历史章节旧措辞）与流程项。评审人指出工作树临时自测不得提交，已在最终干净构建前删除；工作树已清理。
- **合并与 CI（2026-12-31）**：`core-weather` 以 ff-only 合并到 `main`（`7d9734c..6e658bf`）并推送；`main` 上复跑主机 CTest **30/30**、ASan/UBSan **30/30**、Python **45**、`run_all.py --base a4e6ffd --head HEAD` **5/5**、目标构建无 warning/error（镜像 1,789,920 字节/`0x1b4fe0`、DIRAM 260,913/341,760）；`design-guards` run `52955557300` **success**；`host-tests` run `52955557289` 已知 `Build host tests` 失败，按用户指示未调查；未把 `host-tests` 失败写成通过。

---

## Verification Notes

- 4c 不以“能联网”替代“缓存/位置/状态正确”；weather 不能用 `weather_location_name` 作为腾讯请求省市名；provider URL/字段/证书依赖必须在 fixture/真机验证中记录。
- 真实 WiFi/腾讯/Open-Meteo 验证依赖用户本地测试 WiFi 与公开测试坐标；不提交/打印密码、真实位置、完整响应或位置隐私。若第三方接口变更/TLS/网络失败，保留证据并如实降级。
- 目标 `weather` 任务与订阅/scope 竞态必须用 host ASan + 目标启动/重启验证；不得把 fixture、host 或 mock 结果写成真实设备通过。
- 完成声明前实际运行全部命令并读取输出；评审/CI 结果以本轮证据为准。
