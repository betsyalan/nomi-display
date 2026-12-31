# 上下文交接（Nomi Display）

> 更新时间：2026-12-31
> 适用仓库：`betsyalan/nomi-display`  
> 用途：新会话或新维护者进入项目时先读本文件，再读链接的设计文档。  
> 当前阶段：**框架主机校验基础、`core_storage`/`core_config` 主机层、2d-a 目标存储与真机自测、3a/3b App SDK/Registry/App Shell 生命周期与 `core_ui` 作用域/UI 投递、3c 目标 UI 运行时、3d/3e Nocturne 主题字体与共享 UI Kit、4a `core_time`（本地时间/农历/SNTP 门控）、4b `core_net`（WiFi STA/有界退避/凭据内部 API/受控 HTTPS/网络唤醒 SNTP）以及 4c `core_weather`（正常/缓存/刷新退避/订阅、BigDataCloud 反查腾讯、Open-Meteo、app_sdk、`weather` 任务与 TWDT 15 s 校准）已实现（2026-12-31）；3e 固件 `075b1ce`、4a 固件 `d6bc388`、4b 固件 `73d29ac`、4c 固件 `4e1b578`，均未擦除 NVS/data；4b 已在本地测试 WiFi 真机验证 `configured=0/1`、GOT_IP、SNTP 成功、HTTPS 200（临时 example.com 端点）、清除/重写凭据、重启自动重连；4c 真机验证真实 Open-Meteo/腾讯抓取、8 KiB 缓存跨重启、默认位置不请求、干净启动/重启无 panic/WDT/错误、`weather` 栈高水位 2628/8192；未验证 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/刷新退避设备路径。启动器/系统页面 UI、Today/产品 APP、动作/控制面、管理中心与 `core_log` 仍为设计/后续计划；Today 既有设计保留，后续按其设计实现。**

## 1. 一句话现状

新项目 **Nomi Display** 从零创建，旧项目只作行为/实现参考；APP 全部是可编译进固件的原生 C 模块；**先做框架，再完成 Today 首个 APP 验证框架**，Custom、Nomi APP、AI 后续实现。管理中心只做配置、动作、状态和固件刷写，不做运行期 APP 安装。

## 2. 已确认决策

| 编号 | 决策 |
| --- | --- |
| D1 | 最终运行必须脱离管理中心和电脑：设备运行不依赖中心常驻；中心只作可选配置、维护、刷写工具。整机范围已确认包括全部现有功能；Bambu 已移出。 |
| D2 | **不采用运行期上传式 APP 与 Lua。** APP 为编译进固件的原生 C 模块；新增/修改 APP 需要重新编译并刷写固件；取消 Lua、`.dapp`、安装器、应用商店、单 APP 更新/回滚。 |
| D3 | 优先 APP 全部原生化：**Today、Custom（自定义）、Nomi APP、AI**；设置、控制中心、电源、启动器是系统核心，不是普通 APP。先框架；先完成 Today 验证松散结构；其余 APP、功能、设计列入待办。原 Voice APP 统一改名 **AI APP**。 |
| D4 | **全新项目从零实现，旧代码只作参考。** 不复用旧实现、不做旧版兼容适配层、不与旧固件/旧快照/旧令牌/旧数据格式兼容；独立新目录、新仓库。私密 KEY 永不入库。 |
| 其他 | APP 配置仍统一在管理中心编辑；管理中心按 App Descriptor 中的设置/动作 schema 动态显示。DeepSeek 由设备直连，Key 存设备核心，不进入 APP 配置、日志或 UI。开启唤醒后常开监听、暂停自动深睡；手动休眠仍生效。Bambu 不在范围。 |

### 2.1 当前首期顺序

1. 框架设计冻结：App Shell、App Descriptor/SDK/注册表、共享 UI 组件库、核心服务、配置/控制面、分区方案。
2. 框架实现：App Shell/SDK、`core_ui`、`core_time`、`core_weather`、`core_net`、`core_config`、`core_storage`、日志、管理中心配置基础。
3. Today 首个原生 APP：本地时间/农历、设备直连天气、Today UI/配置、无中心运行、松散结构验证。
4. Custom、Nomi APP 从零实现为原生 APP；整机运行脱离中心。
5. AI APP + 音频/唤醒/AI 核心；其余功能按待办清单逐项确认。
6. 当前不实现任何产品代码；后续开始编码需要用户明确批准。

### 2.2 首期关键约束

- 首期**不包含** Custom/Nomi APP/AI；新项目从零实现，早期功能会比旧项目少是预期成本。
- 首期不保留旧页面、旧快照兼容或旧版兼容适配层。
- Today 必须能在管理中心离线时工作，因此首期框架必须包含设备侧时间/农历、直连天气、配置持久化。
- UI 由各原生 APP 自己的 C/LVGL 代码实现；不使用运行时控件白名单，也不做 Lua/Canvas 运行时。
- 原生 APP 共享地址空间，无单 APP 运行时权限或崩溃隔离；严重故障可能重启设备，需使用可信代码、看门狗、测试和评审控制。

