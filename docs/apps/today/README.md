# Today APP 设计

> 状态：**v1.0 已确认（2026-12-31，随 Today 实施计划确认）；已实现；2027-01-01 完成 Today 验收收口（安全圆/单位/34px 字体/16 张视觉矩阵用户确认、重复生命周期、离线重启与 30 分钟长跑；见“实现与验证状态”）**
> 日期：2026-12-30  
> app_id：`today` · 名称：Today（中/英相同）  
> 阶段：首期框架完成后第一个实现的原生 APP，用于验证框架与独立运行；Custom、Nomi APP、AI 后续。  
> 管理中心：**按当前方案保持为宿主机本地管理中心**（不是内置到设备），配置由管理中心按 Descriptor schema 动态编辑。

本目录是 Today 的功能与 UI 设计；设计已确认并冻结，已按 [Today 实施计划](../../superpowers/plans/2026-12-31-today-app.md) 实现。工程契约以 [docs/design](../../design/README.md) 为准；设备验收的逐项状态见 [验收与测试](验收与测试.md) 与 [今日追溯表](../../design/traceability/today.csv)。

## 文档地图

| 文档 | 内容 |
| --- | --- |
| [功能设计](功能设计.md) | 功能需求、数据来源、状态规则、刷新/线程/生命周期、交互边界、输入输出格式 |
| [UI设计](UI设计.md) | 466×466 圆屏、真黑 AMOLED、布局/字体/色板/图标、状态、交互、原型图 |
| [配置规范](配置规范.md) | Today Descriptor 配置 schema、核心配置依赖、管理中心表单行为、版本规则 |
| [验收与测试](验收与测试.md) | 功能/UI/离线/配置/生命周期/性能验收与测试矩阵 |
| [探索设计](探索设计.md) | 网上天气时钟设计参考与 4 个备选 UI 示例；**Radial Arc 已选定**并合入 UI 设计，其余保留参考 |
| `ui/` | 界面原型与样式/状态板（SVG + PNG，示例数据仅用于设计评审） |

![Today 主屏原型](ui/today-classic.png)

> 图：Today 主屏（Classic 经典样式、示例数据）；样式对比见 [ui/today-styles.png](ui/today-styles.png)，状态示例见 [ui/today-states.png](ui/today-states.png)。

## 设计摘要

- **布局（Radial Arc，用户选定）**：顶部日期/星期 + 农历/干支；中央大号时钟（24 小时制 `HH:MM` + 小号秒）；外圈 **12px** 进度环（沿用上一版默认厚度）+ 24h 刻度；天气行（图标/状态/城市 + 高低温）；底部三栏（湿度 / 当前温度 / 风速）。
- **视觉**：真黑 AMOLED 背景（`#000000`）、克制强调色、轻量无装饰；四种时钟样式 `classic`（默认）、`minimal`、`sunset`、`mint`；Minimal 隐藏外圈进度环与刻度，其余样式仅配色不同。
- **数据**：只读取 `core_time`（本地时间/农历）、`core_config`（语言/时区/天气设置）和 `core_weather`（设备直连天气缓存/订阅）；不直接访问网络、不读取管理中心快照、不调用管理中心接口。
- **离线可用**：管理中心关闭、USB 拔出、仅 Wi-Fi 或完全断网时，Today 仍可显示有效本地时间/农历；天气不可用时显示可读状态或保留最后有效数据并标记离线/过期。
- **配置**：仅 3 个 Today 专属设置（`clock_style`、`show_seconds`、`show_lunar`），均由管理中心的 schema 表单编辑并持久化；**设备端不提供 Today 设置页**。
- **交互只读**：Today 不定义 APP 专用点击动作/隐藏菜单；滑动切换、返回、启动器、系统页面、电源/休眠由 App Shell 统一处理。没有启动页/加载页。
- **线程/资源**：只在 UI 任务运行；一个 1 Hz 对应时间/进度更新 + `core_weather` 订阅回调；不创建后台任务/线程；退出时取消定时器、订阅并释放 UI/资源。

## 范围

**包含（首期）**

- 本地时间（含秒）、公历日期/星期、农历与干支文本；
- 天气图标、天气状态、当前温度、当天高/低温、湿度、风速；
- 当天已过时间的外圈进度环（12px 厚度）+ 24h 刻度；
- 中文/英文界面、圆屏安全区、字号/主题（时钟样式）、触摸/按键行为的既有边界；
- 离线/过期/未配置/时间未同步等状态的清晰展示；
- 管理中心 schema 配置实时生效、重启保持。

