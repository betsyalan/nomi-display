# 设计追溯表

> **实现/验证（2027-01-01）**：启动器/系统页面与本地控制首期已实现并完成 Task 6 真机验证；`T-INT-SHELL-01` 与 `T-INT-APPSWITCH-01` 更新为 `implemented`（证据见 07 §4 与计划 Execution Results），`T-TODAY-09` 因 Today 内容点击/长按与实体侧键未逐项验证保持 `planned`/部分，`T-TODAY-10/11/13`、`T-INT-UI-01` 保持未完成；不改变其它既有状态。

> 状态：v0.1（随设计门禁计划建立；初始条目为 `planned`）
> 依据：[09-开发流程与设计同步规范](../09-开发流程与设计同步规范.md)、[10-自动化门禁与追溯设计](../10-自动化门禁与追溯设计.md)

本目录维护机器可读的设计条款、需求与测试追溯关系。

## 文件格式

每个 `.csv` 文件使用固定表头：

```text
id,kind,title,design_ref,test_ref,status,notes
```

字段规则：

- `id`：唯一且非空；
- `kind`：只能是 `requirement`、`design`、`test`；
- `status`：只能是 `planned`、`implemented`、`deferred`；
- `design_ref`：以 `;` 分隔的仓库根相对路径，每个路径都必须存在；
- `test_ref`：测试 ID 或测试文件路径；`status=implemented` 时不得为空，也不得是 `TBD`、`TODO` 或 `-`；
- 只有表头、没有数据行的 CSV 合法。

## 当前文件

- `guardrails.csv`：登记基础静态门禁对应的 `T-STATIC-01`、`T-STATIC-02`、`T-STATIC-04`。三项均保持 `planned`：基础脚本/CI 已落地，但不等于条款完整覆盖；完整依赖矩阵、固件构建/契约检查、秘密扫描、资源与真机检查仍需后续计划。
- `framework.csv`：登记 `T-UNIT-SCHEMA-01`、`T-UNIT-SCHEMA-02`、`T-UNIT-SCHEMA-03`（均 `implemented`：主机层 schema 校验、patch/listener/失败原子性、JSON 编解码与加载迁移；2d-a 已用真实 ESP32-S3 验证核心/APP 配置经 NVS/FATFS 持久化、generation 递增与重启保留；端到端控制面、冲突/失败注入、并发锁与写入中物理断电仍待后续计划）；4a 新增 `T-UNIT-TIME-01`（`implemented`：`test_core_time_calc/lunar/service/config`，4b 总 CTest 25/25、ASan/UBSan 25/25、Python 45）与 `T-INT-TIME-01`（保持 `planned`/部分：fake port 状态机、4a 无网络 invalid/不崩溃、4b 本地测试 WiFi 的 GOT_IP/SNTP 成功、清除凭据保留 RTC 时间且未同步、重写凭据重连/60s 限流后重新同步与 `73d29ac` 重启自动重连已验；错误 NTP/超时/AP 不可达/真实断网恢复/错误密码/TLS 负向未验）。4b 新增 `T-UNIT-NET-01`（`implemented`：`test_core_net_validate/service/http`，CTest 25/25、ASan/UBSan 25/25、Python 45）与 `T-INT-NET-01`（`planned`/部分：无凭据启动、GOT_IP/SNTP/HTTPS 200（临时 example.com 端点）、清除/重写凭据与重启自动重连已验；错误密码/TLS 负向/时间无效拒绝/重定向/超时/AP 不可达恢复未验，凭据不入库不打印）。4c 新增 `T-UNIT-WEATHER-01`（`implemented`：`test_core_weather_parse/provider/service/config` 与 `test_app_sdk`/`test_core_ui_scope` 扩展，CTest 30/30、ASan/UBSan 30/30、Python 45）与 `T-INT-WEATHER-01`（保持 `planned`/部分：ESP32-S3 真实 Open-Meteo/腾讯、缓存跨重启、默认位置不请求、干净固件启动/重启与 TWDT 15 s 校准已验；auto 真实回退/强制 provider 失败/TLS/错误密码/断网/时间无效等待/刷新退避 stale-error 设备路径未验）。**Today 切片（2026-12-31）**：最终 CTest 31/31、ASan/UBSan 31/31、Python 46；Today 已实现并通过真实 Open-Meteo 订阅、配置/核心配置切换、最终默认页与单 APP `current=today` 恢复的部分设备验证；`T-INT-TIME-01`/`T-INT-WEATHER-01` 仍保持 `planned`/部分，其他设备负向路径与完整离线矩阵未验。
- `storage.csv`：登记 `T-UNIT-RECOVER-01`、`T-UNIT-PATH-01`（均为 `implemented`：主机受管文件写/恢复与故障注入、路径/配额/公共 APP 文件 API；2d-a 已接入真实目标 FATFS 并验证基本读写删、损坏 `.bak` 恢复与核心/APP 配置重启保留；目标 `dir_stats` 的 `readdir` 错误传播由 `tests/host/test_core_storage_target_dir_stats.c` 回归）以及 `T-COMP-NVS-01`、`T-COMP-FS-01`、`T-COMP-CONFIG-01`、`T-COMP-ATOMIC-01`（均保持 `planned`：2d-a 仅提供部分主机+真机证据，完整组件测试与 2d-b 物理断电注入尚未完成）。
- `ui.csv`：登记 `T-UNIT-UI-01`（`implemented`：3b 主机层 `core_ui` 作用域/队列与并发/销毁/重入；3c 增加 `core_ui_screen_info` 与 `app_ctx_root`/根容器主机覆盖）、`T-UNIT-UI-02`（`implemented`：3e 12 色/新字号主机测试 `test_core_ui_theme`、Python 对比度 `test_ui_theme_contrast`、8bpp/kerning 字形/OFL 覆盖 `test_ui_font_glyphs`）、`T-COMP-UI-01`（`implemented`：3c 在 ESP32-S3 真机验证目标 UI 运行时/显示/触摸/`on_config`/重启恢复；3d/3e 中文/Nocturne gallery 继续验证启动/显示/触摸/重启）、`T-COMP-UI-02`（`implemented`：3e 在 ESP32-S3 真机验证 Nocturne 主题/UI Kit gallery/触摸/重启，设备证据见 07 §4；用户选择保留当前视觉继续后续）、`T-COMP-SCOPE-01` 与 `T-INT-UI-THREAD-01`（保持 `planned`：3c/3d 仅有目标设备/部分断言证据，完整错误任务扫描/压力与多 APP 回归待后续）以及 `T-INT-UI-01`（`planned`/部分：Today 已实现；2027-01-01 安全圆/16 张视觉矩阵获用户确认、重复生命周期与离线路径部分验证；但启动器/系统页面/触摸手势/完整离线与性能/功耗仍未通过，`T-TODAY-09/10/11/13` 仍 planned）。
- `apps.csv`：登记 `T-UNIT-APP-01`、`T-UNIT-APP-02`、`T-UNIT-APP-03`（均 `implemented`：3a 主机层 Descriptor/Registry、App Shell 生命周期/切换/回退/`on_config`、`nomi.apps-state` 与启用/排序状态；3c 增加 `app_ctx_root`/根容器生命周期主机测试、`main/app_registry.c`（仅 `smoke` 测试 APP）、目标 App Shell 接线与真机 `smoke`/`apps-state` current 恢复验证）及 `T-INT-APPSWITCH-01`（`planned`/部分：3c 单 `smoke` 与重启恢复；Today 切片 `main/app_registry.c` 仅登记 Today、旧 `current=smoke` 清理后由 bring-up 激活 Today，最终干净固件 `restored current=today` 已验证；多 APP 切换/launcher/系统页面/禁用/激活失败设备流程仍未验收）。启动器/系统页面 UI、网络/时间/天气、动作执行、控制面、并发锁与 `core_log` 日志仍待后续计划。
- `today.csv`：登记 Today 验收用例 `T-TODAY-01..15`。`01–08/12/14/15` 标 `implemented`（主机模型/资产/几何回归与部分真机/用户确认证据，notes 写明设备未逐项覆盖的边界）；`09/10/11/13` 保持 `planned`（启动器/系统页面、控制面/管理中心、完整离线矩阵与 CPU/功耗未验收；11/13 notes 已记录 2027-01-01 离线重启与 30 分钟长跑证据）。`implemented` 不等于该 T-TODAY 整项验收门槛全部满足；Today 已实现、部分验证，首期验收未完成。
- 天气 IP 自动定位（2026-12-31，计划 `docs/superpowers/plans/2026-12-31-weather-auto-location.md`）：更新 `T-UNIT-WEATHER-01`（新增 `weather_location` 解析/请求失败、缓存 `auto_location`、9 个服务自动定位状态机测试、config schema 2/默认 auto_ip 与 Today `LOCATION_FAILED` 状态；仍 implemented）与 `T-INT-WEATHER-01`（保持 `planned`/部分：ESP32-S3 自动定位/手动覆盖/恢复自动/缓存重启已验，失败/超时/429/断网/时间无效等待/退避与完整离线矩阵未验）、`T-INT-NET-01`（补充 ipwho.is 交叉签名校验修复记录，常规 TLS 负向仍未验）；同步 `today.csv` 的 04/05/11/14/15 notes。证据与命令详见 07 §4 与本计划 Execution Results。

