# Nomi Display

Nomi Display 的新项目仓库：面向 466×466 AMOLED 显示屏和 AI 助手、从零构建的 ESP32-S3 固件及可选管理中心。

> **当前状态：框架主机校验基础、`core_storage`/`core_config` 主机层、2d-a 目标存储（真实 NVS/FATFS，ESP32-S3 真机验证）、3a App SDK/Registry/App Shell 生命周期、3b `core_ui` 作用域/UI 投递主机层、3c 目标 UI 运行时/App Shell 接线（真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 I²C 触摸 + `smoke` 测试 APP）以及 3d 主题/字体/颜色与共享 UI Kit（固定 Classic 主题、Noto Sans SC OFL-1.1 字体子集、`nomi/ui_theme.h`/`nomi/ui_widgets.h` v1 控件、`smoke` 中文 gallery）已完成并在 ESP32-S3 真机验证。3d 固件 `4993e51`，未擦除 NVS/data；主机 CTest 18/18、ASan/UBSan 18/18、Python 44、目标镜像 0xc1520/余量 87%；用户确认中文/显示/触摸/重启恢复正常。** 启动器/系统页面 UI、Today/产品 APP、网络/时间/天气、动作/控制面、管理中心、`core_log` 与 2d-b 断电注入仍为设计/后续计划。已建立 [docs/design/](docs/design/README.md) 工程规格 v0.1（待评审）与首个 APP（Today）的 [功能/UI/配置/验收设计草案](docs/apps/today/README.md)（待评审）；已建立[开发流程与设计同步规范](docs/design/09-开发流程与设计同步规范.md)与[自动化门禁设计](docs/design/10-自动化门禁与追溯设计.md)，并按[首份实施计划](docs/superpowers/plans/2026-12-30-design-guardrails.md)落地了门禁脚本、脚本测试、聚合入口、追溯表与 CI 工作流。已按[框架主机基础计划](docs/superpowers/plans/2026-12-30-framework-host-config.md)完成主机可测的 `core_common`/`core_config` 校验基础与 C 测试（`tests/host`）；已按[core_storage 受管文件计划](docs/superpowers/plans/2026-12-30-core-storage-managed-files.md)完成主机可测的受管文件原子写/恢复内部层与故障注入测试（`tests/host`）；已按[core_storage 公共文件 API 计划](docs/superpowers/plans/2026-12-30-core-storage-public-api.md)完成 03 §7.1 的公共 APP 文件 API、app 注册/路径校验、配额与全局空间检查主机层及 C 测试（`tests/host`）；已按[core_config JSON/NVS 计划](docs/superpowers/plans/2026-12-31-core-config-json-persistence.md)完成 03 §5 的注册/读取/patch/listener、cJSON 编解码、NVS 门面与受管 `config.json` 主机层及 C 测试；已按[ESP-IDF 目标启动与 NVS/FATFS 后端计划（2d-a）](docs/superpowers/plans/2026-12-31-esp-idf-target-storage.md)完成目标工程/分区、真实 NVS/FATFS 适配器、临时自测固件与真机两阶段重启持久化验证（2d-a 设备镜像 0x41110 字节；3a 后目标构建 0x41100 字节，factory 余量 96%）；已按[App SDK/Registry/App Shell 主机层计划（3a）](docs/superpowers/plans/2026-12-31-app-sdk-shell-host.md)完成 App SDK 封装、Descriptor 校验、有效 Registry、生命周期/切换/回退、`nomi.apps-state`、启用/排序与 `on_config` 派发的主机层（CTest 16/16、ASan/UBSan 16/16）；已按[core_ui 作用域/UI 投递主机层计划（3b）](docs/superpowers/plans/2026-12-31-core-ui-scope-host.md)完成 `core_ui` 作用域/队列、`app_post_ui` 与 App Shell 作用域/`on_config` UI 派发（CTest 17/17、ASan/UBSan 17/17、目标构建 0x41100 字节）；已按[目标 UI 运行时、App Shell 接线与设备首次运行验证计划（3c）](docs/superpowers/plans/2026-12-31-target-ui-runtime-device.md)完成真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 I²C 触摸、`core_ui_screen_info`/根容器、`app_ctx_root`、目标 App Shell 接线与 `smoke` 测试 APP，并在 ESP32-S3 真机验证启动/显示/触摸/`on_config`/当前 APP 重启恢复（固件 `0d122ca`；主机 CTest 17/17、ASan/UBSan 17/17、目标镜像 0xa9500/余量 89%；未擦除 NVS/data）；**主题/字体/颜色与共享 UI Kit（v1）（3d）** 已按计划完成并在 ESP32-S3 真机验证（固定 Classic 主题/8 颜色/5 字体角色、Noto Sans SC OFL-1.1 字体子集与字形覆盖、`nomi/ui_theme.h`/`nomi/ui_widgets.h` v1 控件 label/button/card/list/progress ring/status、`smoke` 中文 gallery；固件 `4993e51`，主机 CTest 18/18、ASan/UBSan 18/18、Python 44、目标镜像 0xc1520/余量 87%；未擦除 NVS/data；用户确认中文/显示/触摸正常）；已知 2c 远端 `host-tests` CI 构建失败按用户要求未处理（本地主机测试 18/18 与设计门禁通过）；下一批（启动器/系统页面 UI、Today、网络/时间/天气、动作/控制面等）需另行编写计划并评审确认；**3e 视觉体系精修（Nocturne 12 色、8bpp/kerning 字体、UI Kit 与 `smoke` gallery）已按计划实现并在 ESP32-S3 真机验证（2026-12-31；固件 `326545b`，未擦除 NVS/data；主机 CTest 18/18、ASan/UBSan 18/18、Python 45、目标镜像 0xf2460/余量 84.23%；用户反馈先保留当前视觉并继续下一轮）**。
>
> 旧项目代码只保存在本机作为行为参考，不属于本仓库；不保留旧版兼容适配层，也不保留旧格式兼容。

