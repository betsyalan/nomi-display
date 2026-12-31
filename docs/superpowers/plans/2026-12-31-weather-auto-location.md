# 天气 IP 自动定位 Implementation Plan

> 评审/执行状态：**已获用户确认（2026-12-31）**；已按 `executing-plans` 在独立 worktree 本地内联执行并逐步 TDD，完成实现、真机部分验证、fresh whole-branch review 与 ff-only 合并 `main`（2026-12-31）。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让设备在未配置天气位置时，通过已连接 Wi‑Fi 的公网出口 IP 自动解析城市级位置并显示天气、湿度、风速等信息；手动配置的经纬度仍可覆盖自动定位。

**Architecture:** 在 `core_weather` 内增加公网 IP 定位解析与 HTTPS 请求（复用 `core_net_http_get`、现有 8 KiB 响应缓冲和失败退避），由天气任务在联网且时间有效后解析位置；定位结果通过现有天气缓存 `auto_location` 可选标记跨重启保留，用于离线显示与同位置缓存复用。新增核心配置 `weather_location_mode`（默认 `auto_ip`），手动经纬度始终优先；Today 只显示 Core 快照及新增定位失败状态，不直接网络请求。

**Tech Stack:** C11、ESP-IDF 6.0.2、cJSON、`core_net` HTTPS、`core_config`、`core_weather`、LVGL 私有字体、CMake/CTest、ASan/UBSan、Python 字体资产测试、ESP32-S3。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §5.2/§6.1/§6.2、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md) §6、[07-测试与验收规范](../../design/07-测试与验收规范.md)、[Today 功能设计](../../apps/today/功能设计.md) §3.3、本计划 Scope and Decisions。

## Scope and Decisions（已确认 2026-12-31）

| 事项 | 计划决定 |
| --- | --- |
| 定位方式 | 只使用公网 IP 定位（设备联网后的出口 IP），不实现 GPS/GNSS、不扫描周边 Wi‑Fi；精度为城市级。 |
| 定位接口 | 冻结 `https://ipwho.is/?lang=zh-CN`；`Accept: application/json`、`timeout_ms=8000`、响应上限 **2048 字节**；不发送/保存 API Key、Cookie、设备标识、MAC 或位置历史。 |
| 使用字段 | `success` 必须为 `true`；`latitude`/`longitude` 为有限数且范围合法；显示名依次取非空 `city` → `region` → `country`；显示名 UTF-8 安全截断至 63 字节。忽略其他字段，不记录原始响应/公网 IP。 |
| 配置字段 | 新增核心配置 `weather_location_mode`：enum，默认 `auto_ip`，选项 `auto_ip` / `manual`；`auto_ip` 下有效手动经纬度仍优先（手动覆盖），未设置手动坐标时使用 IP 自动定位；`manual` 下只用手动坐标，缺少坐标返回 `LOCATION_UNSET`，不发起 IP 定位。 |
| 核心 schema | `CORE_CONFIG_CORE_SCHEMA_VERSION` 从 1 升到 **2**；旧 schema 1 核心配置加载时缺失字段取默认 `auto_ip`，已有手动坐标仍优先；下一次成功 patch 写入 schema 2。 |
| 自动定位时机 | 自动定位仅在 `auto_ip` 且没有有效手动坐标时进行；需要 `weather_enabled=true`、网络就绪（`GOT_IP && ip_ready`）且系统时间有效（TLS 需要）。服务启动/缓存加载后标记待检查；网络从未就绪恢复或在同一网络会话内重新就绪时重新检查；同一网络会话成功后不周期重复请求，避免频繁向第三方发送公网 IP。 |
| 失败语义 | 定位请求失败且没有上次自动位置：`last_error=LOCATION_FAILED`，沿用 1/5/15 分钟退避；有上次自动位置（缓存或上次成功）时保留并继续使用它刷新天气，不新增可见错误。网络/时间未就绪仍按现有 `WAITING_NETWORK`/`WAITING_TIME` 优先；`LOCATION_UNSET` 只用于 `manual` 模式缺坐标。 |
| 缓存 | 复用 `/data/weather/cache.json`（不新增文件）：可选根字段 `"auto_location": true`；手动坐标缓存省略该字段（旧缓存缺失视为 `false`）。自动模式启动仅加载 `auto_location=true` 的缓存；`auto_ip` 无手动坐标且缓存为自动位置时，用于离线显示，随后在联网/时间有效时重新解析并校验坐标；手动缓存不被当作自动位置显示。 |
| 新公共错误 | `core_weather_error_t` 末尾追加 `CORE_WEATHER_ERROR_LOCATION_FAILED`（保持既有数值）；Today 未配置/定位失败显示 `定位失败` / `Location unavailable`，并补充对应字形。 |
| Today | 不新增定位逻辑/配置页面/网络访问；只读取 `core_weather` 快照。定位失败显示 `定位失败` / `Location unavailable`；有缓存数据且定位刷新失败按 Core 的保留策略显示数据。 |
| 不做 | 不实现 WiFi BSSID 扫描定位、不引入 GPS 硬件驱动、不增加第三方 API Key/账号配置、不改变 Today 配置 schema（仍 3 字段）、不改共享字体、不增加任务或线程。 |
| 隐私 | 公网 IP 会发送给 `ipwho.is`；只在启用天气且需要自动定位时发送。日志/缓存只保留归一化坐标和显示名，不保存/打印原始 IP、完整响应正文或查询 URL 列表。 |
| 已知限制 | IP 定位可能受运营商出口、NAT、VPN/代理影响而落到邻近城市；无 GPS 精度；`ipwho.is` 免费层限额和条款需在执行前复核；定位结果在城市/区级变化时才更新；Today 的 418 个常用位置名字形之外的字符仍按现有策略省略位置名（不影响天气数值）。 |