## 3. 文档地图

当前事实来源（按优先级）：

- [README.md](../README.md) — 仓库说明与规则。
- [AGENTS.md](../AGENTS.md) — 后续代理必须遵守的项目规则。
- [design/README.md](design/README.md) — **工程规格 v0.1（2026-12-30，待评审）**：系统架构与线程模型、App 框架与 SDK、Core 服务接口、控制面协议、数据与存储格式、管理中心、测试与验收；含 ADR、已定稿的图表规范 v1.0 与 `design/diagrams/` 成图。
- [design/09-开发流程与设计同步规范.md](design/09-开发流程与设计同步规范.md) — 开发工作流、问题分类与设计同步规则、Definition of Done（v1.0，用户已同意）。
- [design/10-自动化门禁与追溯设计.md](design/10-自动化门禁与追溯设计.md) — 链接/图表/边界/追溯/设计同步脚本与 CI 的设计（v1.0，基础门禁已落地；未覆盖 07 全部检查）。
- [superpowers/plans/2026-12-30-design-guardrails.md](superpowers/plans/2026-12-30-design-guardrails.md) — 用 `writing-plans` 编写的首份实施计划（设计门禁与追溯基础），**已执行完成（2026-12-30），门禁基础已落地并验证**。
- [superpowers/plans/2026-12-30-framework-host-config.md](superpowers/plans/2026-12-30-framework-host-config.md) — 框架主机基础实施计划（**已执行完成，2026-12-30**）：主机可测的 `core_common` 错误码、`core_config` schema/单值校验、`tests/host` C 测试与 `host-tests` CI 已落地并验证。
- [superpowers/plans/2026-12-30-core-storage-managed-files.md](superpowers/plans/2026-12-30-core-storage-managed-files.md) — core_storage 受管文件主机基础实施计划（**已执行完成，2026-12-30**）：受管文件原子写/恢复内部层、可注入后端与主机故障注入测试已落地并验证；不含 ESP-IDF/NVS/FATFS、JSON/`core_config` 或公共存储 API。
- [superpowers/plans/2026-12-30-core-storage-followups.md](superpowers/plans/2026-12-30-core-storage-followups.md) — core_storage 评审遗留项修复计划（**已执行完成，2026-12-30**）：后端校验错误与内容无效哨兵已分离、假后端标志语义与 03 错误优先级表述已修正。
- [superpowers/plans/2026-12-30-core-storage-public-api.md](superpowers/plans/2026-12-30-core-storage-public-api.md) — core_storage 公共 APP 文件 API 与路径/配额实施计划（**已执行完成，2026-12-30**）：03 §7.1 三个公共文件 API、app 注册/路径校验、配额与全局空间检查主机层与测试已落地并验证；仅主机假后端，不含目标 FATFS/FreeRTOS、App SDK 封装或 JSON/`core_config`。
- [superpowers/plans/2026-12-31-core-config-json-persistence.md](superpowers/plans/2026-12-31-core-config-json-persistence.md) — core_config 注册、读取、patch 与 JSON/NVS 持久化实施计划（**已按 `executing-plans` 完成，2026-12-31**）：03 §5 核心/APP 配置主机层、cJSON v1.7.19 编解码、NVS 门面与受管 `config.json` 辅助；不含真实目标后端、`nomi.apps-state`、控制面、App SDK 或并发锁。
- [superpowers/plans/2026-12-31-esp-idf-target-storage.md](superpowers/plans/2026-12-31-esp-idf-target-storage.md) — ESP-IDF 6.0.2 目标启动与 NVS/FATFS 后端（2d-a）实施计划（**已按 `executing-plans` 完成，2026-12-31**）：目标工程/分区、真实 NVS/FATFS 适配器、临时目标自测固件、首次空白格式化/受管恢复/高版本只读/两阶段重启持久化真机验证；提交历史与结果见计划 Execution Results、07 §4 与执行账本（不提交仓库）。
- [superpowers/plans/2026-12-31-app-sdk-shell-host.md](superpowers/plans/2026-12-31-app-sdk-shell-host.md) — App SDK / Registry / App Shell 生命周期主机层（3a）实施计划（**已按 `executing-plans` 完成主机层，2026-12-31**）：App SDK 封装、Descriptor 静态校验、有效 Registry、生命周期/切换/回退、`nomi.apps-state` 持久化、启用/排序与 `on_config` 派发；主机 CTest 16/16、ASan/UBSan 16/16、目标构建通过；未接入目标启动/无新增设备验证；不含 LVGL/`core_ui`、UI 任务/作用域、动作执行、控制面、产品 APP 或目标固件接线。
- [superpowers/plans/2026-12-31-core-ui-scope-host.md](superpowers/plans/2026-12-31-core-ui-scope-host.md) — core_ui 作用域/队列与 App Shell UI 投递主机层（3b）实施计划（**已按 `executing-plans` 完成主机层，2026-12-31**）：有界 32 项作用域队列、UI 任务身份/端口、`app_post_ui`、App Shell 作用域生命周期与 `on_config` UI 派发/合并；CTest 17/17、ASan 17/17、目标构建 0x41100；未接入目标启动/无新增设备验证；不含 LVGL/显示/主题控件/`app_ctx_root`/目标 App Shell 接线或设备验证。
- [superpowers/plans/2026-12-31-ui-theme-kit.md](superpowers/plans/2026-12-31-ui-theme-kit.md) — 主题/字体/颜色与共享 UI Kit（v1）（3d）实施计划（**已按 `executing-plans` 完成并真机验证，2026-12-31**）：固定 Classic AMOLED 主题、`core_ui_font`/`core_ui_color`（`nomi/ui.h` 保持 LVGL-free，新增 `nomi/ui_theme.h`/`nomi/ui_widgets.h`）、Noto Sans SC（OFL-1.1）字体子集与字形覆盖、v1 label/button/card/list/progress ring/status、`smoke` 中文主题 gallery；已在 ESP32-S3 真机验证中文主题/UI Kit gallery（固件 `4993e51`，未擦除 NVS/data，用户确认）；不含 Today/启动器/系统页面/网络控制面。
- [superpowers/plans/2026-12-31-ui-visual-refinement.md](superpowers/plans/2026-12-31-ui-visual-refinement.md) — 视觉体系精修（3e）实施计划（**已按 `executing-plans` 完成实现并真机验证，2026-12-31**）：Nocturne 12 色固定深色主题（WCAG 对比度测试）、Noto Sans SC 8bpp/kerning/400-500-600 三字重（36/22/16/14）、v1 按钮/卡片/列表/进度环/状态视觉重设计与新增 READY、`smoke` 圆屏 gallery 重排；主机 CTest 18/18、ASan/UBSan 18/18、Python 45、门禁 5/5；目标镜像 992352 字节/0xf2460、余量 84.23%、DIRAM 60.39%；最终固件 `075b1ce`（评审修复版）重新刷写并复验启动/重启、无 panic/WDT/错误；触摸计数=1 记录于初始固件 `326545b`（触摸路径未改）；用户反馈“先目前这样……继续下一轮计划”，保留当前视觉继续后续；Today 现有设计保留，后续按其设计实现。
- [superpowers/plans/2026-12-31-core-time.md](superpowers/plans/2026-12-31-core-time.md) — core_time（4a）实施计划（**已按 `executing-plans` 完成实现并真机验证，2026-12-31**）：`nomi/time.h` 本地时间/状态/农历/同步 API、纯 C 公历/时区、农历 1899–2100 静态表/干支/生肖、线程安全 SNTP 状态机/60s 限流/RTC 有效保留、`core_config` 时区绑定、SNTP/esp_timer 目标适配（网络就绪门控）、`app_sdk` 转出；CTest 22/22、ASan/UBSan 22/22、Python 45、门禁 5/5；目标镜像 0x103110/余量 83.13%、DIRAM 60.7%；固件 `d6bc388`（未擦除 NVS/data）启动/重启验证 `timezone=Asia/Shanghai valid=0 synced=0 state=0`、`smoke`/App Shell 正常、无 panic/WDT/错误；真实 SNTP 成功/失败/网络恢复留 4b `core_net`，`T-INT-TIME-01` 仍 planned/部分。
- [superpowers/plans/2026-12-31-core-net.md](superpowers/plans/2026-12-31-core-net.md) — core_net（4b）实施计划（**已按 `executing-plans` 完成实现并在本地测试 WiFi 真机完成联网部分验证，2026-12-31**）：`nomi/net.h` 冻结 API、WiFi STA 状态机/有界退避、凭据内部 API（只写 ESP-IDF WiFi 存储、不回显密码）、受控 HTTPS GET（证书包校验/禁重定向/超时/大小限制）、网络就绪回调唤醒 4a SNTP 并加固超时/成功与断网切换；CTest 25/25、ASan/UBSan 25/25、Python 45、门禁 5/5；目标镜像 0x1b0170/余量 72%、DIRAM 71.05%；固件 `73d29ac`（未擦除 NVS/data）验证无凭据/持久化凭据、GOT_IP、SNTP 成功、HTTPS 200（临时 example.com 端点）、清除/重写凭据与重启自动重连；错误密码/TLS 负向/超时竞态/断网恢复未验；不含 core_weather/控制面/Today/APP UI，`app_sdk` 不转出 net.h；凭据不提交/不打印。
- [superpowers/plans/2026-12-31-core-weather.md](superpowers/plans/2026-12-31-core-weather.md) — core_weather（4c）实施计划（**已按 `executing-plans` 完成实现并真机完成部分验证，2026-12-31**）：`nomi/weather.h`、8 KiB 缓存/位置匹配、Open-Meteo + 腾讯（BigDataCloud 反查省市 + `wis.qq.com`）/auto 回退、刷新/1-5-15 分钟退避、订阅/scope 取消与清理、`app_sdk` 天气 wrapper、目标 `weather` 任务 8192/3/0 与天气启动前移到 UI 前；CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；目标镜像 0x1b4fe0/余量约 72%、DIRAM 76.34%；固件 `4e1b578`（未擦除 NVS/data）真机验证 Open-Meteo/腾讯、缓存跨重启、默认位置不请求、干净启动/重启无 panic/WDT/错误；TWDT 由 5 s 校准为 15 s；未验 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/刷新退避设备路径；不含 Today UI/控制面/`core_log`。
- [superpowers/plans/2026-12-31-target-ui-runtime-device.md](superpowers/plans/2026-12-31-target-ui-runtime-device.md) — 目标 UI 运行时、App Shell 接线与设备首次运行验证（3c）实施计划（**已按 `executing-plans` 完成并真机验证，2026-12-31**）：真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 触摸、`core_ui_screen_info`/根容器、`app_ctx_root`、目标 App Shell 接线与最小 `smoke` 测试 APP；ESP32-S3 真机验证启动/显示/触摸/`on_config`/当前 APP 重启恢复（固件 `0d122ca`，未擦除 NVS/data；用户目视/触摸确认）；不含主题/字体/UI Kit、Today、启动器/系统页面 UI、网络/时间/天气、动作/控制面、`core_log`、完整并发压力。
- [apps/README.md](apps/README.md) — **APP 设计文档入口**（每个 APP 一个目录）：[apps/today/](apps/today/README.md) 为首个 APP 的功能/UI/配置/验收设计草案（待评审）；Custom/Nomi APP/AI 尚未设计。
- [APP平台需求与架构设计.md](APP平台需求与架构设计.md) — **v0.8 主设计**（产品需求与架构背景）。
- [框架设计与首期实施计划.md](框架设计与首期实施计划.md) — 框架范围、Today 垂直切片、首期验收、后续步骤（阶段背景）。
- [待实现APP与功能清单.md](待实现APP与功能清单.md) — 未实现 APP、核心功能、设计任务、候选功能。
- [天气原生APP示例与执行流程.md](天气原生APP示例与执行流程.md) — 原生 APP 模块结构示例（不是优先产品 APP）。
- [微雪AI智能体改造评估.md](微雪AI智能体改造评估.md) — 历史评估（旧管理中心 AI 网关方案已被取代）。
- [开源语音唤醒与AI方案调研.md](开源语音唤醒与AI方案调研.md) — 语音/唤醒方案调研。