**不包含（首期）**

- Today 专用设置页、通用 APP 设置页、城市搜索/天气提供方管理后台、手动刷新按钮；
- 逐小时/多日预报、通知/闹钟/提醒、语音播报（整点报时等属于后续系统功能，不在 Today 首期）；
- 动画特效/连续动画/复杂图表；设备旋转/亮度/休眠/语言等系统配置（属系统核心配置）；
- 管理中心内置/APP 安装/OTA；Custom/Nomi/AI 的内容。

## 已继承的硬约束

来自工程规格与已确认决策：

- APP 是编译进固件的原生 C 模块；无 Lua/.dapp/运行期安装。
- Today 只依赖 `app_sdk` / Core 公开接口；Core/Shell 不包含 Today 业务分支；其他 APP 不访问 Today 私有头。
- Today 不读取管理中心快照；天气由设备直连（腾讯优先、Open-Meteo 回退）；农历/时间本地计算。
- 配置只读执行：设备端无通用 APP 设置页；配置由管理中心动态表单写入并持久化。
- UI 只在 UI 任务更新；来自 Core 的回调通过激活作用域投递到 UI 任务。
- 运行时不依赖管理中心/USB；不承诺 APP 间运行期隔离（原生共享地址空间）。

## 已确认决策（2026-12-31）

以下 8 项已随 [Today 实施计划](../../superpowers/plans/2026-12-31-today-app.md) 确认：

1. **秒的呈现**：`HH:MM` 大号 + 右侧小号 `:SS`，`show_seconds` 默认 true。
2. **旧行为差异**：接受新增秒与 `show_seconds` 开关（框架计划要求时钟含秒）。
3. **英文界面农历/干支**：保留农历/干支中文专名：`Lunar · 丙午年冬月初十 · 壬辰日`，不维护完整拼音/术语表。
4. **时钟样式**：保留 `classic`（默认）/`minimal`/`sunset`/`mint` 与 UI 设计的四套配色；Minimal 隐藏外圈进度环与 24h 刻度。
5. **交互**：Today 只读，不响应内容点击/长按，不做自有翻页/页面点；系统手势、切换、返回由 App Shell 负责（启动器/系统页面 UI 本计划不实现）。
6. **配置字段**：首期仅 `clock_style`、`show_seconds`、`show_lunar`；固定 24 小时制，不增加 `time_format`/`font_scale`/`show_progress_ring`。
7. **字体/图标归属**：大号数字与辅助文本由 Today 私有 Noto Sans SC 预生成子集提供（2027-01-01 起 9 个 8bpp 字体，含 34px 温度字体 `today_value_34`；`today_value_40` 保留为历史生成物但当前不引用）；天气图标在真机校准后改为 Today 私有矢量绘制（`today_view.c`，不修改 `core_ui` 共享字体，也不再使用 Weather Icons 图标字体）。
8. **状态文案**：采用功能设计 T-FN-14 的中文文案；英文固定为 `Weather not configured`/`Waiting for network`/`Waiting for time sync`/`Fetching weather…`/`Weather unavailable`/`Offline`/`Data stale`/`Updated`，实现细节见实施计划 Scope and Decisions。

## 实现与验证状态（2026-12-31）