## Global Constraints

- 不改 `app_sdk`/Today 边界：APP 不直接调用 `core_net`，Today 不读配置文件/缓存文件；定位属于 `core_weather`。
- 只用现有 `core_weather` 响应缓冲（8192 字节）和 `core_net_http_get`；IP 定位响应上限 2048 字节，绝不超过缓存/响应上限。
- 手动坐标成对校验继续由 `core_config` 执行；不默认猜城市；不把 `LOCATION_UNSET` 当作定位失败。
- 自动定位请求必须受 `weather_enabled`、网络就绪、系统时间有效三重门控；失败使用现有退避，不阻塞 UI/不增加任务。
- 现有公共 `core_weather_snapshot_t` 字段顺序/类型保持不变；只追加公共错误枚举值。内部结构/缓存可新增字段，但旧缓存必须仍可解码。
- 核心配置 schema 版本升为 2；所有现有核心配置测试/资料中表示“当前版本”的字面量同步更新，明确测试旧版本/未来版本的夹具保留其语义。
- 字体资产遵循 Today 既有规则：源 TTF 不提交、生成字体 8bpp/不压缩、不运行时缩放；新增字形后由 `scripts/tests/test_today_assets.py` 校验。
- 不提交临时自测源码、凭据、真实位置/IP、完整 IP 定位响应或构建产物；真机测试只使用公开测试坐标进行手动覆盖验证。
- 预期回归：CTest **31/31**、ASan/UBSan **31/31**、Python **46**（测试加入现有目标，不新增 CTest 目标）；目标构建无 warning/error。

## File Structure

- `components/core_config/private_include/nomi/config_internal.h`：核心 schema 版本 2。
- `components/core_config/src/config_core_schema.c`：`weather_location_mode` 字段与选项。
- `components/core_weather/private_include/nomi/weather_location.h`、`src/weather_location.c`：IP 定位 URL、响应解析、HTTPS 请求。
- `components/core_weather/private_include/nomi/weather_cache.h`、`src/weather_cache.c`：可选 `auto_location` 缓存字段。
- `components/core_weather/private_include/nomi/weather_internal.h`：内部 location mode 与定位结果/配置结构扩展。
- `components/core_weather/src/weather_config.c`：读取 `weather_location_mode`。
- `components/core_weather/src/weather_service.c`：自动定位状态机、缓存加载/写回、退避与 effective location。
- `components/core_weather/include/nomi/weather.h`：追加 `CORE_WEATHER_ERROR_LOCATION_FAILED`。
- `components/apps/today/src/today_model.c`、`fonts/today_glyphs.txt`、生成的 `fonts/today_small_*.c`：定位失败状态与字形。
- `tests/host/weather_fixtures.h`、`test_core_weather_parse.c`、`test_core_weather_service.c`、`test_core_weather_config.c`、`test_core_config_engine.c`、`test_core_config_json.c`、`test_core_time_config.c`、`test_app_shell_lifecycle.c`、`test_today_model.c`：回归与新增测试；`tests/host/CMakeLists.txt` 只在既有 31 个目标内补源文件。
- `docs/design/{03,05,07}`、`docs/apps/today/{README,功能设计,UI设计,验收与测试}`、`docs/design/traceability/{framework.csv,README.md}`、根 `README.md`/`AGENTS.md`/`docs/CONTEXT_HANDOFF.md`、本计划：规范、实现状态与证据。

## Review Focus