工程细节（组件/线程、API 契约、控制面协议、数据格式、测试验收）以 `docs/design/` 规格为准；产品方向与阶段范围以主设计/框架计划为准。冲突时用户最新决定优先；规格中的 Phase 0 校准项在基线阶段定值。

仅本地保存、绝不提交的内容：

- `.local-context/legacy_docs/`：旧工作区的全部根目录文档（完整 `技术预研与沟通记录.md`、硬件/刷写/装配资料等，含本机路径和设备标识）。
- `.local-context/session/`：当前 DSH 会话压缩记录，用于需要追溯时查阅；不是仓库内容。
- 旧代码和旧工程目录不复制进本仓库，只作为参考保留在旧工作区。

## 4. 当前状态与待确认

- 新仓库：`https://github.com/betsyalan/nomi-display`，**公开仓库**；GitHub 部署密钥已配置并验证读写。
- 新项目目录：`/Users/alan/code/nomi-display`；旧项目未修改。
- 本仓库当前有设计/计划文档、`docs/design/` 工程规格 v0.1（2026-12-30，待评审）、流程/门禁设计、PR/ADR 模板、设计门禁脚本/测试/CI、追溯表、GPL-3.0 LICENSE、主机侧框架代码（`components/core_common`、`components/core_config`、`components/core_storage`、`components/cjson`、`tests/host`）、`components/app_sdk`/`components/core_ui`/`components/apps/smoke` 与 `main/app_shell`，以及 ESP-IDF 6.0.2 目标工程（根 `CMakeLists.txt`/`partitions.csv`/`sdkconfig.defaults`/`dependencies.lock`、`main/{app_main.c,app_registry.c,target_selfcheck.c}`、`components/core_ui/target/*`、`components/core_storage/target/{nvs_target.c,storage_target.c}`、`components/core_time/target/time_port_esp.c`、`components/core_net/target/{net_wifi_esp.c,net_http_esp.c}`、`components/core_weather/target/weather_task_esp.c` 适配器；`main/target_selftest.c` 为 2d-a 历史自测源码，3c 起不编译/运行）。目标 App Shell/UI 运行时/`smoke` 测试 APP/`core_time`/`core_net`/`core_weather` 已可刷写运行；仍没有产品 APP（Today 等）、动作/控制面、管理中心或产品侧启动器/系统页面 UI；真实联网/SNTP/HTTPS/天气仅部分验证（见 4b/4c 结果与 07 §4）。
- 产品固件已完成框架、App Shell/UI、`core_time`、`core_net` 与 `core_weather`（设备直连天气、缓存、刷新/订阅）及 `smoke` 测试 APP；产品 APP（Today 等）、动作/控制面、管理中心与启动器/系统页面未实现、未开始。主机侧框架校验基础、`core_storage` 受管文件/公共文件 API 与 `core_config` 注册/读取/patch/JSON/NVS 持久化主机层已完成并验证（主机 CTest 30/30：`test_core_storage_managed` 42 个用例、`test_core_storage_path` 5 个、`test_core_storage_app` 14 个、`test_core_storage_nvs` 4 个、`test_core_storage_config_file` 4 个、`test_core_storage_target_dir_stats` 3 个、`test_core_config_json` 9 个、`test_core_config_engine` 17 个、`test_core_config_apps_state` 8 个、`test_app_shell_registry` 3 个、`test_app_shell_lifecycle` 11 个、`test_app_shell_state` 4 个、`test_core_ui_theme` 2 个、`test_core_time_calc`/`lunar`/`service`/`config` 4 个、`test_core_net_validate`/`service`/`http` 3 个、`test_core_weather_parse`/`provider`/`service`/`config` 4 个；`test_app_sdk` 7 个、`test_core_ui_scope` 9 个；ASan/UBSan 30/30；Python 45 个门禁测试、设计门禁 5/5）。2d-a 已接入真实目标 NVS/FATFS 适配器，并在 ESP-IDF 6.0.2 + ESP32-S3（QFN56 rev v0.2、8 MB PSRAM、16 MB Flash、USB-Serial/JTAG）上用临时自测固件验证：首次空白 `data` 分区格式化、目录建立、核心/APP 配置持久化、公共文件读写删、损坏主文件 + 有效 `.bak` 恢复、读取上限内高版本只读、两阶段重启持久化与不擦除二次启动；重启保留验证针对核心配置与 APP `config.json`（公共 state/cache 测试文件在阶段 0 末尾删除）。应用镜像 0x41110 字节（factory 余量 96%），分区与 05 §2.1 一致。目标主任务栈默认 3584 字节会在 APP 配置测试的 FATFS `stat` 处触发看门狗，已在 `sdkconfig.defaults` 设为 16 KiB 并通过真机验证（未测栈高水位）。whole-branch 评审结论 With fixes（0 Critical / 2 Important，均已修复）：`dir_stats` 传播 `readdir` 错误（新主机回归 `test_core_storage_target_dir_stats`）；片上自测补齐注册后不建文件、APP 全部 5 字段与空 patch 不改文件断言，并在提交 `96c03b3` 固件上重新整片擦除/刷写验证阶段 0/1 与不擦除二次启动均 PASS。仍待后续：写入中物理断电注入（2d-b，需另行计划/电源夹具）、超限高版本写入前识别（8 KiB/16 KiB 读取上限限制仍存在）、FreeRTOS 并发锁（评审建议多任务前消除/序列化单一全局待提交 NVS 句柄）、非空白挂载/IO 失败与配额/满/只读错误注入、`nomi.apps-state`、日志/控制面/App SDK 封装、完整目标组件测试覆盖；评审 Minors 记录见计划 Execution Results。门禁实现范围与覆盖限制见 [design/10](design/10-自动化门禁与追溯设计.md) §7；主机测试工作流与 `host-tests` CI 已配置，但 2c 远端 `host-tests` Linux 构建失败按用户明示跳过、保持未处理（`design-guards` 通过）；目标构建用 `idf.py -B build/target ...`，环境为既有 `~/.espressif/tools/activate_idf_v6.0.2.sh`（不要运行 `install.sh`）。
- 3a App SDK / Registry / App Shell 主机层：`components/app_sdk/`（3a 时公开 `app_sdk.h` 仅转出 errors/config/storage；3b 已增加 `nomi/ui.h` 与 `app_post_ui`；3c 已增加 `app_ctx_root`，`app_weather_*` 已由 4c 实现）与 `main/app_shell/`（`include/nomi/app_shell.h`、`src/app_registry.c`、`src/app_shell.c`）已实现主机层；3c 已将 `main/app_shell` 接入目标 `main/CMakeLists.txt`/`app_main.c`，`main/app_registry.c` 已创建（仅 `smoke` 测试 APP），产品 APP 未创建，目标不再运行 2d-a 自测入口。实现 Descriptor 校验/有效 Registry、生命周期/切换/失败清理、当前恢复、启用/排序/可见顺序、`nomi.apps-state` v1 持久化（`core_config` 内部 API，严格 JSON、≤4 KiB、高版本只读）、3a 时 `on_config` 同步派发；3b 已改为经 `core_ui` 作用域排队/合并/pending 重试（见下条），仍无动作线程/控制面/并发锁/core_log 日志。current 仅在值变化且激活成功时保存；切换失败回启动器不恢复上一 APP；禁用当前先停用再持久化并清 current（保存失败尽力回滚）；`set_order` 忽略未知 id、非法/重复返回 VALIDATION。目标构建通过（应用 0x41100 字节，factory 余量 96%），无新增设备验证/刷写。3c 已补齐 LVGL/显示/触摸、`app_ctx_root`、真实 UI 任务、目标 App Shell 与 `apps-state` 设备恢复；仍待后续：主题/字体/颜色/共享 UI Kit、动作执行、控制面、启动器/系统页面 UI、产品 APP、`core_log` 日志与并发锁；whole-branch 评审 0 Critical / 2 Important（configure 时先停用活动 APP、start 失败重试/重复 configure-start 复用注册与单 listener）均已修复并回归（提交 `3982e78`）；评审结果/账本见计划 Execution Results。
- 3b core_ui 作用域/UI 投递主机层：`components/core_ui` 新增 `nomi/ui.h`（`core_ui_is_ui_task`、`core_ui_scope_create/destroy/post`）、内部 `ui_internal.h`/`ui_port.h`、`src/ui_scope.c` 与 FreeRTOS `target/ui_port_esp.c`；作用域为 32 项非阻塞 FIFO，满队列 `QUEUE_FULL`、销毁后安全 `NOT_READY`、销毁丢弃待处理、回调不持锁且可重入，主机 fake 端口用 pthread mutex（4 线程并发测试通过）。`app_sdk.h` 新增 `app_post_ui`（`app_ctx_t` 私有持有 scope）；App Shell activate 前创建 scope、deactivate 后销毁（失败清理/launcher/system/configure 同）、`on_config` 经作用域排队到 UI 任务并合并/pending 重试（`app_shell_process_ui` 内部入口）。主机 CTest 17/17、ASan/UBSan 17/17、Python 43、目标构建 0x41100 字节/96% 余量；目标仍运行 2d-a 自测入口，无真实 UI 任务/LVGL，无新增设备验证。仍待后续：LVGL/显示/触摸、`core_ui_screen_info`/主题/字体/颜色/共享控件、`app_ctx_root`、真实 UI 任务绑定与目标 App Shell 接线、`core_log` 日志、完整并发压力与设备回归（`T-UNIT-ACTION-01`/`T-INT-APPSWITCH-01`/`T-COMP-SCOPE-01` 仍 planned/后续）。whole-branch 评审 0 Critical / 1 Important：作用域旧指针在分配器复用后会重新有效（ABA）；已改为单调不复用句柄 token + 内部数据表并在 `core_ui`/App Shell 补重建后旧句柄拒绝回归（提交 `767f09e`）；3 项 Minor（Debug UI 任务断言、Task 2/3 测试缺口、3a 过期状态文档）已处理。3c 已将目标 App Shell/UI 运行时/显示/触摸/`smoke` 接线并完成真机验证（见下条）。
- 3c 目标 UI 运行时/App Shell 接线与设备验证：`components/core_ui` 新增 `core_ui_screen_info`（466×466 round、安全矩形 43/380）、`src/ui_screen.c`、目标 `ui_task_esp.c`/`ui_display_esp.c`/`ui_touch_esp.c`（CO5300 QSPI 40MHz/列偏移 6/亮度 100、LVGL 9.4 RGB565 全屏 PSRAM 帧缓冲 + 12 行内部 DMA 分块/200ms 超时、CST9217 I²C1 GPIO14/15 400k/复位 40/中断 11/mirror x+y、UI 任务 8192/5/核1 + TWDT + 帧钩子）；`app_sdk` 新增 `app_ctx_root`，App Shell 增加根容器创建/销毁与失败清理（scope 先销毁再删 root，root 创建失败 `ESP_ERR_NO_MEM`/FAILED/清 current）；目标根 `CMakeLists.txt` 加 `EXTRA_COMPONENT_DIRS components/apps`，`main/app_registry.c` 登记 `smoke` 测试 APP（`components/apps/smoke`，schema 字段 `greeting` 默认 `Nomi`），`main/app_main.c` 接入 `main/app_shell`、UI 线程钩子配置/启动 Shell、无 current 时临时激活首个可见 APP，`target_selfcheck.c` 临时 patch `smoke.greeting=Nomi online` 验证 `on_config`；`target_selftest.c` 不再编译。依赖锁定 lvgl 9.4.0/esp_lcd_co5300 2.1.0/esp_lcd_touch_cst9217 2.0.0（`dependencies.lock` 提交），`sdkconfig.defaults` 新增 PSRAM OCT/80M/CPU240/FREERTOS_HZ1000/LVGL 16bpp 字体按钮标签。主机 CTest 17/17（`test_core_ui_scope` 7、`app_sdk` 6、`lifecycle` 11、`state` 4）、ASan/UBSan 17/17、Python 43、门禁 5/5；目标构建 `nomi_display.bin` 0xa9500 字节、factory 余量 0x556b00/89%、DIRAM 206405/60.39%；ESP32-S3 真机（未擦除 NVS/data）验证：8MB PSRAM、CO5300/CST9217 ready、`smoke activate root=... ui_task=1`、`shell ready active=smoke`、临时触发 `greeting patched generation=2/3`→`on_config greeting=Nomi online!`/`Nomi online`、重启 `restored current=smoke`/`greeting already applied`、`tap count=1..12`、无 panic/WDT/错误、`ui stats stack_hwm=1300 heap_free=7479760 psram_free=7302016`，用户确认屏幕显示 `Nomi online`/`Tap me`/`Taps` 计数变化与最终固件触摸正常；最终设备固件 `0d122ca`。详见 3c 计划 Execution Results/07 §4/01 §3.5。**未实现**：主题/字体/颜色/共享 UI Kit/CJK、启动器/系统页面 UI、Today/产品 APP、`app_post_ui` 非 UI→APP 直接设备路径、网络/时间/天气、动作/控制面、`core_log`、完整并发压力、旋转/局部刷新/PPA、2d-b 断电注入。
- 3d 主题/字体/颜色与共享 UI Kit：新增 `nomi/ui_theme.h`/`nomi/ui_widgets.h`（含 LVGL），`nomi/ui.h` 保持 LVGL-free 仅加 5 字体/8 颜色角色枚举；`src/ui_theme_table.c` 纯 C 表（BG 000000/TEXT F2F7FA/TEXT_MUTED 97A9B8/ACCENT 5DA9FF/SURFACE 0E2233/DANGER FF6B6B/SUCCESS 7EE787/WARNING FFB86B；BODY16/TITLE20/H132/CAPTION14/LABEL_BOLD16），`src/ui_theme.c` 映射字体/颜色并断言 UI 任务，`src/ui_widgets.c` 实现 label/button/card/list/progress ring/status（仅 parent 子树、无任务/定时器、按钮回调上下文随 DELETE 释放）；字体为 Noto Sans SC（OFL-1.1）5 个生成子集（`components/core_ui/fonts/`，223 字形/4bpp/no-compress，源 TTF 不提交、运行期不下载，`OFL.txt`/`README.md`/`ui_glyphs.txt`/`generate_ui_fonts.py` 齐全）；`smoke` 改为中文主题 gallery（list 360×360：`诺米`/`框架自检`/card `进度`+62% 进度环+`Nomi online`/`点我`/`点击: N`/`组件就绪`），保留 `greeting`/`on_config`/点击计数/descriptor。主机 CTest 18/18（新增 `test_core_ui_theme` 2 函数）、ASan/UBSan 18/18、Python 44（新增 `test_ui_font_glyphs` 校验 OFL/README、字形清单与 5 字体码点）、门禁 5/5；目标镜像 `nomi_display.bin` 0xc1520 字节/factory 余量 87%、DIRAM 206405/341760（60.39%）；ESP32-S3 真机（固件 `4993e51`，未擦除 NVS/data）日志 App version `4993e51`、PSRAM/显示/触摸/`smoke activate ui_task=1`/restored current/greeting already applied/tap count=1..4/无 panic-WDT/错误，用户确认中文 `诺米/框架自检/进度/62%/Nomi online/点我/点击/组件就绪` 无缺字/重叠/溢出、黑底主题/卡片/进度环/状态/触摸正常；重启 `restored current=smoke`/`greeting already applied`；资源 `stack_hwm=1300`、`heap_free=7383432`、`psram_free=7205692`（较 3c 少约 96KB 因字体 rodata 经 `SPIRAM_RODATA` 映射）、`flushes` 随触摸增长。仍待后续：Today/四风格/专用数字字体/天气图标/完整汉字、启动器/系统页面 UI、多 APP 切换、按键/手势、动画/滚动性能、网络/时间/天气、动作/控制面、`core_log`、完整并发压力、2d-b。详见 11 规范、07 §4 与 3d 计划。

