# Nomi Display — 代理工作规范

在改动前先阅读 [docs/CONTEXT_HANDOFF.md](docs/CONTEXT_HANDOFF.md)、[docs/design/README.md](docs/design/README.md) 及其链接的设计/规格文档。

## 当前阶段

- **当前状态（2026-12-31）：Today 原生 APP 已实现并通过主机与 ESP32-S3 部分真机验证**（`components/apps/today` 纯 C 模型/设置 schema、LVGL 视图、Descriptor/生命周期/1 Hz timer/天气订阅、8 个私有字体与 14 种矢量天气图标；核心天气快照 `has_humidity`/`has_wind_speed`；`main/app_registry.c` 仅登记 `today_app`，`smoke` 不注册、`main/target_selfcheck.c` 删除；修复 `core_ui` CO5300 QSPI RGB565 线上字节序）。最终干净固件 sha256 `86f9831919b13f389c4190779e36ed43f9671238a1928f9583ee88a3a25f8d5d`、未擦除 NVS/data、镜像 `0x1bb1b0`/factory 余量 71%、DIRAM `261073/341760`（76.39%）、`objects=42`；主机 CTest **31/31**、ASan/UBSan **31/31**、Python **46**；真机临时自测验证真实 Open-Meteo、样式/秒/农历/语言/单位/天气开关/位置清除与恢复默认，无 panic/WDT/错误；修复后用户确认字体/图标光滑清晰、默认 Today 页面正常。**仍未实现/未验收**：启动器/系统页面 UI、控制面、管理中心、`core_log`、动作线程、Custom/Nomi/AI；Today 完整视觉/交互/管理中心/离线/生命周期/长跑性能矩阵、`T-TODAY-08..13/15`（planned）与 `T-INT-UI-01` 等（部分覆盖）；详细逐项状态见 `docs/apps/today/验收与测试.md`、`docs/design/traceability/today.csv` 与 `docs/design/07-测试与验收规范.md` §4。后续在用户确认新计划前不要开始其它 APP/控制面/管理中心实现。
- **此前阶段（4c）状态：产品固件（网络/控制面/管理中心/产品 APP）当时仍为设计/计划阶段；框架主机校验基础、`core_storage`/`core_config` 主机层、2d-a 目标存储与真机自测、3a App SDK/Registry/App Shell 生命周期、3b core_ui 作用域/UI 投递主机层、3c 目标 UI 运行时/App Shell 接线（真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 触摸 + `smoke` 测试 APP，已在 ESP32-S3 真机验证）、3d/3e Nocturne 主题字体与共享 UI Kit（最终固件 `075b1ce`）、4a `core_time`（固件 `d6bc388`）、4b `core_net`（固件 `73d29ac`，本地测试 WiFi 联网部分验证）以及 4c `core_weather`（设备直连天气、8 KiB 缓存、刷新/退避、订阅、`app_sdk` 天气 wrapper、`weather` 任务与 TWDT 15 s 校准）已完成并验证（2026-12-31）；**4c 最新验证（`4e1b578`，未擦除 NVS/data）**：主机 CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；目标镜像 1,789,920 字节/0x1b4fe0、余量约 72%、DIRAM 260,913/341,760（76.34%）；真机 Open-Meteo 与腾讯（BigDataCloud 反查 + `wis.qq.com`）抓取成功，缓存跨重启，默认位置不请求，干净固件启动/重启无 panic/WDT/错误；`weather` 栈高水位 2628/8192（抓取后）；未验证 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/定时刷新/退避/手动刷新合并设备路径。** 在用户明确批准对应计划之前，不要开始其它固件、管理中心或产品 APP 代码；4c 当时尚未实现启动器/系统页面 UI、Today/产品 APP、动作/控制面、`core_log`、完整并发压力与 2d-b 断电注入（Today 已由后续计划实现，见上方当前状态）。
- 工程实现与评审以 `docs/design/` 的规格为准；规格 v0.1 为设计基线，待用户评审/冻结。规格变更需同步更新对应版本、ADR 与测试条款，不静默偏离。
- 批准后的下一步：框架与原生 **Today** APP 已实现并部分验证；后续按用户确认的新计划推进 today 验收缺口（启动器/系统页面/控制面/管理中心/完整设备验收）与 Custom、Nomi APP、AI。
- 第一份实施计划 [设计门禁与追溯基础](docs/superpowers/plans/2026-12-30-design-guardrails.md) 已按 `executing-plans` 完成（2026-12-30）；后续子计划未经用户确认前，不得开始对应实现。
- [框架主机基础](docs/superpowers/plans/2026-12-30-framework-host-config.md) 计划**已按 `executing-plans` 完成（2026-12-30）**：主机可测的 `core_common`/`core_config` schema 与单值校验基础、`tests/host` C 测试和 `host-tests` CI 已落地，主机 CTest 与设计门禁已验证；目标板/ESP-IDF 构建不在该计划范围。其它子计划未经确认不得执行。
- [core_storage 受管文件](docs/superpowers/plans/2026-12-30-core-storage-managed-files.md) 计划**已按 `executing-plans` 完成（2026-12-30）**：主机可测的受管文件原子写/恢复内部层、可注入后端与 `tests/host` 故障注入测试已落地，主机 CTest 与设计门禁已验证；不含 ESP-IDF/NVS/FATFS、JSON/`core_config`、公共存储 API 或恢复日志。其它子计划未经确认不得执行。
- [core_storage 受管文件评审遗留项修复](docs/superpowers/plans/2026-12-30-core-storage-followups.md) 计划**已按 `executing-plans` 完成（2026-12-30）**：只修复内部 sentinel、测试假后端标志语义与 03 错误优先级表述，不改变公开行为或目标范围。
- [core_storage 公共 APP 文件 API 与路径/配额](docs/superpowers/plans/2026-12-30-core-storage-public-api.md) 计划**已按 `executing-plans` 完成（2026-12-30）**：03 §7.1 三个公共文件 API、路径隔离、app 注册检查、配额与全局空间检查主机层与 C 测试已落地，主机 CTest 与设计门禁已验证；不含目标 FATFS/FreeRTOS、App SDK 封装或 JSON/`core_config`。其它子计划未经确认不得执行。
- [core_config 注册、读取、patch 与 JSON/NVS 持久化](docs/superpowers/plans/2026-12-31-core-config-json-persistence.md) 计划**已按 `executing-plans` 完成（2026-12-31）**：03 §5 核心/APP 配置主机层、cJSON v1.7.19 编解码、NVS 门面与受管 `config.json` 辅助；不含真实目标后端、`nomi.apps-state`、控制面、App SDK 或并发锁。其它子计划未经确认不得执行。
- [ESP-IDF 6.0.2 目标启动与 NVS/FATFS 后端（2d-a）](docs/superpowers/plans/2026-12-31-esp-idf-target-storage.md) 计划**已按 `executing-plans` 完成（2026-12-31）并在真实 ESP32-S3 设备验证**：目标工程/分区、真实 NVS/FATFS 后端、临时目标自测固件、首次空白格式化、受管恢复、高版本只读与两阶段重启持久化；whole-branch 评审 0 Critical / 2 Important（`dir_stats` 的 `readdir` 错误传播与片上自测 APP 配置断言）均已修复并真机复验（主机 CTest 11/11、ASan/UBSan 11/11、Python 43、目标构建成功，应用 0x41110 字节/factory 余量 96%；详见计划 Execution Results 与 07 §4）；不含 UI/App Shell/网络/控制面、物理写入中断电注入（2d-b 需另行确认计划/夹具）或产品 APP。2c 远端 `host-tests` CI 构建失败按用户指示保持未处理，`design-guards` 通过。
- [App SDK / Registry / App Shell 生命周期主机层（3a）](docs/superpowers/plans/2026-12-31-app-sdk-shell-host.md) 计划**已按 `executing-plans` 完成（2026-12-31）**：App SDK 封装、Descriptor 静态校验、有效 Registry、生命周期/切换/回退、`nomi.apps-state` 持久化、启用/排序与 `on_config` 派发的主机层（主机 CTest 16/16、ASan/UBSan 16/16、Python 43、目标构建成功 0x41100 字节/factory 余量 96%）；**未接入目标 App Shell 启动、无新增设备验证**；whole-branch 评审 0 Critical / 2 Important（configure 停用活动 APP、start 失败重试/重复 configure-start 复用注册与单 listener）均已修复并回归（提交 `3982e78`）；不含 LVGL/`core_ui`、UI 任务/作用域、动作执行、控制面、产品 APP 或目标固件接线，并发锁与 `core_log` 日志待后续；详见计划 Execution Results 与 07 §4。
- [目标 UI 运行时、App Shell 接线与设备首次运行验证（3c）](docs/superpowers/plans/2026-12-31-target-ui-runtime-device.md) 计划**已按 `executing-plans` 完成（2026-12-31）并在 ESP32-S3 真机验证**：真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 I²C 触摸、`core_ui_screen_info`/根容器、`app_ctx_root`、目标 App Shell 接线与最小 `smoke` 测试 APP；主机 CTest 17/17、ASan/UBSan 17/17、Python 43、门禁 5/5；目标镜像 0xa9500/余量 89%，DIRAM 60.39%；设备固件 `0d122ca`（未擦除 NVS/data）；启动/显示/触摸/配置 `on_config`/`nomi.apps-state` 当前 APP 重启恢复均已验证并由用户目视/触摸确认；不含主题/字体/UI Kit、Today、启动器/系统页面 UI、网络/时间/天气、动作/控制面、`core_log`、完整并发压力与 2d-b 断电注入。
- [主题/字体/颜色与共享 UI Kit（v1）（3d）](docs/superpowers/plans/2026-12-31-ui-theme-kit.md) 计划**已按 `executing-plans` 完成（2026-12-31）并在 ESP32-S3 真机验证**：固定 Classic AMOLED 主题（`core_ui_font`/`core_ui_color`，`nomi/ui.h` 保持 LVGL-free，新增 `nomi/ui_theme.h`/`nomi/ui_widgets.h`）、Noto Sans SC（OFL-1.1）字体子集/字形覆盖、v1 控件（label/button/card/list/progress ring/status）与 `smoke` 中文 gallery；主机 CTest 18/18、ASan/UBSan 18/18、Python 44、门禁 5/5；目标镜像 0xc1520/余量 87%，DIRAM 60.39%；设备固件 `4993e51`（未擦除 NVS/data）；中文/主题/控件/触摸由用户确认与串口日志佐证；不含 Today、启动器/系统页面 UI、网络/控制面或 2d-b。
- [视觉体系精修：Nocturne 主题、精细字体与 UI Kit 重设计（3e）](docs/superpowers/plans/2026-12-31-ui-visual-refinement.md) 计划**已按 `executing-plans` 完成实现（2026-12-31）并在 ESP32-S3 真机验证**：3d 的 8 色/4bpp 基线精修为 12 色 Nocturne 深色体系（12 色 WCAG 对比度测试）、Noto Sans SC 8bpp/kerning/400-500-600 三字重（36/22/16/14，`title_22`/`h1_36` 取代旧字体）、按钮/卡片/进度环/状态视觉重设计（新增 READY，ERROR=DANGER）与 `smoke` 圆屏 gallery 重排；主机 CTest 18/18、ASan/UBSan 18/18、Python 45、门禁 5/5；目标镜像 992352 字节/0xf2460、factory 余量 84.23%、DIRAM 60.39%；最终固件 `075b1ce`（评审修复版，未擦除 NVS/data）重新刷写并复验启动/重启；触摸计数=1 记录于评审修复前 `326545b`（触摸路径未改）、无 panic/WDT/错误；用户反馈“先目前这样……继续下一轮计划”，保留当前视觉继续后续；Today 现有设计保留、后续按其设计实现；不含 Today/启动器/系统页面/网络/控制面或 2d-b。
- [core_time：本地时间、农历与时区/SNTP 服务（4a）](docs/superpowers/plans/2026-12-31-core-time.md) 计划**已按 `executing-plans` 完成实现（2026-12-31）并在 ESP32-S3 真机验证**：新增 `nomi/time.h` 与 `components/core_time`（纯 C 公历/时区、农历 1899–2100 静态表/干支/生肖、线程安全 SNTP 状态机/60s 限流/RTC 保留、`core_config` 时区绑定、SNTP/esp_timer 目标适配、`app_sdk` 转出 `nomi/time.h`）；主机 CTest 22/22、ASan/UBSan 22/22、Python 45、门禁 5/5；目标镜像 1061136 字节/0x103110、余量 83.13%、DIRAM 60.7%；固件 `d6bc388`（未擦除 NVS/data）启动/重启验证 `nomi.time: timezone=Asia/Shanghai valid=0 synced=0 state=0`、`smoke`/App Shell 正常、无 panic/WDT/错误；**真机发现无 TCP/IP 时调用 `esp_sntp_init()` 会触发 lwIP `tcpip_callback` 断言，已门禁为 network-ready 后由 4b `core_net` 唤醒**；真实 SNTP 成功/失败/网络恢复留 4b，`T-INT-TIME-01` 仍 planned/部分；不含 core_net/WiFi/HTTP/core_weather/Today UI。
- [core_net：WiFi STA、网络状态与受控 HTTPS 客户端（4b）](docs/superpowers/plans/2026-12-31-core-net.md) 计划**已按 `executing-plans` 完成实现（2026-12-31）并在 ESP32-S3 真机完成本地测试 WiFi 联网部分验证**：新增 `nomi/net.h` 与 `components/core_net`（WiFi STA 状态机/有界退避、凭据内部 API 写 ESP-IDF WiFi 存储且不回显密码、受控 HTTPS GET 证书包校验/禁重定向/超时/大小限制、网络事件唤醒 4a SNTP 并加固超时/成功与断网切换竞态）；主机 CTest 25/25、ASan/UBSan 25/25、Python 45、门禁 5/5；目标镜像 1769840 字节/0x1b0170、余量 72%、DIRAM 242833/341760（71.05%）；固件 `73d29ac`（未擦除 NVS/data）无凭据 `configured=0`、持久化凭据 `configured=1` 自动重连、SNTP 成功（`valid=1 synced=1`）、临时 HTTPS 200（example.com 端点）、清除凭据保留 RTC 有效时间且 `synced=false`、重写凭据重连/60s 限流后重新同步已验；错误密码/TLS 负向/超时竞态/AP 不可达与真实断网恢复未验；**不含 core_weather/控制面/Today/APP UI，`app_sdk` 不转出 net.h**；凭据不提交/不打印。
- [core_weather：设备直连天气、缓存、刷新与订阅（4c）](docs/superpowers/plans/2026-12-31-core-weather.md) 计划**已按 `executing-plans` 完成实现并在 ESP32-S3 真机完成部分验证（2026-12-31）**：新增 `nomi/weather.h`/`components/core_weather`（Open-Meteo 与腾讯 `wis.qq.com`、BigDataCloud 反查省市、auto 回退、8 KiB `/data/weather/cache.json` 受管读写、位置容差/缓存失效、刷新与 1/5/15 分钟退避、订阅与 scope 生命周期、`app_sdk` 天气 wrapper、目标 `weather` 任务 8192/3/0、`app_main` 启动前移到 UI 前）；主机 CTest 30/30、ASan/UBSan 30/30、Python 45、门禁 5/5；目标镜像 1,789,920 字节/0x1b4fe0、余量约 72%、DIRAM 260,913/341,760（76.34%）；固件 `4e1b578`（未擦除 NVS/data）真机验证 Open-Meteo/腾讯、缓存跨重启、默认位置不请求、干净启动/重启无 panic/WDT/错误；`weather` 栈高水位 2628/8192；TWDT 全局由 5 s 校准为 15 s（Open-Meteo TLS 约 8.6 s）并喂狗，panic 未启用；未验 auto 真实回退/强制 provider 失败/TLS 负向/错误密码/断网/时间无效等待/刷新退避设备路径；不含 Today UI/控制面/`core_log`。
- [core_ui 作用域/队列与 App Shell UI 投递主机层（3b）](docs/superpowers/plans/2026-12-31-core-ui-scope-host.md) 计划**已按 `executing-plans` 完成（2026-12-31）**：主机 CTest 17/17、ASan/UBSan 17/17、Python 43、目标构建成功 0x41100 字节/96% 余量；**未接入目标 App Shell/无新增设备验证**；有界 32 项作用域队列、UI 任务身份/端口、`app_post_ui`、App Shell 作用域生命周期与 `on_config` UI 派发/合并；whole-branch 评审 0 Critical / 1 Important（作用域句柄 ABA 改为单调 token）已修复（`767f09e`）；不含 LVGL/显示/主题控件/`app_ctx_root`/目标 App Shell 接线或设备验证。