- IP 返回 `success=false`、缺字段、非有限/越界坐标、畸形/超限/深嵌套响应、HTTP 429/非 200、TLS/超时：必须失败为可重试状态，不崩溃、不显示假位置、不无限重试；对应测试在 Task 2/3。
- 自动定位与手动覆盖/模式切换：`auto_ip` 有手动坐标时不请求 IP；`manual` 无坐标不请求 IP 且为 `LOCATION_UNSET`；切换模式/清坐标/清名字后不显示旧位置或旧缓存；定位请求在途时配置变化必须丢弃结果；对应测试在 Task 3。
- 自动定位缓存：`auto_location` 标记的跨重启离线显示、同坐标复用、不同坐标失效、旧无标记缓存不得在自动模式当作自动位置、手动缓存不被自动模式复用；对应测试在 Task 3。
- 定位失败与天气状态优先级：无网络/无时间不发起 IP 定位；无缓存定位失败为 `LOCATION_FAILED`；有旧自动位置失败时继续使用旧位置且不冒充新位置；Today 显示对应中英文状态、不改用 `天气未配置`；对应测试在 Task 3/4。
- 隐私与日志：公网 IP、原始响应、查询 URL/位置历史不落盘不出日志；缓存只含坐标/显示名；设备检查只用公开测试坐标做手动覆盖验证；对应测试/审查在 Task 2/3/5。
- 核心配置 schema v1→v2 迁移与旧客户端调用：schema 1 配置可加载并得到默认 `auto_ip`，旧手动坐标仍生效；schema 1 写入被拒绝并返回 `SCHEMA_VERSION`；现有所有核心 patch 调用/期望版本更新；对应测试在 Task 1。
- Today 字形与错误显示：`定位失败`/`Location unavailable` 在字体中存在，`available` 有缓存且定位失败时状态可读、不出现缺字方框；对应测试在 Task 4。

---

### Task 1: 核心配置 schema v2 与 `weather_location_mode`

**Files:**
- Modify: `components/core_config/private_include/nomi/config_internal.h`
- Modify: `components/core_config/src/config_core_schema.c`
- Modify: `tests/host/test_core_config_engine.c`
- Modify: `tests/host/test_core_config_json.c`、`test_core_time_config.c`、`test_app_shell_lifecycle.c`、`test_core_weather_config.c`（只更新表示当前版本的调用/期望；保留显式旧/未来版本测试）
- Test: `tests/host/test_core_config_engine.c`（新增 schema 字段/迁移断言）

**Interfaces:**
- `#define CORE_CONFIG_CORE_SCHEMA_VERSION 2u`
- `core_config_core_schema()` 新增：
  ```c
  {
      .id = "weather_location_mode",
      .type = CORE_CFG_TYPE_ENUM,
      .has_default = true,
      .default_string = "auto_ip",
      .options = location_mode_options, /* auto_ip / manual */
      .option_count = 2,
      .label_zh = "位置来源",
      .label_en = "Location source",
      .help_zh = "自动定位时手动经纬度优先；未设置时使用公网 IP。手动模式只使用手动坐标。",
      .help_en = "Manual coordinates override auto; otherwise locate by public IP. Manual mode uses manual coordinates only.",
  }
  ```

**行为约定：**
- `core_config` 默认值 `weather_location_mode=auto_ip`；schema 1 旧核心配置缺失该字段加载为 `auto_ip`；已有有效手动经纬度继续被 `core_weather` 作为覆盖值使用。
- 当前版本 patch 使用 schema 2；schema 1 patch 返回 `ESP_ERR_NOMI_SCHEMA_VERSION`；不改变 `format`/`format_version` 与其他核心字段。

- [x] **Step 1: 写失败测试**
  在 `tests/host/test_core_config_engine.c` 增加 `test_schema_v2_location_mode`：
  - `core_config_core_schema` 中存在 `weather_location_mode`，类型 ENUM、默认 `auto_ip`、选项恰为 `auto_ip`/`manual`；
  - 配置默认读取 `core_config_get_core_enum("weather_location_mode", buf, &len)` 得到 `auto_ip`；
  - 用当前 schema 版本 patch `manual` 成功，读取为 `manual`，`result.schema_version == 2`；
  - 用版本 1 调用 `core_config_core_patch` 返回 `ESP_ERR_NOMI_SCHEMA_VERSION`；
  - 加载一段 schema 1 核心 blob（含手动 `weather_latitude`/`weather_longitude`）后读取 mode 为 `auto_ip`，坐标仍存在。
  同时更新现有核心配置测试中表示当前 schema 的硬编码 1/期望值，确保兼容旧/未来版本测试仍明确使用其目标版本。

- [x] **Step 2: RED**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: 新 schema/版本断言失败（字段/版本尚不存在）。

- [x] **Step 3: 实现**
  修改 schema 版本常量、增加 `location_mode_options` 与字段；迁移/加载逻辑沿用现有默认值填充，不添加猜测城市逻辑。更新测试中当前核心 schema 的调用/期望。

- [x] **Step 4: GREEN**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: CTest **31/31**；ASan/UBSan **31/31**。

- [x] **Step 5: Commit**
  `git commit -m "feat: add weather location mode to core schema"`

### Task 2: 公网 IP 定位解析与 HTTPS 请求

**Files:**
- Create: `components/core_weather/private_include/nomi/weather_location.h`
- Create: `components/core_weather/src/weather_location.c`
- Modify: `tests/host/weather_fixtures.h`
- Modify: `tests/host/test_core_weather_parse.c`
- Modify: `tests/host/CMakeLists.txt`（在现有 `test_core_weather_parse`/`test_core_weather_service` 目标中加入 `weather_location.c`）