- 开发流程：用户已同意先建立流程/门禁设计，并要求后续执行 `writing-plans` → 计划评审 → `executing-plans`（本地内联）；编码前先 `test-driven-development`，声称完成前用 `verification-before-completion`。首份计划已完成并验证（2026-12-30）；用户要求每次确认后创建 git 版本点并推送 `main`。
- 框架实施计划：按 `writing-plans` 的 Scope Check 拆为多份子系统计划；首份 [框架主机基础计划](superpowers/plans/2026-12-30-framework-host-config.md) **已按 `executing-plans` 完成（2026-12-30）**：只覆盖主机可测的 `core_common`/`core_config` schema 与单值校验，主机 CTest、Python 门禁测试与设计门禁均已验证通过；后续目标启动/存储持久化、App SDK/Shell、UI、net/time/weather、Today 与控制面等计划见其 Scope 节，需另行评审确认。
- 后续存储/配置计划：原顺序 2 拆分为 2a（[core_storage 受管文件主机基础计划](superpowers/plans/2026-12-30-core-storage-managed-files.md)，**已按 `executing-plans` 完成（2026-12-30）**）与 2b–2d（[公共 APP 存储 API/配额计划](superpowers/plans/2026-12-30-core-storage-public-api.md) **已按 `executing-plans` 完成（2026-12-30）**；[core_config JSON/NVS 计划](superpowers/plans/2026-12-31-core-config-json-persistence.md) **已按 `executing-plans` 完成（2026-12-31）**；[ESP-IDF 目标启动与 NVS/FATFS 计划（2d-a）](superpowers/plans/2026-12-31-esp-idf-target-storage.md) **已按 `executing-plans` 完成（2026-12-31）并在真实 ESP32-S3 验证**；物理断电注入 2d-b 及完整 2d 后续需另行计划确认）；其它计划仍需另行评审确认。
- 4a/4b/4c 已完成并部分真机验证：[core_time（4a）](superpowers/plans/2026-12-31-core-time.md)（本地时间/农历、SNTP 网络门控、`app_sdk` 转出；CTest 22/22）、[core_net（4b）](superpowers/plans/2026-12-31-core-net.md)（WiFi/HTTPS/凭据/SNTP 唤醒；CTest 25/25）、[core_weather（4c）](superpowers/plans/2026-12-31-core-weather.md)（Open-Meteo/腾讯/BigDataCloud、缓存、刷新/退避、订阅、`weather` 任务与 TWDT 15 s 校准；CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；镜像 1789920 字节/0x1b4fe0、余量约 72%、DIRAM 76.34%）。设备当前运行 4c 固件 `4e1b578`（未擦除 NVS/data）；4c 真实 Open-Meteo/腾讯、缓存跨重启、默认位置不请求、干净启动/重启已验证；未验 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/刷新退避设备路径。随后按既有 Today 设计实现 Today 本体（需另行确认计划）；确认前不改固件。
- 设计待批准项：`docs/design/` 工程规格 v0.1（架构/线程、App SDK、Core API、控制面协议、数据格式、管理中心、测试验收）、首期方案（框架 + Today）、不保留旧版兼容适配层。已确认方向（2026-12-30）：新建 `docs/design/` 规格套件、旧文档保留作背景；控制面采用局域网 HTTP/JSON + USB CDC；数据采用 JSON + schema 版本 + 原子写与备份恢复。Phase 0 校准项见规格 README §8；AI/音频/唤醒方案属于后续阶段。
- 制图：`08-图表样式规范` 已定稿（v1.0，用户确认，Nomi Soft Light 现代简约渐变浅色系，`fireworks-tech-graph`）；`docs/design/diagrams/` 已生成并嵌入 9 张图（架构、生命周期、配置时序、管理架构、配对/刷写流程、原子写/启动流程）；相关文档中的 ASCII 示意图已替换。
- 第一个 APP 设计：**Today** v0.1 设计草案已建立（`docs/apps/today/`：功能设计、UI 设计、配置规范、验收与测试、`ui/` 原型）；管理中心按当前宿主机方案设计，不内置到设备；设计待评审，未实现。