- [Today 原生 APP](docs/superpowers/plans/2026-12-31-today-app.md) 计划**已按 `executing-plans` 完成实现（2026-12-31）并经主机与 ESP32-S3 部分真机验证**：`components/apps/today`（模型/设置 schema/LVGL 视图/Descriptor/生命周期/1 Hz timer/天气订阅、8 个私有 8bpp 字体、14 种 44px 矢量天气图标）；核心 `core_weather_snapshot_t` 追加 `has_humidity`/`has_wind_speed`；`main/app_registry.c` 只登记 Today（smoke 保留不注册、`target_selfcheck.c` 删除）；`core_ui` 修复 CO5300 QSPI RGB565 wire order（flush `bswap16`）。主机 CTest 31/31、ASan/UBSan 31/31、Python 46、门禁 5/5（Task 7 复跑）；最终干净固件 sha256 `86f98319...`、镜像 `0x1bb1b0`/余量 71%、DIRAM 76.39%、`objects=42`；设备 `/dev/cu.usbmodem1101` 未擦除 NVS/data，临时自测验证真实 Open-Meteo、四样式、秒/农历、语言、单位、天气开关、位置清除与恢复默认，最终启动/重启 `activate ... objects=42`、`restored current=today`、`SNTP sync ok`、无 panic/WDT/错误；用户确认字体/图标光滑清晰与默认页面正常。未完成：启动器/系统页面 UI、控制面/管理中心、`core_log`、动作线程、Custom/Nomi/AI、完整 Today 视觉/交互/离线/生命周期/长跑性能与 2d-b；`T-TODAY-08..13/15` planned、`T-INT-UI-01` 等部分覆盖。详见计划 Execution Results、07 §4 与 `docs/design/traceability/today.csv`。