**Interfaces:**
```c
#define CORE_WEATHER_GEOIP_URL "https://ipwho.is/?lang=zh-CN"
#define CORE_WEATHER_GEOIP_RESPONSE_MAX 2048u

typedef struct {
    double latitude;
    double longitude;
    char location_name[CORE_WEATHER_NAME_MAX];
} weather_location_t;

esp_err_t weather_location_parse(const uint8_t *json, size_t len,
                                 weather_location_t *out);
esp_err_t weather_location_fetch(weather_http_get_fn_t http_get, void *http_ctx,
                                 uint8_t *response_buf, size_t response_cap,
                                 weather_location_t *out);
```

**行为约定：**
- `weather_location_fetch` 使用 `core_net_http_get_t`：固定 URL、`accept="application/json"`、`timeout_ms=8000`、`response_cap=min(response_cap, 2048)`；只接受 HTTP 200 且响应长度 1..cap 的响应；任何请求/状态/解析错误返回非 `ESP_OK`，由 service 映射为 `LOCATION_FAILED`。
- `weather_location_parse` 先用 `weather_json_depth_ok(..., 8)`；根对象 `success` 必须为 true；`latitude`/`longitude` 必须是有限数且分别在 `-90..90`/`-180..180`；`city`/`region`/`country` 若存在必须是字符串（缺失/null 视为空）；显示名按 city→region→country 选第一个非空值，UTF-8 安全截断至 63 字节；无有效名称时允许空名，但坐标必须有效。
- 测试夹具加入 `WEATHER_IP_GEOLOCATION_ZH`（`success=true`, `city="深圳"`, `region="广东省"`, `country="中国"`，坐标 22.5455444/114.0682947）、`WEATHER_IP_GEOLOCATION_REGION_ONLY`、`WEATHER_IP_GEOLOCATION_SUCCESS_FALSE`、`WEATHER_IP_GEOLOCATION_BAD_COORDS`。

- [x] **Step 1: 写失败测试**
  在 `tests/host/test_core_weather_parse.c` 增加 `test_weather_location_parse_and_fetch` 并注册到 `main`：
  - 解析中文 fixture：成功、坐标相等、名称为 `深圳`；region-only 名称为 `广东省`；`success=false`/缺坐标/越界/畸形/错误类型均返回 `ESP_ERR_NOMI_VALIDATION`；
  - 用本地 fake `weather_http_get_fn_t` 调用 `weather_location_fetch`，断言捕获的 `url` 为 `CORE_WEATHER_GEOIP_URL`、`accept` 为 `application/json`、`timeout_ms` 为 8000、`response_cap` 不超过 2048；HTTP 非 200/超 cap/空响应失败。

- [x] **Step 2: RED**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: 缺 `weather_location` 符号/测试失败。

- [x] **Step 3: 实现**
  新增头/源文件、fixture 和 CMake 源文件；解析使用 cJSON 与现有深度检查；不打印 URL、IP 或响应正文。

- [x] **Step 4: GREEN**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: CTest **31/31**；ASan/UBSan **31/31**。

- [x] **Step 5: Commit**
  `git commit -m "feat: fetch and parse public IP location"`

### Task 3: 天气服务自动定位、手动覆盖与缓存

**Files:**
- Modify: `components/core_weather/private_include/nomi/weather_internal.h`
- Modify: `components/core_weather/private_include/nomi/weather_cache.h`
- Modify: `components/core_weather/src/weather_cache.c`
- Modify: `components/core_weather/src/weather_config.c`
- Modify: `components/core_weather/src/weather_service.c`
- Modify: `tests/host/test_core_weather_service.c`
- Modify: `tests/host/test_core_weather_config.c`
- Modify: `tests/host/test_core_weather_parse.c`（cache 字段往返）

**Interfaces:**
```c
typedef enum {
    WEATHER_LOCATION_AUTO_IP = 0,
    WEATHER_LOCATION_MANUAL,
} weather_location_mode_t;

/* core_weather_settings_t 增加 */
weather_location_mode_t location_mode;

/* core_weather_cache_t 增加；缓存 JSON 可选根字段 auto_location */
bool auto_location;
```