**Today 验收收口（2027-01-01）**：`T-TODAY-08/12/15` 更新为 `implemented`（安全圆几何回归+16 张矩阵用户确认、重复生命周期/失败回退、视觉矩阵含干净默认页确认）；`T-TODAY-11`/`T-TODAY-13` 保持 `planned`/部分并补入清 WiFi 凭据离线重启/恢复与 30 分钟长跑证据；`T-TODAY-09/10` 保持 `planned`（启动器/系统页面、控制面/管理中心为下一任务）。详见 [Today 验收收口计划](../../superpowers/plans/2027-01-01-today-acceptance-closure.md) 与 07 §4。

`planned` 不是“已覆盖”，也不表示对应测试已实现或通过；`notes` 中的“2d-a 部分证据”只记录已实际观察到的覆盖，不能视为对应测试编号整体通过。

## 校验

```bash
python3 scripts/checks/check_traceability.py --repo-root .
python3 -m unittest discover -s scripts/tests -v
```

覆盖完整性（文档中所有 P0 ID 都入表）尚未由本脚本强制；脚本先保证结构、字段、路径与状态合法，不伪造覆盖。

**Shell 首期（2027-01-01，计划 `docs/superpowers/plans/2027-01-01-launcher-system-pages.md`）**：`apps.csv` 的 `T-INT-SHELL-01`/`T-INT-APPSWITCH-01` 更新为 `implemented`（主机 34/34、ASan/UBSan 34/34、Python 47；16 张视觉矩阵、真实触摸清单与最终干净固件经用户确认；临时多 APP 固件已删除；电源重启/关机串口证据有限、关机以用户确认为据，R3 data 分区经批准仅格式化恢复）；`ui.csv` 补入共享字体 223→274 与 Shell 页面状态；`today.csv` 的 `T-TODAY-09` 保持 `planned` 并记录 Shell 部分已由用户确认，`10/11/13` 保持 `planned`。