## 开发工作流（必须）

- 按 [09-开发流程与设计同步规范](docs/design/09-开发流程与设计同步规范.md) 执行：设计冻结/评审通过 → `writing-plans` 写计划到 `docs/superpowers/plans/` → **用户评审并确认计划** → `executing-plans`（用户已指定本地内联方式）→ 每个行为先 TDD → `verification-before-completion` → whole-branch review → 同步设计/ADR/测试/图 → 提交/合并。
- 未获用户对具体计划的评审确认，不开始对应实现；计划与规格冲突时按 09 的冲突分类与优先级处理，不静默偏离。
- **每次用户明确确认设计/计划/变更后**，先完成与该确认对应的必要验证，再创建并推送一次 git 提交（`main`）作为可回退版本点；确认状态必须体现在相关规则/状态文档中，不得创建空提交。
- **每个新行为/修复先写失败测试**：实际运行并观察 RED，再写最小实现达到 GREEN，跑全套回归；不得通过删除或放宽断言来让测试通过。例外仅限生成代码、一次性原型、配置文件等且需用户确认。
- **声称完成/通过/已修复之前**，必须在同轮运行完整验证命令、读取输出与退出码/失败数并据实报告；不得以“应该/上次通过/看起来没问题”代替。文档与图表改动也要有对应检查证据。
- 代码、API、协议、配置 schema、数据格式、依赖边界、UI 或图表变化，按 09 在同一变更范围内同步更新 `docs/design/`、`docs/apps/`、[07-测试与验收规范](docs/design/07-测试与验收规范.md)、追溯表、ADR 和原型/图表。
- 自动门禁按 [10-自动化门禁与追溯设计](docs/design/10-自动化门禁与追溯设计.md) 已落地基础脚本、脚本测试、聚合入口、追溯表与 CI 工作流；基础门禁不等于 07 全部检查，完整依赖矩阵、构建/契约、秘密扫描、资源与真机等仍按后续计划扩展。