**行为约定（实现时逐条测试）：**
1. `weather_config.c` 读取 `weather_location_mode`：`manual` → MANUAL，其他/缺失 → AUTO_IP；默认 `location_mode=AUTO_IP`。手动坐标仍由 `has_location`/`latitude`/`longitude` 表示；手动坐标成对存在时始终优先于自动定位，即使 mode 为 `auto_ip`。
2. `auto_ip` 且无有效手动坐标时：`weather_enabled=false` 不定位；网络未就绪 → `WAITING_NETWORK`（并令自动位置待检查）；时间无效 → `WAITING_TIME`；当前状态 `fetching=true,last_error=NONE` 时执行定位请求。`manual` 且无手动坐标 → `LOCATION_UNSET`，不请求 IP。
3. 自动位置状态：启动时为未检查；加载到 `auto_location=true` 缓存时先采用缓存坐标/名称供快照显示，但仍标记待检查；网络就绪/时间有效时重新请求一次。成功后 `checked=true`；同会话不周期重查。定位请求失败：无旧自动位置 → `last_error=LOCATION_FAILED` 并进入现有 1/5/15 分钟退避；有旧自动位置 → 保留旧位置、`checked=true`、继续原来的天气刷新流程，不把旧位置伪装成新结果。
4. 定位成功坐标与上次自动位置不同：清空旧天气快照（保留 fetching 语义）、更新自动位置/名称、重置退避并安排下一次天气抓取；坐标相同只更新名称/检查状态，不清空仍有效的天气缓存。定位请求在途时配置 generation 变化必须丢弃结果。
5. 手动/自动切换：手动坐标/模式改变时清除自动位置检查状态与旧快照（避免旧位置缓存冒充新来源）；`auto_ip` 下手动坐标优先且缓存 `auto_location=false`；`manual` 无坐标状态下不加载自动缓存。`weather_location_name` 只在手动坐标有效时覆盖显示名；自动模式显示名来自定位结果。
6. 缓存：`core_weather_cache_t.auto_location` 为 true 时编码根字段 `"auto_location":true`，false 时省略；解码缺失/旧缓存为 false，若字段存在但非 bool 则拒绝；启动时手动流程仅加载 `auto_location=false` 且坐标匹配的缓存，自动流程无手动坐标时仅加载 `auto_location=true` 的缓存。自动定位成功后写入天气缓存时保存实际自动坐标/名称和 `auto_location=true`；旧缓存不得超过 8 KiB。
7. 现有 `core_weather_settings_t` 手工测试夹具：明确期望 `LOCATION_UNSET` 的测试（如无位置即返回未配置）设置 `location_mode=MANUAL`；有手动坐标的既有测试保持坐标覆盖语义。内部默认 `location_mode` 与配置默认一致为 `AUTO_IP`。

- [x] **Step 1: 写失败测试**
  在 `test_core_weather_service.c` 增加并注册：
  - `test_auto_location_then_weather`：auto_ip/无手动坐标、网络时间就绪；HTTP 索引 0 为 `WEATHER_IP_GEOLOCATION_ZH`、1 为 `WEATHER_OPEN_METEO_OK`；两次 `step()` 后快照可用、位置名为 `深圳`、解码缓存坐标与 `auto_location=true`，`fake.urls[0]==CORE_WEATHER_GEOIP_URL`、`fake.http_calls==2`。
  - `test_auto_location_waits_for_network_and_time`：网络未就绪/时间无效均不发 HTTP，分别为 `WAITING_NETWORK`/`WAITING_TIME`；恢复后发定位请求。
  - `test_manual_location_overrides_auto`：auto_ip + 手动坐标；只发天气请求、不发定位；快照/缓存为手动位置且 `auto_location=false`。
  - `test_manual_mode_requires_location`：manual 无坐标；不发 HTTP、`LOCATION_UNSET`。
  - `test_auto_location_failure_backoff`：无旧位置、定位失败 → `LOCATION_FAILED`；退避内不重试，时间前进后重试；成功后再抓天气。
  - `test_auto_location_failure_keeps_cached_location`：缓存 `auto_location=true`；启动加载缓存后定位请求失败 → 保留缓存位置/天气且继续天气刷新，不显示假新位置。
  - `test_auto_location_cache_revalidates_and_changes`：缓存自动位置启动；网络/时间就绪后同坐标定位保留快照；不同坐标定位清空旧快照并重新抓取；手动旧缓存（无 `auto_location`）在自动模式不加载。
  - `test_auto_location_config_change_discards_result`：在定位 HTTP 回调中修改配置 generation，结果被丢弃且不产生新位置快照。
  在 `test_core_weather_parse.c` 增加 `auto_location` true/false/旧缓存缺失/错误类型断言；在 `test_core_weather_config.c` 增加 default auto_ip、patch manual、手动坐标优先等读取断言。

- [x] **Step 2: RED**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: 新断言/结构字段失败。

- [x] **Step 3: 实现**
  扩展内部枚举/配置读取/缓存编解码；在 `weather_service.c` 增加自动位置状态、有效位置辅助、定位请求与退避、effective settings 传给 provider、缓存加载/写回规则；不新增任务、不改变现有天气 provider URL。

- [x] **Step 4: GREEN**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: CTest **31/31**；ASan/UBSan **31/31**。重点运行 `test_core_weather_service`、`test_core_weather_config`、`test_core_weather_parse`。

- [x] **Step 5: Commit**
  `git commit -m "feat: auto-locate weather by public IP with manual override"`

### Task 4: `LOCATION_FAILED` 与 Today 状态/字形