## 从这里开始

1. [docs/CONTEXT_HANDOFF.md](docs/CONTEXT_HANDOFF.md) — 当前状态、决策与下一步。
2. [docs/design/README.md](docs/design/README.md) — **工程规格**：系统架构与线程、App 框架/SDK、Core 接口、控制面协议、数据与存储格式、管理中心、测试验收；实现与评审以规格为准。
3. [docs/APP平台需求与架构设计.md](docs/APP平台需求与架构设计.md) — v0.8 产品需求与架构背景。
4. [docs/框架设计与首期实施计划.md](docs/框架设计与首期实施计划.md) — 先框架、先 Today 的阶段计划。
5. [docs/待实现APP与功能清单.md](docs/待实现APP与功能清单.md) — 其余 APP、功能和设计任务。
6. [docs/天气原生APP示例与执行流程.md](docs/天气原生APP示例与执行流程.md) — 原生模块结构示例。
7. [docs/apps/README.md](docs/apps/README.md) — APP 设计文档入口（每个 APP 一个目录；当前含 Today 首期设计草案）。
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
19. [docs/superpowers/plans/2026-12-31-ui-visual-refinement.md](docs/superpowers/plans/2026-12-31-ui-visual-refinement.md) — **视觉体系精修计划（3e，已按 `executing-plans` 完成并真机验证，2026-12-31）**：Nocturne 12 色固定深色主题（WCAG 对比度测试）、Noto Sans SC 8bpp/kerning/400-500-600 三字重与 36/22/16/14 字号、v1 控件视觉重设计（含 READY）、`smoke` 圆屏 gallery 重排；固件 `326545b`，目标镜像 0xf2460/余量 84.23%；用户反馈“先目前这样……继续下一轮计划”，保留当前视觉继续后续，Today 设计保留并按设计实现。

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
- 当前已落地设计文档、设计门禁脚本/测试/CI 配置与追溯表、主机层框架代码及临时 ESP-IDF 目标自测固件，没有复制旧实现代码；尚未实现产品固件（App Shell/UI/网络/控制面）或管理中心产品代码。
- 每个经过验证的代码或文档改动都应提交并推送到 `main`。
- 完整历史对话记录、历史硬件/装配资料只保存在本机，不进入这个公开仓库。

## 许可证

GPL-3.0。见 [LICENSE](LICENSE)。

`components/cjson/` 包含按 MIT 许可证引入的 vendored cJSON v1.7.19（见该目录 `README.md` 与 `LICENSE`）。