## 框图与示意图

- 所有新增或重绘的框图、架构图、流程图、时序图、状态机图、数据流图等示意图，必须使用 **`fireworks-tech-graph`** 技能生成（交付 SVG + PNG）。
- 风格要求：**现代、简约、渐变浅色系（Nomi Soft Light）**；色板、字体、箭头语义、文件路径、导出与视觉自检要求见 [docs/design/08-图表样式规范.md](docs/design/08-图表样式规范.md)（**v1.0 已定稿**；色板/风格变更需用户确认）。
- 不使用 Mermaid、手绘位图或其他风格替代正式交付图；ASCII 仅作文字辅助。图表不得含密钥、真实用户数据或旧工作名。

## APP 设计文档

- 每个 APP 的功能、UI、交互、配置和验收设计放在单独目录 `docs/apps/<app_id>/`，入口 [docs/apps/README.md](docs/apps/README.md)；目录名与 Descriptor `id` 一致（`today`、`custom`、`nomi`、`ai`）。
- 每个已设计 APP 至少包含：`README.md`（入口/摘要/待确认）、`功能设计.md`、`UI设计.md`、`配置规范.md`、`验收与测试.md`；界面原型放在该 APP 的 `ui/`。
- APP 设计不得偏离 `docs/design/` 工程契约；需要新 Core 能力时先改规格并评审。配置仍由管理中心按 Descriptor schema 动态渲染，设备端不提供通用 APP 设置页。
- Today 设计与实现已完成（2026-12-31，部分真机验证）；后续优先补齐其验收缺口并按用户确认推进；Custom、Nomi APP、AI 在各自阶段再进行设计。

## 不可更改的项目决策

- APP 是编译进固件的原生 C 模块。不要重新引入 Lua、`.dapp`、运行期 APP 上传/安装、应用商店或单 APP 回滚。
- 低耦合来自独立模块、私有头文件、App SDK/核心 API 和构建依赖；不要增加跨 APP 私有头文件引用，也不要在核心中加入某个 APP 的专用分支。
- 旧项目代码仅作参考。不要复制旧实现代码或增加旧版兼容适配层。新工作从零开始。
- 管理中心只负责配置、动作、状态和固件刷写；它不是运行时依赖，也不执行 APP 代码。
- APP 配置在管理中心编辑。设备读取并应用已保存的配置，不提供通用 APP 设置页。
- 不要破坏用户隐私：仓库是公开的。绝不提交私钥、令牌、密码、`.env` 文件、本机凭据或历史对话记录。`.local-context/` 仅限本机，必须保持未提交。
- 每个经过验证的代码或文档改动都应提交并推送到 `main`。
- 除非文件明确要求其他语言，用户可见文档保持中文。
- 未经构建、测试并验证结果，不要声称实现完成。