**Files:**
- Modify: `components/core_weather/include/nomi/weather.h`
- Modify: `components/apps/today/src/today_model.c`
- Modify: `components/apps/today/fonts/today_glyphs.txt`
- Regenerate: `components/apps/today/fonts/today_small_{16,20,22}.c`（及生成头 `private_include/today_text_glyphs.h`，若生成器输出变化）
- Modify: `tests/host/test_today_model.c`

**Interfaces:**
- `core_weather_error_t` 末尾追加 `CORE_WEATHER_ERROR_LOCATION_FAILED`（不改变既有值）。
- Today `unavailable_text`：`LOCATION_FAILED` → 中文 `定位失败` / 英文 `Location unavailable`；已可用但 `last_error=LOCATION_FAILED` 时状态行同样使用该文案（不是 `离线`）。

- [x] **Step 1: 写失败测试**
  在 `tests/host/test_today_model.c` 增加/扩展状态断言：
  - `available=false`、`last_error=LOCATION_FAILED`，zh 为 `定位失败`，en 为 `Location unavailable`；图标/数值保持占位 `--`；
  - `available=true`、`last_error=LOCATION_FAILED` 保留数据并显示定位失败状态行（zh/en）。
  在 `today_glyphs.txt` 加入 `定位失败` 中缺失字符（`定位失败` 均必须由源字符扫描覆盖），重新生成字体；`test_today_assets` 的既有用户字符覆盖检查必须通过。

- [x] **Step 2: RED**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
  Expected: 新状态断言失败，字体缺字/测试失败。

- [x] **Step 3: 实现**
  追加公共错误枚举；更新 Today 错误映射与状态分支；运行 `python3 scripts/tools/generate_today_assets.py --noto-font /tmp/NotoSansSC-var.ttf`（源 TTF 不入库），只提交生成字体/头文件及清单变更。