- **代码**：`components/apps/today/` 已实现纯 C 视图模型/设置 schema（`today_model`/`today_settings`）、LVGL 视图（`today_view`）与 Descriptor/生命周期（`today_app`）；仅使用 `app_sdk`/公开 Core 头与 LVGL，不直接访问网络/存储/管理中心，不创建任务。今日私有资源为 9 个预生成 8bpp Noto Sans SC 字体（22/20/16/24/34/40/21/26/98px，无运行时缩放；`today_value_40` 保留历史但当前不引用）与 14 种 44px 矢量天气图标（13 个归一化条件含 `UNKNOWN` + 占位；`LV_EVENT_DRAW_MAIN` 按样式色板绘制）。`today_small_20` 额外包含常用中国省市/行政区划位置名字形（418 字符 + ASCII）；`today_model` 用生成头 `today_text_glyphs.h` 检查运行时位置名，不可渲染时省略位置名以避免缺字方框。
- **接入**：`main/app_registry.c` 只登记 `today_app`（`smoke` 测试组件保留但不再注册）；删除临时 `main/target_selfcheck.c`；目标 `main` 私有依赖改为 Today，不包含 `smoke`。`core_weather_snapshot_t` 末尾新增 `has_humidity`/`has_wind_speed`，Today 据此区分缺失与合法 0。
- **自动化/构建**：CTest **31/31**（`test_today_model` 7 个函数扩展断言，`test_core_weather_service` 增补 validity/缺失字段/零值断言；覆盖合法 0、全部状态错误码、英文状态、精确 TTL 边界、长位置名、中文样本位置名与不可渲染位置名省略）、ASan/UBSan **31/31**、Python **46**（Today 资产测试检查字体/字形/位置名字形与生成头文件/OFL/生成 SHA/旧文件清理）；目标构建无 warning/error。Today 计划评审修复后当时最终干净固件 `nomi_display.bin` sha256 `86f9831919b13f389c4190779e36ed43f9671238a1928f9583ee88a3a25f8d5d`、镜像 `1814960` 字节 / `0x1bb1b0`（factory 余量 71%）、DIRAM `261073/341760`（76.39%）；天气自动定位后的当前最终固件见下方 2026-12-31 条目。
- **真机部分验证（ESP32-S3 `/dev/cu.usbmodem1101`，未擦除 NVS/data）**：Today 计划 Task 5 临时未提交自测（当时固件 `e73078e`，日志 `/tmp/nomi-today-selftest5.log`）确认真实 Open-Meteo 天气（provider=2、cond=4、5°C、高 12°/低 3°、湿度 82%、风速 18 km/h），Today 配置 `minimal`/`sunset`/`mint`/`classic`、秒开/关、农历开/关、恢复默认均成功（generation 2–10），核心语言英/中、单位英制/公制、天气关闭、位置清除与恢复默认均成功（generation 52–58），无 panic/WDT/错误；临时自测与诊断代码已删除。评审修复后最终干净固件（commit `50d03ab`，sha256 `86f9831919b13f389c4190779e36ed43f9671238a1928f9583ee88a3a25f8d5d`）启动/重启日志 `/tmp/nomi-today-reviewfix-boot1-clean.log`、`-boot2-clean.log` 确认 `nomi.app.today: activate ... objects=42`、`shell ready active=today (restored current)`、`nomi.weather: started`、无 panic/WDT/错误（仅既有 CO5300 初始化提示），boot2 `SNTP sync ok`；另一次 35s 监听启动 `/tmp/nomi-today-reviewfix-boot3-clean.log` 记录 `SNTP sync timeout`（32.4s，既有 SNTP/网络重试路径，未捕获重试；无 panic/WDT/error）。资源基线：`ui stack_hwm=1216–1308`、`heap_free≈6.219 MB`、`psram_free≈6.161 MB`、空闲 `flushes=6`；`weather` 任务默认 `stack_hwm=6944–6948/8192`。
- **用户确认**：修复 CO5300 RGB565 字节序并校准字体/矢量图标后，用户确认字体与图标“光滑清晰”，自测中看到颜色/语言/天气变化，最终干净默认 Today 页面“确认正常”。最终默认状态因测试位置已恢复未配置而显示占位图标 + `天气未配置`、`高 -- · 低 --` 与三栏 `--`，这是预期，不代表真实天气抓取失败。用户未逐项确认四种样式/秒关/农历关/英制/天气关闭的全部视觉细节。
- **位置名真机验证（评审修复后）**：临时自测把 `weather_location_name` 设为 `上海市浦东新区`（公开坐标、`open_meteo`），日志确认 `ready provider=2 cond=4 temp=5.5 name=上海市浦东新区`；RAM 帧缓冲与提取图确认 `阴 · 上海市浦东新区` 位于预期坐标、无缺字；随后恢复默认（location unset，`available=0 err=1`）。临时自测与诊断代码已删除，不提交。
- **天气 IP 自动定位（2026-12-31）**：核心默认 `weather_location_mode=auto_ip` 后，Today 不增加定位逻辑/配置字段（仍 3 字段），只消费快照并新增 `LOCATION_FAILED` → `定位失败` / `Location unavailable`（`available=true` 时保留数据并显示该状态行，优先于离线/过期/时间无效）；私有字体加入 `定位失败` 并重新生成 `today_small_16/20/22` 与生成头。最终干净固件 sha256 `e2745414d3889c7606563e7db4e235cd35b9069ada0f3913ab1e6c53cab2117b`、镜像 `0x1bcb90`/1,821,584 字节（factory 余量 71%）、DIRAM `261185/341760`（76.42%）、`objects=42`、`ui stack_hwm=1076–1080`、`heap_free≈6.210–6.215 MB`、`psram_free=6.158 MB`、`weather stack_hwm=3496–3500`；启动/重启无 panic/WDT/错误（仅既有 CO5300 提示）；用户确认未配置位置时 Today 直接显示天气、湿度、风速和位置名。旧“位置清除后显示天气未配置”现仅对应 `manual` 模式缺坐标；自动定位失败状态、完整离线矩阵、长跑与截图仍未验收（`T-TODAY-05/11/13/15` 等见验收文档）。
- **2027-01-01 验收收口**：保留底部两根竖分隔线（对象数仍 42）；单位迁入标签（`湿度 %`/`Humidity %`、`风速 km/h`/`Wind km/h`/`Wind mph`），数值只留数字（温度仍 `°C`/`°F`/`--`）；新增 34px 温度字体 `today_value_34`；按 LVGL 逐字形宽度与安全圆调整日期/农历/时钟/下半区/三栏几何（常见中文农历完整、长闰月/长位置/长状态单行省略）。主机 CTest **31/31**、ASan/UBSan **31/31**、Python **47**（`test_today_assets` 新增 9 字体 + `today_layout.h` 的安全圆/极端值/分隔线几何回归）；`test_today_model` 8 函数含语言 × 单位标签矩阵；`test_app_shell_lifecycle`/`test_core_weather_service` 增加重复循环。真机 16 张矩阵（四样式、离线/过期/定位失败/不可用/时间未同步/天气关闭、秒/农历显隐、zh/en × metric/imperial 极端值与长闰月/长位置）`objects=42`，用户 2027-01-01 明确“确认视觉验收”；临时 100 次 Today 激活/停用 + 10 次失败 APP 回退通过（ui_stack_hwm 1080–1152、无 panic）；清 WiFi 凭据离线重启后 Today 用 RTC 时间/农历与缓存显示 `离线 · 更新于 12:18`，恢复凭据后 SNTP/天气恢复；30 分钟长跑 60 步（objects=42、refresh avg 722 us/max 7638 us、最终运行 WDT/panic/ERROR=0、配置恢复）；最终干净固件 sha256 `f688b05fdebb00edd337aade94e6996e261ab390d23ca9a34f391bceae2d5861`、镜像 1,819,200 字节/`0x1bc240`（factory 余量 71%）、DIRAM 261185/341760（76.42%）、`objects=42`、UI 栈高水位 1220–1304、`weather` 栈高水位 3224–3496，启动/重启无 panic/WDT/错误，用户确认干净默认页面正常；详见 [验收与测试](验收与测试.md) 与计划 Execution Results。临时自测/截图/日志/凭据不入库，NVS/data 未整体擦除。
- **未完成/边界**：启动器/系统页面 UI、控制面、管理中心、`core_log`、动作线程、Custom/Nomi/AI 未实现；`T-TODAY-09/10/11/13` 保持 `planned`（部分证据与缺口见验收文档；T-TODAY-08/12/15 已 implemented）。完整系统页面/多 APP 切换、控制面表单、完整离线矩阵、CPU/功耗与准确帧时间仍未验收；`T-INT-UI-01`/`T-INT-APPSWITCH-01` 等仍不构成完整通过。


## 相关文档

- 工程契约：[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md)、[03-Core服务接口规范](../../design/03-Core服务接口规范.md)、[04-控制面协议规范](../../design/04-控制面协议规范.md)、[05-数据与存储格式规范](../../design/05-数据与存储格式规范.md)、[06-管理中心设计规范](../../design/06-管理中心设计规范.md)、[07-测试与验收规范](../../design/07-测试与验收规范.md)
- 图表规范：[08-图表样式规范](../../design/08-图表样式规范.md)
- 框架与首期顺序：[框架设计与首期实施计划](../../框架设计与首期实施计划.md)
- 旧 Today 行为参考：仅作为行为参考，不复制旧实现/旧代码（不作为本仓库内容）。
