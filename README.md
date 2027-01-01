# Nomi Display

Nomi Display 的新项目仓库：面向 466×466 AMOLED 显示屏和 AI 助手、从零构建的 ESP32-S3 固件及可选管理中心。

> **当前状态（2027-01-01）：启动器/系统页面与本地显示/电源控制首期已实现并完成 Task 6 真机验证**（方案 B + 左右边缘手势；[设计 12](docs/design/12-启动器与系统页面与本地控制设计.md)、[ADR-0005](docs/design/adr/0005-系统页面与本地显示电源控制.md)；[实施计划](docs/superpowers/plans/2027-01-01-launcher-system-pages.md)）。核心 schema v3、`core_board` 共享 I²C、`core_power`（AXP2101 最小关机/重启）、App Shell SYSTEM 三态/返回目标、Shell UI/左右 32px 手势/熄屏唤醒/本地控制、共享字体 223→275 字形已落地（提交 `cf8afbc`/`96dd71c`/`6950496`/`ce4b7e0`/`2bad24c`）；主机 CTest **34/34**、ASan/UBSan **34/34**、Python **47**；最终干净固件 sha256 `ba67db252f35b148092295309625f68680db1eeb0d3d1e63ebdb8ee9c30ca0cf`、2,315,488 字节/`0x2354e0`（factory 余量 63%）、DIRAM 261297/341760（76.46%）；16 张真机视觉矩阵与真实触摸清单经用户确认，50 次熄屏/唤醒 + 150 次前台切换资源压力无异常；干净固件重启并由用户确认 Today/启动器/系统页面正常。R3：临时 framebuffer 采集曾占满并损坏历史遗留孤儿簇的 `/data`，经用户批准仅格式化 data 分区（NVS/WiFi 保留），格式化后天气缓存写入恢复。`T-INT-SHELL-01`/`T-INT-APPSWITCH-01` implemented；`T-TODAY-09/10/11/13`、`T-INT-UI-01` 仍部分/未完成；控制面/管理中心/`core_log`/深睡/CPU 功耗未实现。
>
> **此前阶段（Today，2027-01-01）：Today 验收收口已完成**：保留底部两根竖分隔线；单位迁入标签（`湿度 %`/`Humidity %`、`风速 km/h`/`Wind km/h`/`Wind mph`），湿度/风速数值只留数字；新增私有 34px 温度字体 `today_value_34`（字体 8→9）；安全圆几何/极端文本/分隔线由主机几何回归与 16 张真机矩阵验证（用户确认视觉验收）；100 次 Today 激活/停用 + 10 次临时失败 APP 回退、清 WiFi 凭据离线重启/恢复、30 分钟配置/天气长跑完成；主机 CTest 31/31、ASan/UBSan 31/31、Python 47、门禁 5/5；最终干净固件 sha256 `f688b05fdebb00edd337aade94e6996e261ab390d23ca9a34f391bceae2d5861`、未擦除 NVS/data、镜像 1,819,200 字节 / `0x1bc240`（factory 余量 71%）、DIRAM `261185/341760`（76.42%）、`objects=42`、`ui stack_hwm=1220–1304`、`heap_free=6,212,412–6,216,884`、`psram_free=6,160,892`、`weather stack_hwm=3224–3496`；`T-TODAY-08/12/15` 已 implemented，`T-TODAY-09/10/11/13` 仍 planned/部分（启动器/系统页面、控制面/管理中心、完整离线、CPU/功耗未完成）。用户确认干净默认页面正常；下一任务为启动器/系统页面与 APP 切换。计划见 [Today 验收收口](docs/superpowers/plans/2027-01-01-today-acceptance-closure.md)。
>
> **此前阶段（2026-12-31）：天气 IP 自动定位（`weather_location_mode=auto_ip|manual`，核心 schema 2）已实现并通过主机与 ESP32-S3 部分真机验证（2026-12-31）**：自动定位/手动覆盖/恢复自动/`auto_location` 缓存跨重启已验；`ipwho.is` 交叉签名链通过启用 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y` 校验；主机 CTest 31/31、ASan/UBSan 31/31、Python 46；最终干净固件 sha256 `e2745414d3889c7606563e7db4e235cd35b9069ada0f3913ab1e6c53cab2117b`、未擦除 NVS/data、镜像 `0x1bcb90`/1,821,584 字节（factory 余量 71%）、DIRAM `261185/341760`（76.42%）、Today `objects=42`；用户确认 Today 未配置位置时直接显示天气、湿度、风速和位置名（真实自动位置/IP/响应不提交）。未验证：自动定位失败/超时/TLS 负向/HTTP 429/断网/时间无效等待/退避的设备路径、完整离线矩阵与长跑；仍无 GPS/GNSS 或 WiFi BSSID 定位；`ipwho.is` 免费层限额/条款需复核。详见 [天气 IP 自动定位计划](docs/superpowers/plans/2026-12-31-weather-auto-location.md) 与 [07 §4](docs/design/07-测试与验收规范.md)。
>
> **此前批次状态（Today，2026-12-31）：Today 原生 APP 已实现并通过主机与 ESP32-S3 部分真机验证（2026-12-31；CTest 31/31、ASan/UBSan 31/31、Python 46；最终干净固件 sha256 `86f9831919b13f389c4190779e36ed43f9671238a1928f9583ee88a3a25f8d5d`、未擦除 NVS/data；镜像 `0x1bb1b0`/factory 余量 71%、DIRAM `261073/341760`（76.39%）、`objects=42`；真实 Open-Meteo 天气、四种样式/秒/农历、语言/单位/天气开关/位置清除与恢复默认自测成功、无 panic/WDT/错误；修复 CO5300 RGB565 字节序并校准 Today 私有字体/矢量天气图标后用户确认光滑清晰、最终默认页面正常。未验证/未实现：启动器/系统页面 UI、控制面/管理中心、`core_log`、Custom/Nomi/AI，完整 Today 视觉/交互/管理中心/离线/生命周期/长跑性能验收与 2d-b 断电注入；`T-TODAY-08..13/15` 仍 planned，`T-INT-UI-01` 等仍部分覆盖。全分支评审/合并/CI 与结果见 Today 计划）。**
>
> **此前批次状态（4c）：`core_weather` 已按计划完成实现并通过主机与 ESP32-S3 真机验证（2026-12-31；CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；最终干净固件 `4e1b578`、未擦除 NVS/data；目标镜像 1,789,920 字节 / 0x1b4fe0、factory 余量 0x44b020/72%、DIRAM 260,913/341,760（76.34%）；Open-Meteo 与腾讯（BigDataCloud 反查 + wis.qq.com）真实抓取、8 KiB 缓存跨重启、默认位置不请求、干净启动/重启均已验证；`weather` 任务栈高水位 2628/8192（抓取后）、TWDT 全局由 5 s 校准为 15 s 并喂狗；无 panic/WDT/错误。未验证：auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/定时刷新/退避/手动刷新合并设备路径；（4c 时点记录；Today 已由后续计划实现，见上方当前状态）控制面、`core_log`、管理中心、启动器/系统页面与 2d-b 仍未实现。** 之前批次已完成：框架主机校验基础、`core_storage`/`core_config`、2d-a 目标存储、3a/3b App SDK/App Shell/`core_ui` 作用域、3c 目标 UI 运行时、3d/3e Nocturne 主题字体与共享 UI Kit（3e 最终固件 `075b1ce`）、4a `core_time`（固件 `d6bc388`，CTest 22/22、镜像 0x103110/余量 83.13%）、4b `core_net`（固件 `73d29ac`，CTest 25/25、镜像 0x1b0170/余量 72%、DIRAM 71.05%）；数值详见 07 §4 与计划列表。Today 已由后续计划实现；下一步继续 Custom/Nomi APP/AI、控制面、管理中心与 `core_log`，并补齐 Today 验收项。已建立 [docs/design/](docs/design/README.md) 工程规格 v0.1（待评审）与 Today [设计与实现状态](docs/apps/today/README.md)；[开发流程与设计同步规范](docs/design/09-开发流程与设计同步规范.md)与[自动化门禁设计](docs/design/10-自动化门禁与追溯设计.md)已落地门禁脚本、脚本测试、聚合入口、追溯表与 CI。已知 2c 远端 `host-tests` CI 构建失败按用户要求未处理（本地主机测试 31/31、设计门禁通过）。各批次计划与结果见下方编号列表。
>
> 旧项目代码只保存在本机作为行为参考，不属于本仓库；不保留旧版兼容适配层，也不保留旧格式兼容。

## 从这里开始

1. [docs/CONTEXT_HANDOFF.md](docs/CONTEXT_HANDOFF.md) — 当前状态、决策与下一步。
2. [docs/design/README.md](docs/design/README.md) — **工程规格**：系统架构与线程、App 框架/SDK、Core 接口、控制面协议、数据与存储格式、管理中心、测试验收；实现与评审以规格为准。
3. [docs/APP平台需求与架构设计.md](docs/APP平台需求与架构设计.md) — v0.8 产品需求与架构背景。
4. [docs/框架设计与首期实施计划.md](docs/框架设计与首期实施计划.md) — 先框架、先 Today 的阶段计划。
5. [docs/待实现APP与功能清单.md](docs/待实现APP与功能清单.md) — 其余 APP、功能和设计任务。
6. [docs/天气原生APP示例与执行流程.md](docs/天气原生APP示例与执行流程.md) — 原生模块结构示例。
7. [docs/apps/README.md](docs/apps/README.md) — APP 设计文档入口（每个 APP 一个目录；当前含 Today v1.0 设计/实现/验收状态）。
8. [docs/design/09-开发流程与设计同步规范.md](docs/design/09-开发流程与设计同步规范.md) · [docs/design/10-自动化门禁与追溯设计.md](docs/design/10-自动化门禁与追溯设计.md) — 开发流程、设计同步规则与自动化门禁设计；第一份实施计划见 [设计门禁计划](docs/superpowers/plans/2026-12-30-design-guardrails.md)（已完成；门禁脚本/测试/CI 配置已落地）。
9. [docs/superpowers/plans/2026-12-30-framework-host-config.md](docs/superpowers/plans/2026-12-30-framework-host-config.md) — **框架主机基础实施计划（已完成）**：`core_common` 错误码、`core_config` schema/单值校验、主机 C 测试与 `host-tests` CI 已落地；完整框架按计划 Scope 拆分为多份计划。
10. [docs/superpowers/plans/2026-12-30-core-storage-managed-files.md](docs/superpowers/plans/2026-12-30-core-storage-managed-files.md) — **core_storage 受管文件主机基础实施计划（已完成）**：受管文件原子写/恢复与可注入后端、主机 C 测试已落地；不含 ESP-IDF/NVS/FATFS、JSON/`core_config` 或公共存储 API。
11. [docs/superpowers/plans/2026-12-30-core-storage-followups.md](docs/superpowers/plans/2026-12-30-core-storage-followups.md) — **core_storage 受管文件评审遗留项修复计划（已完成）**：仅修复内部 sentinel、测试假后端标志语义与 03 错误优先级表述，不改变公开行为或范围。
12. [docs/superpowers/plans/2026-12-30-core-storage-public-api.md](docs/superpowers/plans/2026-12-30-core-storage-public-api.md) — **core_storage 公共 APP 文件 API 与路径/配额实施计划（已完成）**：03 §7.1 三个公共文件 API、app 注册/路径校验、配额与全局空间检查主机层与测试已落地；不含 ESP-IDF/FATFS/FreeRTOS 目标层、App SDK 封装或 JSON/core_config。
13. [docs/superpowers/plans/2026-12-31-core-config-json-persistence.md](docs/superpowers/plans/2026-12-31-core-config-json-persistence.md) — **core_config 注册、读取、patch 与 JSON/NVS 持久化实施计划（已完成）**：03 §5 核心/APP 配置主机层、cJSON v1.7.19 编解码、NVS 门面与受管 `config.json` 辅助；不含真实目标后端、`nomi.apps-state`、控制面、App SDK 或并发锁。
14. [docs/superpowers/plans/2026-12-31-esp-idf-target-storage.md](docs/superpowers/plans/2026-12-31-esp-idf-target-storage.md) — **ESP-IDF 6.0.2 目标启动与 NVS/FATFS 后端计划（2d-a，已按 `executing-plans` 完成，2026-12-31）**：目标工程/分区、真实 NVS/FATFS 后端、临时目标自测固件、真实 ESP32-S3 首次格式化/受管恢复/重启持久化验证；不含 UI/App Shell/网络/控制面、物理写入中断电注入（2d-b 待另行计划/夹具）或产品 APP。
15. [docs/superpowers/plans/2026-12-31-app-sdk-shell-host.md](docs/superpowers/plans/2026-12-31-app-sdk-shell-host.md) — **App SDK / Registry / App Shell 生命周期主机层计划（3a，已按 `executing-plans` 完成，2026-12-31）**：App SDK 封装、Descriptor 静态校验、有效 Registry、生命周期/切换/回退、`nomi.apps-state` 持久化、启用/排序与 `on_config` 派发的主机可测层；CTest 16/16、目标构建通过；不含 LVGL/`core_ui`、UI 任务/作用域、动作执行、控制面、产品 APP 或目标固件接线，无新增设备验证。
16. [docs/superpowers/plans/2026-12-31-core-ui-scope-host.md](docs/superpowers/plans/2026-12-31-core-ui-scope-host.md) — **core_ui 作用域/队列与 App Shell UI 投递主机层计划（3b，已按 `executing-plans` 完成，2026-12-31）**：有界 32 项作用域队列、UI 任务身份、`app_post_ui`、App Shell 作用域生命周期与 `on_config` UI 派发/合并；不含 LVGL/显示/主题控件/`app_ctx_root`/目标 App Shell 接线或设备验证。
17. [docs/superpowers/plans/2026-12-31-target-ui-runtime-device.md](docs/superpowers/plans/2026-12-31-target-ui-runtime-device.md) — **目标 UI 运行时、App Shell 接线与设备首次运行验证计划（3c，已按 `executing-plans` 完成并真机验证，2026-12-31）**：真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 触摸、`core_ui_screen_info`/根容器、`app_ctx_root`、目标 App Shell 接线与最小 `smoke` 测试 APP；已在 ESP32-S3 设备刷写并验证启动/显示/触摸/`on_config`/重启恢复（固件 `0d122ca`，未擦除 NVS/data；用户确认屏幕与触摸正常）；不含主题/字体/UI Kit、Today、网络/时间/天气、动作/控制面。
18. [docs/superpowers/plans/2026-12-31-ui-theme-kit.md](docs/superpowers/plans/2026-12-31-ui-theme-kit.md) — **主题/字体/颜色与共享 UI Kit（v1）计划（3d，已按 `executing-plans` 完成并真机验证，2026-12-31）**：固定 Classic AMOLED 主题（`core_ui_font`/`core_ui_color`）、Noto Sans SC（OFL-1.1）字体子集与字形覆盖、`nomi/ui_theme.h`/`nomi/ui_widgets.h` v1 控件（label/button/card/list/progress ring/status）、`smoke` 中文主题 gallery 与设备验收；不含 Today/启动器/系统页面/网络控制面。
19. [docs/superpowers/plans/2026-12-31-ui-visual-refinement.md](docs/superpowers/plans/2026-12-31-ui-visual-refinement.md) — **视觉体系精修计划（3e，已按 `executing-plans` 完成并真机验证，2026-12-31）**：Nocturne 12 色固定深色主题（WCAG 对比度测试）、Noto Sans SC 8bpp/kerning/400-500-600 三字重与 36/22/16/14 字号、v1 控件视觉重设计（含 READY）、`smoke` 圆屏 gallery 重排；固件 `075b1ce`，目标镜像 0xf2460/余量 84.23%；用户反馈“先目前这样……继续下一轮计划”，保留当前视觉继续后续，Today 设计保留并按设计实现。
20. [docs/superpowers/plans/2026-12-31-core-time.md](docs/superpowers/plans/2026-12-31-core-time.md) — **core_time 计划（4a，已按 `executing-plans` 完成实现并真机验证，2026-12-31）**：`nomi/time.h` 本地时间/状态/农历/同步 API、纯 C 公历/时区、1900–2100 农历/干支静态表、线程安全状态机/限流、`core_config` 时区绑定、SNTP/esp_timer 目标适配（网络就绪门控）、`app_sdk` 转出 `nomi/time.h`；CTest 22/22、ASan/UBSan 22/22、Python 45、门禁 5/5；目标镜像 1061136 字节/0x103110、余量 83.13%、DIRAM 60.7%；固件 `d6bc388`（未擦除 NVS/data）启动/重启 `valid=0 synced=0 state=0`、`smoke` 正常、无 panic/WDT/错误；真实 SNTP 成功/网络恢复留 4b `core_net`。
21. [docs/superpowers/plans/2026-12-31-core-net.md](docs/superpowers/plans/2026-12-31-core-net.md) — **core_net 计划（4b，已按 `executing-plans` 完成实现并完成真机联网部分验证，2026-12-31）**：`nomi/net.h`、WiFi STA 状态机/有界退避、凭据内部 API（仅写 ESP-IDF WiFi 配置存储、不回显密码）、受控 HTTPS GET（证书包校验/禁重定向/超时/大小限制）、网络就绪唤醒 4a SNTP 与竞态加固；CTest 25/25、ASan/UBSan 25/25、Python 45、门禁 5/5；目标镜像 1769840 字节/0x1b0170、余量 72%、DIRAM 71.05%；真机（固件 `73d29ac`，未擦除 NVS/data）验证无凭据/持久化凭据、GOT_IP、SNTP 成功、HTTPS 200（临时 example.com 端点）、清除/重写凭据与重启自动重连；错误密码/TLS 负向/超时竞态/断网恢复未验；不含 `core_weather`/控制面/APP UI。
22. [docs/superpowers/plans/2026-12-31-core-weather.md](docs/superpowers/plans/2026-12-31-core-weather.md) — **core_weather 计划（4c，已按 `executing-plans` 完成实现并经主机与 ESP32-S3 真机验证，2026-12-31）**：`nomi/weather.h`、`components/core_weather`、8 KiB 缓存/位置匹配、Open-Meteo + 腾讯（BigDataCloud 反查省市 + `wis.qq.com`，无密钥）/auto 回退、刷新/1-5-15 分钟退避、订阅/scope 取消与清理、`app_sdk` 天气 wrapper、目标 `weather` 任务 8192/3/0 与 `app_main` 天气启动前移；CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；目标镜像 1,789,920 字节/0x1b4fe0、余量 72%、DIRAM 260,913/341,760（76.34%）；固件 `4e1b578`（未擦除 NVS/data）真机验证 Open-Meteo/腾讯、8 KiB 缓存跨重启、默认位置不请求、干净启动/重启无 panic/WDT/错误；`weather` 栈高水位 2628/8192，TWDT 5 s→15 s 校准；未验 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/刷新退避设备路径；不含 Today UI/控制面/`core_log`。
23. [docs/superpowers/plans/2026-12-31-today-app.md](docs/superpowers/plans/2026-12-31-today-app.md) — **Today 原生 APP 计划（已按 `executing-plans` 实现并经主机与 ESP32-S3 部分真机验证，2026-12-31）**：`components/apps/today`（纯 C 模型/设置 schema、LVGL 视图、Descriptor/生命周期/1 Hz timer/天气订阅、8 个私有字体、14 种矢量天气图标）、核心天气快照 `has_humidity`/`has_wind_speed`、目标只注册 Today、CO5300 RGB565 字节序修复；CTest 31/31、ASan/UBSan 31/31、Python 46；最终干净固件 sha256 `86f98319...`、镜像 `0x1bb1b0`/余量 71%、DIRAM 76.39%、`objects=42`；真机验证真实天气、四样式/秒/农历/语言/单位/天气开关/位置清除与默认持久化；启动器/系统页面、控制面/管理中心、`core_log`、完整视觉/离线/生命周期/长跑性能与 2d-b 未完成（T-TODAY-08..13/15 planned）。
24. [docs/superpowers/plans/2026-12-31-weather-auto-location.md](docs/superpowers/plans/2026-12-31-weather-auto-location.md) — **天气 IP 自动定位计划（已按 `executing-plans` 完成实现并经主机与 ESP32-S3 真机验证，2026-12-31）**：核心 schema 2 / `weather_location_mode`、ipwho.is HTTPS 解析（2048 字节上限/8 s 超时）、手动坐标覆盖、`auto_location` 缓存、`LOCATION_FAILED` 与 Today `定位失败` 字形、`sdkconfig.defaults` 交叉签名证书校验；CTest 31/31、ASan/UBSan 31/31、Python 46、门禁结果见计划 Execution Results；最终固件 sha256 `e2745414...`/镜像 `0x1bcb90`/余量 71%/DIRAM 76.42%/`objects=42`；用户确认未配置位置时 Today 直接显示天气、湿度、风速和位置名；自动定位失败/TLS 负向/429/断网/时间无效等待/退避设备路径与完整离线矩阵未验。
25. [docs/superpowers/plans/2027-01-01-today-acceptance-closure.md](docs/superpowers/plans/2027-01-01-today-acceptance-closure.md) — **Today 验收收口计划（已按 `executing-plans` 完成实现、真机/视觉/长跑验证与 fresh review，2027-01-01；0 Critical / 1 Important 文档已修复 / 4 Minor deferred）**：保留两根竖分隔线，单位迁入标签、数值只留数字，新增 34px 温度字体 `today_value_34`（字体 8→9），几何/极端文本/分隔线回归，16 张真机矩阵获用户确认；100 次激活/10 次失败回退、清 WiFi 凭据离线重启/恢复与 30 分钟长跑；最终干净固件见计划 Execution Results；`T-TODAY-08/12/15` implemented，09/10/11/13 仍 planned/部分。
26. [docs/superpowers/plans/2027-01-01-launcher-system-pages.md](docs/superpowers/plans/2027-01-01-launcher-system-pages.md) — **启动器/系统页面与本地控制首期计划（已按 `executing-plans` 完成实现、Task 6 真机验证、文档同步、fresh review（0 Critical/3 Important 均已修复文档/6 Minor 中 1 deferred）、ff-only 合并到 `main` `c900188` 与 CI 记录，2027-01-01）**：7 个任务覆盖核心配置 v3、共享 I²C/显示控制、`core_power`/AXP2101、Shell 三态与启动/返回、Shell UI/手势/熄屏/本地控制、临时多 APP 真机验证与干净固件、文档/全量验证/fresh review/合并/CI；设计见 [12](docs/design/12-启动器与系统页面与本地控制设计.md)。

项目与产品统一称 **Nomi Display**（仓库 `nomi-display`）。计划中的原生 APP 为 Today、Custom、**Nomi APP**（表情/状态机，内部 id `nomi`）与 AI（原 Voice 改名）。旧项目仅作本机行为参考。

## 当前方向

- APP 是编译进固件的原生 C 模块；不使用 Lua、`.dapp`、运行期 APP 安装器或应用商店。
- 稳定的 App Shell、App Descriptor/SDK 和共享核心服务。
- 优先原生 APP：**Today、Custom（自定义）、Nomi APP、AI**。先做框架，再先完成 Today 来验证框架。
- 管理中心负责配置、动作、状态和固件刷写；不在管理中心运行 APP 后端。
- 设备运行时独立于管理中心；APP 配置仍在管理中心编辑。
- AI APP 由设备直接调用 DeepSeek，Key 由核心服务持有；唤醒启用时保持常开监听并暂停自动深睡。
- Bambu 已移出范围。

## 仓库规则

- 绝不提交私钥、令牌、密码、`.env` 文件、凭据、本机配置或构建产物。见 `.gitignore`。
- 当前已落地设计文档、设计门禁脚本/测试/CI 配置与追溯表、主机层框架代码、ESP-IDF 目标固件（App Shell、Nocturne UI、`core_time`、`core_net` WiFi/HTTPS 与 SNTP 接线、`core_weather` 设备直连天气/缓存/刷新/订阅，以及首个产品 APP Today；`smoke` 测试组件保留但不注册），没有复制旧实现代码；Today 与 Shell 首期已完成实现与部分真机验证，动作/控制面、管理中心、Custom/Nomi/AI 尚未实现，Today 完整验收项仍待补齐。
- 每个经过验证的代码或文档改动都应提交并推送到 `main`。
- 完整历史对话记录、历史硬件/装配资料只保存在本机，不进入这个公开仓库。

## 许可证

GPL-3.0。见 [LICENSE](LICENSE)。

`components/cjson/` 包含按 MIT 许可证引入的 vendored cJSON v1.7.19（见该目录 `README.md` 与 `LICENSE`）。