- [x] **Step 4: GREEN**
  Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure && python3 -m unittest discover -s scripts/tests`
  Expected: CTest **31/31**、Python **46**；ASan/UBSan **31/31**。

- [x] **Step 5: Commit**
  `git commit -m "feat: surface auto-location failure in Today"`

### Task 5: 目标构建与真机自动定位验证

**Files:** 无提交源码；临时 `main/weather_selftest.c` 或 `main/today_selftest.c`、`main/app_main.c`/`main/CMakeLists.txt` 接线与诊断代码使用后删除，日志仅本机 `/tmp`。

**验证步骤：**
1. 用干净目标构建刷入设备（未擦除 NVS/data），确认旧 schema 1 核心配置可启动且默认 `weather_location_mode=auto_ip`；设备无手动坐标。等待网络/时间；日志确认 `ipwho.is` 定位成功且天气抓取成功，快照包含 `available=1`、位置名、provider、温度、高低温、湿度、风速；不打印公网 IP/完整响应/凭据。用户目视确认 Today 无需配置即显示天气、湿度、风速和位置（天气服务默认仍启用；如用户未确认，记录为待确认）。
2. 临时自测 patch `weather_location_mode=manual` + 公开测试坐标/位置名，等待快照；确认使用手动位置且不出现自动定位覆盖；再 patch 回 `auto_ip` 并清除坐标/名字，确认恢复自动定位。记录 HTTP 调用顺序/归一化字段即可，不记录原始响应。
3. 验证缓存/重启：自动定位成功后重启，确认 `auto_location` 缓存可加载、联网后重新定位/同位置保留或不同位置刷新；确认离线启动不阻塞 UI、无 panic/WDT/错误；记录 `weather` 栈高水位、UI stats、镜像/DIRAM。
4. 删除临时自测/诊断代码，恢复目标注册与 main 接线，重建并刷入干净固件；确认默认 `auto_ip`、无手动坐标、无临时文件、无 panic/WDT；重启再次确认。NVS/data 不整体擦除；临时测试位置恢复默认。

- [x] **Step 1: 构建并刷入临时自测固件**
- [x] **Step 2: 自动定位/手动覆盖/缓存重启验证并记录证据与用户确认**
- [x] **Step 3: 清理临时代码，重建并刷入干净固件，记录最终固件哈希/镜像/DIRAM/资源**
- [x] **Step 4: 无代码提交（如发现缺陷，回到对应 Task 先写/改测试再提交）**

### Task 6: 规范、文档、追溯同步

**Files:**
- Modify: `docs/design/03-Core服务接口规范.md`（§5.2 字段/schema 2/手动覆盖说明；§6.1 `LOCATION_FAILED`；API-26/28/30；§6.2 自动定位 URL/字段/超时/2048 上限/隐私/缓存/失败策略）
- Modify: `docs/design/05-数据与存储格式规范.md`（§4.2 核心 schema 版本；§6 cache `auto_location` 可选字段、旧缓存兼容、位置失配规则）
- Modify: `docs/design/07-测试与验收规范.md`（主机测试覆盖/设备证据、T-INT-WEATHER-01 状态与缺口、资源记录）
- Modify: `docs/apps/today/{README.md,功能设计.md,UI设计.md,验收与测试.md}`（T-FN-14 定位失败、状态矩阵/自动定位说明、T-TODAY 状态/证据）
- Modify: `docs/design/traceability/{framework.csv,README.md}`（`T-UNIT-WEATHER-01` 测试引用/notes、`T-INT-WEATHER-01` 设备覆盖/仍 planned 的说明；如更新 Today 追溯则同步 `today.csv`/`ui.csv`）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、`docs/design/README.md`（当前阶段、自动定位/测试/资源/限制）
- Modify: 本计划（Tasks checkboxes、Execution Results、Review、合并/CI）

**内容要求：**
- 记录真实实现/验证值，不把主机测试写成真机通过；T-TODAY/T-INT 未完成项保持 `planned`/部分；设备证据写明固件哈希、镜像/DIRAM/栈/堆/对象数和日志路径（日志不提交）。
- 03/05 冻结 `weather_location_mode=auto_ip|manual`、手动覆盖优先、自动定位 URL/字段/超时/2048、`auto_location` 缓存语义、隐私边界与旧 schema 1 迁移；成功后再写实际设备结果。
- 根 README/AGENTS/CONTEXT 更新当前阶段与未实现/未验证项；不要把未验证的 IP 定位后天气显示说成完整通过。
- 运行：`check_links.py`、`check_traceability.py`、Python 46、`git diff --check`；提交信息 `docs: record weather auto-location implementation`。

- [x] **Step 1: 更新规范/设计/追溯/README/计划**
- [x] **Step 2: 运行文档门禁并修复**
- [x] **Step 3: 提交**

### Task 7: 全量验证、fresh 评审、合并与 CI

- [x] **Step 1: 分支最终验证**
  CTest **31/31**、ASan/UBSan **31/31**、Python **46**、`run_all.py --base <基线> --head HEAD` **5/5**；目标构建无 warning/error；`git diff --check`；扫描临时自测/凭据/构建产物/真实 IP/位置不入库。
- [x] **Step 2: Fresh whole-branch review**
  范围为本分支基线..HEAD；重点按 Review Focus（IP 解析/失败、手动覆盖/模式切换、缓存标记/离线/重启、网络/时间门控/退避、Today 错误/字形、schema v1→v2、隐私/日志、设备证据）。Critical/Important 修复并回归；结论写入本计划。
- [x] **Step 3: 合并/推送/CI/收尾**
  `git merge --ff-only` 到 `main`，`main` 复跑主机/ASan/Python/门禁/目标构建，推送；轮询 `design-guards`（成功）与已知 `host-tests`（失败按用户指示不调查）；更新 `.superpowers/sdd/.../progress.md`、`todo_write` 与最终报告。

---

## Execution Results（2026-12-31）

- **提交与基线**：基线 `2ccc3e3`（用户确认计划并推送 `main`）；工作分支 `core-weather`。Task 1 `d5da18f`（核心 schema 2 + `weather_location_mode`）、Task 2 `d247feb`（`weather_location.c/h` 公网 IP 定位解析/HTTPS 请求与测试）、Task 3 `603e51a`（自动定位/手动覆盖/缓存/退避/有效位置状态机 + 9 个服务状态机测试）、Task 4 `fd121c2`（Today `LOCATION_FAILED` 状态与 `定位失败` 字形）、Task 5 `c65a31e`（`sdkconfig.defaults` 交叉签名证书校验修复；临时自测/诊断代码不提交）、Task 6 文档/规范/追溯同步提交。Task 7 评审/合并/CI 记录见文末。
- **主机与门禁**：CTest **31/31**（新增/扩展见 07 `T-UNIT-WEATHER-01`：IP 定位解析/请求失败/2048 cap/UTF-8 截断、缓存 `auto_location` true/false/缺失/非 bool、9 个自动定位服务状态机测试、config 默认 `auto_ip`/patch `manual`/schema 1 迁移、Today `LOCATION_FAILED` 状态与数据保留）；ASan/UBSan **31/31**；Python **46**（Today 字形/位置名资产门禁通过）；`check_links.py`、`check_traceability.py` 通过（Task 6）；`git diff --check` 通过；`run_all.py --base 2ccc3e3 --head HEAD` 结果见 Task 7。
- **目标构建与 TLS**：`idf.py -B build/target build` 无 warning/error；ipwho.is 交叉签名链（GTS WE1 → GTS Root R4 → GlobalSign）默认证书包校验失败（mbedtls `-0x3000`），启用 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y` 后通过且证书校验保持开启；最终干净固件（无临时自测/诊断代码）sha256 `e2745414d3889c7606563e7db4e235cd35b9069ada0f3913ab1e6c53cab2117b`、镜像 **1,821,584 字节 / `0x1bcb90`**（factory 余量 **71%**）、DIRAM **261185/341760（76.42%）**、Today `objects=42`、`ui stack_hwm=1076–1080`、`heap_free≈6.210–6.215 MB`、`psram_free=6.158 MB`、`weather stack_hwm=3496–3500`。
- **真机（ESP32-S3 `/dev/cu.usbmodem1101`，NVS/data 未擦除；临时未提交 `weather_selftest` 与诊断代码已删除；日志仅本机 `/tmp`，真实自动位置/IP/响应不提交）**：临时自测与干净固件启动/重启验证自动定位（`ipwho.is` geo 成功 → 腾讯天气；快照 available/fresh/位置/温度/高低温/湿度/风速、缓存 `auto_location=1`）、手动覆盖（公开测试坐标 `31.2304,121.4737`/名称 `测试市`，只发天气请求无 geo 请求，缓存 `auto_location=0`）、恢复 `auto_ip`（重新 geo、写回 `auto_location=1`）、缓存重启加载；最终干净固件日志 `/tmp/nomi-weather-clean-boot1-clean.log`、`-boot4-clean.log`、`-boot5-clean.log` 显示 `config generation=94`、`weather started`、`activate ... objects=42`、`shell ready active=today (restored current)`、`SNTP sync ok`、无 panic/WDT/错误（仅既有 CO5300 警告）；用户确认未配置位置时 Today 直接显示天气、湿度、风速和位置名。设备验证期间多次 USB 复位后出现一次串口无响应，物理拔插/复位后恢复并完成重启验证。
- **Review（2026-12-31）**：fresh whole-branch review（独立只读 reviewer，package `2ccc3e3..f276d35`）结论 **With fixes — 0 Critical / 1 Important / 2 Minor**；代码状态机/缓存/TLS/Today/测试未发现 Critical/Important。Important 为规范文档仍把核心 schema v1 当当前版本（03 §5.4 读只读规则/字段数、04 核心配置示例与 `core.get_schema`）→ 修复提交 `7b11184`（03 改为当前 v2/10 字段且 `schema_version > 2` 只读；04 核心示例/响应改为 2 并说明 APP schema 仍各自版本；同时修正 03 4c 刷新条件、05 手动缓存匹配措辞、design/README 当前摘要）；仅文档，主机/ASan/Python 46/`check_links`/`check_traceability`/`git diff --check` 复跑通过。Minor：①手动坐标下清空 `weather_location_name` 后重启仍可能由缓存/provider 回退显示名（4c 既有行为，不是本计划回归，已写入 03 §6.2 并保留）；②其余文档表述已在同一修复中处理。评审确认无临时代码/凭据/真实位置入库、缓存自动定位严格性/迁移/测试断言未见放水；设备/TLS 未由 reviewer 重跑（证据来自执行者日志与用户确认）。
- **限制/未验证**：自动定位失败/超时/TLS 负向/HTTP 429/断网/时间无效等待/退避的**设备**路径、完整离线矩阵、长跑/功耗与写入中断电未验证（主机 fake 覆盖）；无 GPS/GNSS 或 WiFi BSSID 定位；`ipwho.is` 免费层限额/条款需复核；自动位置名超出 Today 418 个常用位置名字形时按既有规则省略；`T-INT-WEATHER-01` 保持 `planned`/部分，不声称完整集成通过。
- **合并与 CI（2026-12-31）**：`core-weather` 以 ff-only 合并到 `main`（`2ccc3e3..9374a0a`）并推送；`main` 复跑主机 CTest **31/31**、ASan/UBSan **31/31**、Python **46**、`run_all.py --base 2ccc3e3 --head HEAD` **5/5**、`git diff --check` 通过；目标构建无 warning/error（从 `sdkconfig.defaults` 重新生成 sdkconfig，确认 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y`；镜像 1,821,584 字节/`0x1bcb90`、factory 余量 71%、DIRAM 261185/341760（76.42%）；`main` 重建制品 sha256 `e5e66cd938f5bede8e65d254839ebcb488d4f8c39efafebec35c1ae7b6a7ed58`；设备固件仍为 `e2745414...`（在 `c65a31e` 构建并刷写，尺寸/DIRAM 相同；后续为文档提交，未重刷设备））。CI（`main` `9374a0a`）：`design-guards` run `52984851634` **success**；`host-tests` run `52984851707` 已知 **failure**，按用户指示未调查，不写成通过。最终文档/收尾提交及 CI 见提交历史与最终报告。


## Verification Notes

- 先写失败测试并观察 RED，再实现到 GREEN；IP 定位解析、service 状态机、cache 字段、config schema、Today 状态/字体均有主机/资产回归。
- 目标代码只在目标构建/真机验证；不把 host fixture 或 mock 结果当作真实 `ipwho.is` 成功证据。
- 真机只使用公开测试坐标验证手动覆盖，自动定位使用当前网络出口 IP；不记录/提交公网 IP、真实位置、完整响应或凭据。
- 自动定位失败/缓存/离线/模式切换必须如实保留状态；不猜默认城市，不默认展示旧位置为新定位结果。