## 5. 新会话如何接上

新会话/新维护者应在工作区 `/Users/alan/code/nomi-display` 打开仓库并按下列顺序加载文档。若从旧工作区会话接续，先确认当前会话工作目录已经切换到该目录（DSH 已开启会话的工作目录不会自动迁移）：

1. 在 DSH 中新增/选择工作区 `/Users/alan/code/nomi-display`，并创建一个**新会话**。
2. 在新会话发送下面的启动提示，让它先加载仓库内交接、工程规格和设计文档。

启动提示（可直接粘贴）：

```text
你是 Nomi Display 新项目的后续开发代理。请先阅读仓库根目录 README.md、AGENTS.md、docs/CONTEXT_HANDOFF.md、docs/design/README.md、docs/apps/README.md，以及其中链接的工程规格、APP 设计、主设计、框架计划、待办清单和天气原生示例。
已确认：新项目从零实现；APP 为编译进固件的原生 C 模块；不做 Lua/.dapp/运行期 APP 安装或应用商店；先框架、再 Today 验证；Custom/Nomi APP/AI 后续实现；AI 由原 Voice 改名；旧项目只作参考，不做旧版兼容适配层，也不兼容旧协议或旧数据；管理中心只做配置/动作/状态/固件刷写。开发流程遵循 docs/design/09 与 10：先由我评审确认实施计划，再按 executing-plans 执行；编码前先写并运行失败测试（TDD），完成声明前用 verification-before-completion 取得新鲜证据。当前框架主机校验基础、`core_storage` 受管文件主机层与公共 APP 文件 API/路径配额主机层已完成并验证；后续子计划仍需先评审确认，不得未经确认开始实现。
```

若需要保留旧会话的全部历史，可把旧目录作为附加文件夹；它不是新项目工作目录，旧会话内容也不得作为新项目内容提交。

完整历史优先级：本交接与设计文档 > 旧项目 `技术预研与沟通记录.md` > 当前会话原始日志；如有冲突，以最新用户决定和当前主设计 v0.8 为准。
