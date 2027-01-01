# 03 Core 服务接口规范

> 状态：v0.1 设计基线（待评审）
> 相关：[01-系统架构与线程模型](01-系统架构与线程模型.md)、[02-App框架与SDK规范](02-App框架与SDK规范.md)、[04-控制面协议规范](04-控制面协议规范.md)、[05-数据与存储格式规范](05-数据与存储格式规范.md)
> 修订（2026-12-30）：枚举选项值允许大小写 ASCII；STRING max_length 为 1..1024；补充内部 schema/单值校验辅助函数。
> 修订（2026-12-30）：补充 `core_storage` 公共 APP 文件 API 的错误/配额/读写删语义、内部运行时配置与后端扩展。
> 修订（2026-12-31）：实现 core_config 注册/读取/patch/listener、cJSON 编解码与 NVS/受管 `config.json` 持久化主机层；枚举选项值允许 `/`（时区）；补充版本只读/回退、错误优先级与内部 NVS/文件辅助口径。
> 修订（2026-12-31）：Today 已实现（使用公开 Core/SDK 与天气快照 validity）；记录 `core_ui` CO5300 RGB565 线上字节序修复；`weather_units` 由 Today 展示层转换。

本文中的结构体/函数签名是**接口契约草案**，最终签名在 Phase 0 冻结。任何破坏兼容的修改必须升 API/协议/数据版本并更新测试。

## 1. 约定

### 1.1 错误与返回值

- **API-01** 公共 API 返回 `esp_err_t`；成功 `ESP_OK`，失败用 ESP-IDF 标准错误或本项目的 `ESP_ERR_NOMI_*`。调用方必须处理错误。禁止以特殊值（如返回 NULL 且无错误码）静默失败。
- 自定义错误码定义在 `core_common`（`components/core_common/include/nomi/errors.h`）：

```c
#define ESP_ERR_NOMI_BASE                 0x20000
#define ESP_ERR_NOMI_NOT_READY           (ESP_ERR_NOMI_BASE + 1)  /* 未初始化/作用域失效/无数据 */
#define ESP_ERR_NOMI_NOT_FOUND           (ESP_ERR_NOMI_BASE + 2)  /* 键/APP/文件不存在 */
#define ESP_ERR_NOMI_QUEUE_FULL          (ESP_ERR_NOMI_BASE + 3)  /* UI 投递队列满 */
#define ESP_ERR_NOMI_BUFFER_TOO_SMALL    (ESP_ERR_NOMI_BASE + 4)  /* 输出缓冲不足 */
#define ESP_ERR_NOMI_VALIDATION          (ESP_ERR_NOMI_BASE + 5)  /* schema/值校验失败 */
#define ESP_ERR_NOMI_SCHEMA_VERSION      (ESP_ERR_NOMI_BASE + 6)  /* schema/格式版本不匹配 */
#define ESP_ERR_NOMI_CONFLICT            (ESP_ERR_NOMI_BASE + 7)  /* generation 冲突 */
#define ESP_ERR_NOMI_STORAGE_IO          (ESP_ERR_NOMI_BASE + 8)  /* 存储 I/O/挂载异常 */
#define ESP_ERR_NOMI_STORAGE_FULL        (ESP_ERR_NOMI_BASE + 9)  /* 全局空间不足 */
#define ESP_ERR_NOMI_QUOTA               (ESP_ERR_NOMI_BASE + 10) /* 单 APP/单文件配额超限 */
#define ESP_ERR_NOMI_BUSY                (ESP_ERR_NOMI_BASE + 11) /* 资源忙/限流 */
#define ESP_ERR_NOMI_UNAVAILABLE         (ESP_ERR_NOMI_BASE + 12) /* 服务/网络/提供方不可用 */
#define ESP_ERR_NOMI_TIMEOUT             (ESP_ERR_NOMI_BASE + 13) /* 超时 */
#define ESP_ERR_NOMI_FORBIDDEN           (ESP_ERR_NOMI_BASE + 14) /* 归属/传输权限拒绝 */
#define ESP_ERR_NOMI_UNSUPPORTED         (ESP_ERR_NOMI_BASE + 15) /* 不支持的能力/范围 */
#define ESP_ERR_NOMI_SECRET_MISSING      (ESP_ERR_NOMI_BASE + 16) /* 所需秘密未配置 */
```

- **API-02** 值/参数校验必须在修改任何状态之前完成；失败调用不得留下部分更新。持久化写失败时，内存中的有效配置/状态保持旧值（见 05）。
- **API-03** 输出参数在失败时不得被调用方依赖；需要返回长度的 API 在缓冲不足时返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写出所需长度（本规范的 `size_t *len` 为输入/输出）；不得越界写。

### 1.2 线程归属（总表）

| API/服务 | 允许调用任务 | 阻塞 | 回调/异步入队 |
| --- | --- | --- | --- |
| `core_ui` 大部分函数（创建/修改 LVGL、theme/font 等） | **仅 UI 任务** | 否（应短） | — |
| `core_ui_scope_post` | 任意任务 | 否 | 回调在 UI 任务执行 |
| `core_ui_scope_create/destroy`（Shell 内部） | UI 任务（destroy 必须在 UI 任务） | 否 | — |
| `core_config` 读取/校验 | 任意任务（读取为内存快照） | 否 | — |
| `core_config` 写入（控制面内部） | `control_work`（串行） | 可阻塞（文件写） | 提交后触发 listener/UI 投递 |
| `core_storage` 文件 API | 任意任务（阻塞）；APP 不得从 UI 回调执行大文件 I/O | 是 | — |
| `core_storage` NVS（内部） | Core 服务 | 是（短） | — |
| `core_time` 查询/农历 | 任意任务 | 否 | SNTP 在 IDF 内部任务更新状态 |
| `core_weather_get_snapshot` | 任意任务 | 否 | — |
| `core_weather_subscribe/unsubscribe` | UI 任务（与作用域绑定） | 否 | 回调在 UI 任务；由 scope 投递 |
| `core_weather_request_refresh` | 任意任务 | 否 | 工作线程异步刷新 |
| `core_net_get_status` | 任意任务 | 否 | — |
| `core_net_http_get` | 工作线程（weather/其他 Core 后台任务），**不得在 UI 任务** | 是（受超时/大小限制） | — |
| `app_sdk` 的 `app_config_get_*` | UI 任务（也可在动作上下文读取） | 否 | — |
| `app_sdk` 的 `app_post_ui` | 任意任务 | 否 | 回调在 UI 任务，受作用域取消 |
| 动作 handler | `action_work` | 允许有界阻塞 | 不得操作 LVGL |
| 控制面 handler | `control_work` | 允许有界阻塞 | 不直接操作 LVGL；需要时向 UI 投递 |

**API-04** 除表中明确允许的函数外，其他任务调用会被视为违反规格；Debug 构建应在 UI 入口做任务归属断言（`core_ui_is_ui_task()`）。

### 1.3 内存所有权

- **API-05** 所有 API 的输入缓冲区在调用返回前由调用方持有；除明确说明外，Core 不保留调用方指针。异步回调携带的数据：由 Core 提供的只读快照在回调期间有效，需要跨回调保存的由回调方复制。
- **API-06** Descriptor 的静态字符串/schema/动作数组必须为静态生命周期；配置 getter 返回的字符串/值由 Core 拥有，只在调用期间/回调期间有效，APP 需跨调用保存时自行复制（`app_config_get_string/enum` 写入调用方缓冲）。
- **API-07** 订阅/作用域句柄在销毁后不得再次使用；APP/调用方负责不访问已释放的 `app_ctx_t`/句柄。Core 必须防御性地拒绝已销毁句柄的投递（返回 `ESP_ERR_NOMI_NOT_READY`），不得访问已释放内存。

## 2. `core_ui`

### 2.1 职责与 API

职责：LVGL 初始化与唯一 UI 任务、显示/输入驱动接入、主题/字体/安全区、共享控件、激活作用域与线程安全投递。不负责 APP 业务布局。

```c
/* nomi/ui.h（APP/Core 公共部分；内部 init 在 core_ui_internal.h） */
typedef struct core_ui_scope core_ui_scope_t;
typedef void (*core_ui_cb_t)(void *arg);

bool core_ui_is_ui_task(void);

/* 屏幕/安全区（初始化后只读，任意任务可调用） */
typedef struct {
    uint16_t width, height;              /* 466x466（以实际面板配置为准） */
    uint16_t safe_x, safe_y, safe_w, safe_h; /* 内容安全矩形；圆屏时由主题计算 */
    bool round;
} core_ui_screen_info_t;
const core_ui_screen_info_t *core_ui_screen_info(void);

/* 主题/字体（UI 任务；返回值在主题切换前有效，只读） */
typedef enum {
    CORE_UI_FONT_BODY, CORE_UI_FONT_TITLE, CORE_UI_FONT_H1, CORE_UI_FONT_CAPTION,
    CORE_UI_FONT_LABEL_BOLD
} core_ui_font_role_t;
const lv_font_t *core_ui_font(core_ui_font_role_t role);
typedef enum {
    CORE_UI_COLOR_BG, CORE_UI_COLOR_TEXT, CORE_UI_COLOR_TEXT_MUTED,
    CORE_UI_COLOR_ACCENT, CORE_UI_COLOR_SURFACE, CORE_UI_COLOR_DANGER,
    CORE_UI_COLOR_SUCCESS, CORE_UI_COLOR_WARNING
} core_ui_color_role_t;
lv_color_t core_ui_color(core_ui_color_role_t role);

/* 共享控件（位于 core_ui_widgets.h；v1 清单语义见 2.2） */
/* 例：nomi_button_create(parent, text, cb, user_ctx) 等，Phase 0 冻结具体签名 */

/* 作用域：app_shell 在 activate 前创建、deactivate 返回后销毁（UI 任务） */
core_ui_scope_t *core_ui_scope_create(void);       /* 内部/Shell 使用；可失败返回 NULL */
void core_ui_scope_destroy(core_ui_scope_t *scope);/* 必须在 UI 任务调用；丢弃待处理投递 */

/* 投递：任意任务可调用；非阻塞；回调在 UI 任务串行执行 */
esp_err_t core_ui_scope_post(core_ui_scope_t *scope, core_ui_cb_t cb, void *arg);
```

- **API-08** UI 任务由 `core_ui` 创建并拥有；所有 LVGL 调用（除 `core_ui_scope_post`/查询类）必须在 UI 任务。`core_ui_scope_post` 必须非阻塞、可跨任务调用；队列满返回 `ESP_ERR_NOMI_QUEUE_FULL`；scope 已销毁返回 `ESP_ERR_NOMI_NOT_READY`。队列深度基线 32，单条投递不复制 `arg` 指向的数据。
- **API-09** `core_ui_scope_destroy` 必须在 UI 任务调用，且必须在 APP `deactivate` 返回之后执行；销毁时丢弃该 scope 中尚未执行的回调并阻止后续投递。销毁后队列中遗留的 `arg` 指向的 APP 资源不由 Core 释放。
- **API-10** 主题/字体/颜色/安全区由 `core_ui` 提供，APP 可以读取并组合；APP 不得修改全局主题/系统对象。修改字体/主题的来源为本地配置/系统页面（后续）；首期允许固定主题，但 API 形态保留。（3d：`core_ui_font`/`core_ui_color` 及 v1 共享控件位于 `nomi/ui_theme.h`/`nomi/ui_widgets.h`（含 LVGL 类型，目标/APP 使用）；`nomi/ui.h` 只保留纯 C 角色枚举/屏幕信息/作用域并保持 LVGL-free；主题/字体值、控件签名与行为见 [11-共享UI-Kit规范](11-共享UI-Kit规范.md)。）
- **API-11** UI 任务栈、LVGL 周期、刷新策略、对象预算为 Phase 0 测量项；任何驱动/控件不得在非 UI 任务创建 LVGL 对象或调用 LVGL API。

**实现状态（3b，2026-12-31）**：`components/core_ui` 已实现 `core_ui_is_ui_task`、`core_ui_scope_create/destroy/post` 与内部 `core_ui_scope_process`。队列深度 32，非阻塞 FIFO；公开 `core_ui_scope_t *` 为单调不复用不透明句柄 token，内部队列数据单独分配/按 token 查表，使旧句柄在分配器复用后仍返回 `NOT_READY`（防 ABA）；满队列 `ESP_ERR_NOMI_QUEUE_FULL`，scope 已销毁/未就绪 `ESP_ERR_NOMI_NOT_READY`，无效参数 `ESP_ERR_NOMI_VALIDATION`；销毁丢弃待处理回调且不执行；内部端口提供锁与 UI 任务身份（主机 pthread、目标 FreeRTOS spinlock/task handle），`core_ui_port_bind_ui_task()` 已由 3c 真实 UI 任务调用（见下）。3b 时未实现的 `core_ui_screen_info`、LVGL/显示/触摸驱动、真实 UI 任务、`app_ctx_root` 已由 3c 完成；主题/字体/颜色、共享控件、`core_log`、天气订阅等仍待后续。

**实现状态（3d，2026-12-31）**：固定 Classic 主题、`core_ui_font`/`core_ui_color`（8 颜色/5 字体角色，RGB/字号见 11）、5 个 Noto Sans SC（OFL-1.1）字体子集（4bpp/no-compress，ASCII+基础 UI 字形，源 TTF 不提交/运行期不下载）与 v1 共享控件（`nomi_label_create`/`nomi_button_create`/`nomi_card_create`/`nomi_list_create`/`nomi_progress_ring_create`/`nomi_status_create` 及其 setter）已实现；`nomi/ui.h` 保持 LVGL-free，`nomi/ui_theme.h`/`nomi/ui_widgets.h` 才包含 LVGL；设备 `smoke` 中文主题/控件 gallery 已验证显示/触摸/无缺字（`T-COMP-UI-02`）。**3d 未实现**：运行时主题切换/Today 四风格、Today 专用 98/26px 数字字体/天气图标/完整汉字集、启动器/系统页面 UI、动画/滚动性能优化、按键 indev、网络/时间/天气、动作/控制面、`core_log`、完整并发压力/2d-b；本切片仍不声称 Step 3/Today 全量完成。

**实现状态（3e，2026-12-31）**：系统固定主题精修为 **Nocturne 12 色**（前 8 项顺序不变，末尾追加 SURFACE_RAISED/BORDER/TEXT_SECONDARY/ACCENT_SOFT；RGB/对比度见 11），5 个 Noto Sans SC 字体子集升级为 **8bpp/no-compress/kerning/400-500-600**（CAPTION 14 Medium、BODY 16 Regular、LABEL_BOLD 16 SemiBold、TITLE 22 SemiBold、H1 36 Medium；符号 `title_22`/`h1_36` 取代旧 `title_20`/`h1_32`）。v1 共享控件视觉更新（ACCENT 胶囊按钮、radius 24/1px BORDER 卡片、14 间距列表、圆头环）并追加 `NOMI_STATUS_READY`（+SUCCESS/`就绪`），ERROR 改 DANGER；函数签名、头文件边界、无效角色回落规则与 UI 任务断言保持。主机 CTest 18/18、ASan/UBSan 18/18、Python 45（新增 12 色 WCAG 配对测试；字形测试含 8bpp/kerning 校验），目标镜像 992352 字节/0xf2460、余量 84.23%、DIRAM 60.39%；ESP32-S3 最终固件 `075b1ce`（评审修复版）重新刷写并复验 `smoke` gallery 启动/重启、无 panic/WDT/错误；触摸计数=1 记录于初始固件 `326545b`（触摸路径未改），用户选择保留当前视觉继续下一轮（`T-COMP-UI-02`；证据见 07 §4）。**3e 未实现**：运行时主题切换/Today 四风格（按 Today 独立设计后续实现）、Today 专用 98/26px 数字字体/天气图标/完整汉字集、启动器/系统页面 UI、动画/滚动性能优化、按键 indev、网络/时间/天气、动作/控制面、`core_log`、完整并发压力/2d-b；本切片仍不声称 Step 3/Today 全量完成。

**实现状态（3c，2026-12-31）**：已新增 `core_ui_screen_info()`（固定 466×466 圆屏、内容安全矩形 `(43,43,380,380)`，来自 Today UI 设计安全圆半径 190px 的初始固定基线）与内部 `core_ui_root_create/destroy`（仅 UI 任务、全屏 466×466 黑色根容器）。目标端 `ui` 任务（栈 8192、优先级 5、核 1；绑定 UI 任务身份；每帧 `on_frame` + `lv_timer_handler()`；订阅 TWDT 并喂狗；`core_ui_start` 等待初始化结果，15 s 超时）、CO5300 QSPI 显示（CS=12、PCLK=38、D0..D3=4..7、RST=39、SPI2_HOST、40 MHz、列偏移 6、亮度 100；LVGL 9.4.0 RGB565 全屏渲染、PSRAM 全屏帧缓冲 + 12 行内部 DMA 分块、200 ms 单块超时、始终 `lv_display_flush_ready`）、CST9217 I²C 触摸（端口 1、SCL=14、SDA=15、400 kHz、地址 0x5A、RST=40、INT=11；初始 `swap_xy=false, mirror_x=true, mirror_y=true`）与真实 UI 任务已在 ESP32-S3 真机验证（`smoke` 测试 APP；日志/资源/用户确认见 07 §4 与 3c 计划）。公开 `nomi/ui.h` 只前置声明 `lv_obj_t`（LVGL 9 `_lv_obj_t`），LVGL 头只出现在目标源文件，主机测试保持 LVGL-free。`app_ctx_root`/根容器在 App Shell 的创建/销毁/失败清理由主机测试覆盖。**3c 未实现**：`core_ui_font/color` 主题字体/颜色角色、共享 UI Kit、CJK 字体、启动器/系统页面 UI、旋转/局部刷新/PPA 优化、`app_post_ui` 从非 UI 任务到 APP 的直接设备路径（3b 主机覆盖；3c 设备覆盖配置 listener→作用域→`on_config`）、`core_log`、动作/控制面/网络/时间/天气、完整并发压力；仍不声称 Step 3 全量完成。

**实现状态（Today，2026-12-31）**：Today 仅通过 `app_sdk` 与公开 Core 头使用 `core_ui`（`app_ctx_root`/LVGL 自身视图）、`core_time`、`core_config`、`core_weather` 和 `nomi/weather.h` 的 `has_humidity`/`has_wind_speed`（见 §6.1）；不读天气缓存文件、不写配置/自有状态、不直接调用 `core_net`。`core_ui` 目标显示在 Today 真机校准中发现并修复 **CO5300 QSPI RGB565 线上字节序**问题：`ui_display_esp.c` 的 `display_flush_cb` 原先按本机 little-endian 复制像素，导致抗锯齿灰边出现彩色杂点/假性锯齿；现复制到 DMA tile 时逐像素 `__builtin_bswap16` 按大端 wire order 发送（提交 `a293765`），修复后文字/图标边缘光滑（用户确认）。该修复只属于显示适配层，不含 Today 业务分支。Today 的 `weather_units` 展示层换算（°C/°F、km/h/mph）不回写 Core 快照/缓存；Core 仍统一 SI。

**实现状态（2027-01-01，Shell 首期）**：`core_ui` 新增仅供 Shell/目标的显示与触摸活动接口（声明在私有 `components/core_ui/private_include/nomi/ui_internal.h`，不在公开 `nomi/ui.h`/`app_sdk` 中；仅 UI 任务调用）：
```c
esp_err_t core_ui_display_set_brightness(uint8_t percent);
uint8_t core_ui_display_brightness(void);
esp_err_t core_ui_display_set_powered(bool on);
bool core_ui_display_is_powered(void);
uint32_t core_ui_touch_last_activity_ms(void);
bool core_ui_touch_is_pressed(void);
```
亮度档位由 Shell 映射为 20/40/60/80/100%；灭屏暂停 flush，唤醒恢复配置亮度并 invalidate；触摸读回调在 UI 任务更新活动时间/按下状态。CST9217 触摸与 AXP2101 共用 `core_board` 提供的唯一共享 I²C master bus（port 1、GPIO14/15）。Shell 页面使用现有主题/共享 UI Kit；共享字体字形由 223 扩至 274（新增 50 个中文字符，5 个生成字体已重新生成）。主机测试覆盖 `shell_control` 控制模型与共享字体字形覆盖；Task 6 真机验证见 01 §4.1 与 07 §4。详见 [12](12-启动器与系统页面与本地控制设计.md) SHELL-04/05/06/08。

### 2.2 共享 UI Kit（v1 范围）

提供可复用的 C/LVGL 封装，至少覆盖：文本/标签样式、按钮（触摸与按键焦点）、列表/滚动容器、卡片/面板、进度环、图标/状态占位、加载/错误/空状态。控件必须：

- 使用 `core_ui` 主题/字体/安全区，不把颜色/字号写死在 APP 业务中（APP 可覆盖局部样式）；
- 仅创建在传入的 parent 子树内，不操作系统级对象/全屏层；
- 提供明确的创建/销毁/更新 API 和线程约定（全部 UI 任务）；
- 不提供运行时白名单/脚本渲染路径；APP 可直接使用 LVGL 作自定义布局（`FR-APP-17`）。

具体函数签名在 Phase 0 的 UI PoC 后冻结，并补充到本规格/独立 UI 控件文档；在这之前不得在代码中把未冻结的示意签名当作最终契约。

**实现状态（3e）**：v1 共享控件（label/button/card/list/progress ring/status）已实现并真机验证；3e 更新 Nocturne 12 色、8bpp/kerning 字体、控件视觉与 READY 状态；签名/行为/线程和主题/字体值以 [11-共享UI-Kit规范](11-共享UI-Kit规范.md) 为冻结契约。Today 专用数字字体/天气图标已由 Today 组件私有实现（不进入共享 UI Kit，见 `docs/apps/today/`）；动画、运行时主题切换/四风格（按 Today 设计后续实现）、启动器/系统页面仍未实现。

## 3. `core_time`

职责：SNTP 同步、时区、本地日期/时间、农历/干支本地计算；为 Today 与其它服务提供无中心依赖的时间源。

```c
/* nomi/time.h */
typedef struct {
    int16_t year;          /* 公历；完整年份 */
    uint8_t month;         /* 1..12 */
    uint8_t day;           /* 1..31 */
    uint8_t hour, minute, second;
    uint8_t weekday;       /* 0=Sunday .. 6=Saturday */
    int32_t utc_offset_sec;/* 当前生效时区偏移（含夏令时，若有） */
    bool valid;            /* 系统时间可信（本次上电已校准/有效 RTC） */
    bool synced;           /* 本次上电 SNTP 最近一次成功或之后保持同步 */
} core_time_local_t;

typedef struct {
    int16_t year;          /* 农历年 */
    uint8_t month;         /* 1..12 */
    uint8_t day;           /* 1..30 */
    bool leap_month;
    /* UTF-8 字符串，NUL 结尾；容量足够容纳常见值 */
    char year_ganzhi[16];
    char month_ganzhi[16];
    char day_ganzhi[16];
    char zodiac[8];
} core_lunar_t;

typedef enum {
    CORE_TIME_SYNC_NONE = 0, /* 尚未尝试/无网络 */
    CORE_TIME_SYNC_OK,
    CORE_TIME_SYNC_FAILED
} core_time_sync_state_t;

typedef struct {
    bool time_valid;
    bool synced;
    core_time_sync_state_t last_sync_state;
    int64_t last_sync_epoch;   /* UTC 秒；从未成功为 0 */
    int64_t last_sync_attempt_epoch;
    esp_err_t last_error;      /* 最近一次同步错误；无则 ESP_OK */
} core_time_status_t;

esp_err_t core_time_get_local(core_time_local_t *out);     /* 任意任务，非阻塞 */
esp_err_t core_time_get_status(core_time_status_t *out);   /* 任意任务，非阻塞 */
esp_err_t core_time_get_lunar(const core_time_local_t *local, core_lunar_t *out);
esp_err_t core_time_request_sync(void);                    /* 触发一次受控 SNTP 同步；非阻塞/限流 */
```

- **API-12** SNTP 是时间来源；启动/网络恢复时尝试同步，之后按固定周期（基线 6 小时，Phase 0 校准）重试；时间有效前不得让 TLS 校验使用错误时间（见 core_net/weather）。断网/同步失败保留本次上电已校准的 RTC 时间并标记 `synced=false`；无有效时间时 `valid=false`，UI 必须显示占位/未同步状态，不得把 1970 时间当作有效时间显示。
- **API-13** 农历/干支由设备本地计算/查表，不访问网络/管理中心；支持公历范围基线 1900–2100（包含边界校验；越界返回 `ESP_ERR_NOMI_UNSUPPORTED`）。中文干支/生肖用 UTF-8 字符串返回；本地化展示文案由 APP 决定。`month_ganzhi` 采用**农历月柱**口径（按农历年干与农历月推算，闰月沿用同月柱；非节气/BaZi 月柱）；Today 当前不消费该字段。
- **API-14** 时区由核心配置 `timezone` 控制（初始枚举至少 `Asia/Shanghai`、`UTC`，映射到 POSIX TZ；后续新增时区按固件版本扩展并相应升级 schema）。时区变化后立即生效；不改变已同步的 UTC 时钟。手动校时不在首期默认能力内；若后续本地配置要求手动校时，必须单独规定来源/权限和同步状态语义。
- **API-15** 时间/农历/状态查询可在任意任务调用，不阻塞；SNTP 回调只更新内部状态，不直接访问 LVGL/APP 回调。

**实现状态（4a，2026-12-31）**：`nomi/time.h` 的公共类型/四个 API 与 `components/core_time` 已实现：`time_calc.c`（纯 C UTC→本地公历/星期/时区表 `Asia/Shanghai` +28800、`UTC` 0）、`time_lunar.c`（离线固化农历 1899–2100 静态表，覆盖公历 1900–2100；支持春节/闰月/干支/生肖；运行期不依赖 sxtwl/网络/文件）、`time_service.c`（单调 epoch 推进、初始化 invalid、60 s 限流、in-flight `BUSY`、成功/失败/超时、失败保留已校准 RTC 时间但 `synced=false`、短临界区状态保护、端口调用不持锁）、`time_config.c`（读取 `timezone` 并注册 `core_config` listener，核心 patch 后立即应用；未知/缺失回落上海）。`app_sdk.h` 已转出 `nomi/time.h`（仍不包含 LVGL 头）。目标 `target/time_port_esp.c` 提供 `core_time_target_start()`/`core_time_target_set_network_ready(bool)`：SNTP 服务器 `pool.ntp.org`、6 h 周期、30 s 超时；**4a 启动不初始化 SNTP**，因为无 TCP/IP 栈时 `esp_sntp_init()` 会在 lwIP `tcpip_callback` 断言/重启（真机发现后已按计划门禁修复）；4a 设备验证 invalid/未同步状态与不崩溃，真实 SNTP 成功/失败/网络恢复由 4b `core_net` 调用 network-ready 并验收。主机 CTest 新 4 个测试 `test_core_time_{calc,lunar,service,config}`（总 22/22）、ASan/UBSan 22/22、Python 45、门禁 5/5；目标镜像 **1061136 字节 / 0x103110**（factory 余量 `0x4fcef0`/83.13%）、DIRAM 207441/341760（60.7%）；ESP32-S3 固件 `d6bc388`（未擦除 NVS/data）启动/重启日志确认 `nomi.time: timezone=Asia/Shanghai`、`valid=0 synced=0 state=0`、`SNTP deferred until network ready`，`smoke`/App Shell 正常、无 panic/WDT/错误；`ui stats stack_hwm=1308 heap_free=7099320 psram_free=6927224 flushes=1`。**4a 未实现/后续**：真实 SNTP 成功与网络恢复（4b `core_net`）、WiFi/HTTP/`core_weather`、Today UI、控制面、`core_log`、完整并发压力；`T-INT-TIME-01` 仍 planned/部分覆盖，不把 fake port 结果写成真机 SNTP 成功。

## 4. `core_net`

职责：Wi-Fi STA 连接与状态、受控 HTTPS 客户端；为 `core_time`/`core_weather` 等提供网络能力。控制面服务器/鉴权在 `core_control`（04）。

```c
/* nomi/net.h */
typedef enum {
    CORE_NET_WIFI_UNCONFIGURED = 0,
    CORE_NET_WIFI_DISCONNECTED,
    CORE_NET_WIFI_CONNECTING,
    CORE_NET_WIFI_CONNECTED,
    CORE_NET_WIFI_GOT_IP,
    CORE_NET_WIFI_FAILED
} core_net_wifi_state_t;

typedef struct {
    core_net_wifi_state_t state;
    bool configured;
    bool ip_ready;
    char ip_address[16];      /* 仅在 ip_ready 时有效 */
    int8_t rssi;              /* 仅在连接时有效；无效为 0 */
} core_net_status_t;

esp_err_t core_net_get_status(core_net_status_t *out); /* 任意任务，非阻塞 */

/* 同步 HTTPS GET；仅工作线程调用（不得在 UI 任务）；响应上限由调用方缓冲决定 */
typedef struct {
    const char *url;          /* 只允许 https://；<=512 字节 */
    const char *accept;       /* 可 NULL；如 "application/json" */
    uint32_t timeout_ms;      /* 建议 1000..15000；0 取默认；上限 15000 */
    uint8_t *response_buf;    /* 调用方提供；可 NULL 仅查询? 首期要求非空 */
    size_t response_cap;      /* <= 65536 */
    size_t response_len;      /* 输出：实际写入字节数 */
    int http_status;          /* 输出：HTTP 状态码；失败可 0 */
} core_net_http_get_t;

esp_err_t core_net_http_get(core_net_http_get_t *io);
```

- **API-16** `core_net_http_get` 必须只使用 HTTPS 并验证服务器证书（ESP-IDF 证书包；校验依赖有效系统时间，时间无效时应返回错误而不是跳过校验）。不跟随重定向；请求/响应大小与超时受上表约束；失败返回明确错误码，不得无限重试。
- **API-17** `core_net` 负责 Wi-Fi STA 启动、自动重连（有界退避）与状态上报；启动不等待网络成功。凭据由管理中心/设备配置流程经内部 API 写入 ESP-IDF Wi-Fi 配置存储；API/日志/协议响应不得回显密码。控制面写凭据仅允许 USB（04）。
- **API-18** 网络不可用/未配置时，依赖网络的服务必须报告不可用状态而不是阻塞系统；Wi-Fi 状态变化通过内部事件通知 `core_time`/`core_weather`/`core_control`，不直接调用 APP 回调。
- **API-19** 网络客户端不得被 APP 直接用于任意 URL/上传；Today 只通过 `core_weather` 获取天气，不直接调用 `core_net`（主设计 3.3 节/框架计划 4.4）。

**实现状态（4b，2026-12-31）**：`components/core_net` 已实现 `nomi/net.h` 公共类型与 `core_net_get_status`/`core_net_http_get`：

- `net_validate.c`：SSID 1..32 字节、密码 8..63 可见 ASCII 或 64 位 hex、仅 `https://` 且 URL ≤512 字节、拒绝空 host 以及控制/空白字符（URL 含 CR/LF/空格/制表符或 `https:///path`、`https://?x`、`https://#` 等均 `VALIDATION`）、响应缓冲非空且 cap 1..65536、timeout 0 取默认 5000 ms 或 1000..15000、`Accept` ≤64 可见 ASCII（拒绝 CR/LF）。`net_service.c`：UNCONFIGURED/DISCONNECTED/CONNECTING/CONNECTED/GOT_IP/FAILED 状态机、内部 `set/clear_credentials`（校验后交目标写入 ESP-IDF WiFi 配置，不保存/回显密码）、失败重连 1/2/4/8/16/30 秒封顶、GOT_IP 重置退避、状态查询与网络事件回调在锁外调用；清除凭据后（`configured=false`）忽略排队/迟到的 WiFi 事件，保持在 UNCONFIGURED，不会因陈旧 `GOT_IP` 复活 `configured/ip_ready` 或触发网络就绪回调。`net_http.c`：校验后仅在 `GOT_IP`/`ip_ready` 时调用 port；所有失败路径（校验/未启动/无 IP/超时/超 cap）均清零 `response_len`/`http_status`。
- 目标 `target/net_wifi_esp.c`：esp_netif/event loop/WiFi STA 初始化一次、`WIFI_STORAGE_FLASH` 凭据存储、WiFi/IP 事件转服务、`esp_timer` 退避重试；`target/net_http_esp.c`：`esp_http_client` + `esp_crt_bundle_attach` 证书校验、`disable_auto_redirect=true`、`max_redirection_count=0`、socket/读取超时 15 s（不是整事务墙钟上限，慢速滴流响应可超过）、响应上限 64 KiB、仅可选 `Accept` 头；完成 HTTP 事务（含非 2xx）返回 `ESP_OK` 并写 `http_status`/`response_len`；超 cap 返回 `BUFFER_TOO_SMALL`，连接/超时/不完整响应映射 `TIMEOUT`/`UNAVAILABLE`；不打印密码、响应正文或 URL 查询串；固定 1024 字节接收缓冲意味着超长响应头可能失败。
- **2026-12-31 交叉签名校验**：ipwho.is 使用交叉签名链（叶子 → GTS WE1 → GTS Root R4，再由 GlobalSign Root CA 交叉签名），ESP-IDF 6.0.2 默认证书包校验失败（mbedtls `-0x3000`）；`sdkconfig.defaults` 启用 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y` 后仍执行完整证书链校验并通过（不关闭校验、不使用明文 HTTP、不增加主机例外）；该选项使用 ESP-IDF 可信 CA 回调，按 Kconfig 说明约增加 700 B 堆使用。
- 启动接线：`app_main` 在 `core_time_target_start()` 之后、`core_ui_start()` 之前调用 `core_net_target_start()`；`main` 把网络就绪回调转给 `core_time_target_set_network_ready(bool)`，**`core_net` 不直接依赖 `core_time`**（避免组件环）。`app_sdk.h` **不转出 `nomi/net.h`**（API-19）。4a SNTP 加固：`time_sync_gate` 在锁内管理待同步/网络就绪/SNTP 初始化/请求序列状态，超时、成功、断网的结果判断与 `on_sync_result` 提交保持在同一锁内；`network_ready(false)` 停止定时器、清等待并提交 `on_sync_result(false, …, ESP_ERR_NOMI_UNAVAILABLE)`，保留 RTC 有效时间但 `synced=false`；`network_ready(true)` 初始化 SNTP 并请求同步，`BUSY` 时 5 s 重试；断网后迟到 SNTP 成功被忽略；SNTP 初始化期间并发的同步请求返回不可用。`test_core_time_service` 新增 `time_sync_gate` 串行化/取消/断网后迟到成功回归。
- 验证：CTest **25/25**（新增 `test_core_net_validate`/`service`/`http`）、ASan/UBSan 25/25、Python 45、门禁 5/5；目标镜像 **1769840 字节 / 0x1b0170**（factory 余量 `0x44fe90`/72%）、DIRAM 242833/341760（71.05%）。`0dddad0` 无凭据启动验证 `wifi started configured=0`、SNTP 延迟、`smoke`/App Shell 正常、无 panic/WDT/错误；有本地测试 WiFi 时（临时未提交自测，凭据不入库/日志）验证 CONNECTING→CONNECTED→GOT_IP→SNTP 成功（`valid=1 synced=1 state=1`）→ HTTPS 200（`https://www.example.com/` 临时自测端点，非产品路由）→ 清除凭据 `configured=0 ip_ready=0`/保留 RTC 有效时间 `synced=false` → 重新写入凭据、重连并在 60 s 限流后重新同步成功（评审修复后固件 `73d29ac` 以临时自测再次复验清除/重写路径）；纯净固件 `73d29ac` 启动/重启 `wifi started configured=1` 自动重连并 `SNTP sync ok`，`smoke` 正常、无错误；资源 `ui stack_hwm=1308 heap_free=6328772 psram_free=6243216 flushes=1`。**未验证/限制**：错误密码、TLS 证书校验失败/时间无效拒绝、HTTP 慢速滴流/超长响应头、超时竞态与断网（AP 不可达/网络丢失）后的重连/再同步设备路径未逐一验证；`core_weather`/控制面/Today 未实现；本切片不声称天气/控制面/产品固件完成。

## 5. `core_config`

职责：配置 schema 定义/校验、核心配置与 APP 配置的读写、版本与 generation、持久化封装、变更通知。

### 5.1 Schema 类型

```c
/* nomi/config.h */
typedef enum {
    CORE_CFG_TYPE_BOOL = 0,
    CORE_CFG_TYPE_INT,      /* int32_t，闭区间 [min_int, max_int] */
    CORE_CFG_TYPE_NUMBER,   /* 有限 double，闭区间 [min_number, max_number] */
    CORE_CFG_TYPE_STRING,   /* UTF-8，字节长度 <= max_length */
    CORE_CFG_TYPE_ENUM      /* 值必须为 options 中的一个 value */
} core_cfg_type_t;

typedef struct {
    const char *value;      /* 稳定 ASCII 值；[A-Za-z][A-Za-z0-9_./-]{0,31} */
    const char *label_zh;   /* 非空；<=64 字节 */
    const char *label_en;   /* 非空；<=64 字节 */
} core_cfg_option_t;

typedef struct core_config_setting {
    const char *id;         /* [a-z][a-z0-9_]{0,31} */
    core_cfg_type_t type;
    bool has_default;       /* APP schema 必须为 true；核心 schema 允许 false(可选) */
    bool default_bool;
    int32_t default_int;
    double default_number;
    const char *default_string; /* STRING 默认值或 ENUM 默认 value */

    int32_t min_int, max_int;
    double min_number, max_number;
    uint32_t max_length;    /* STRING 必填，1..1024 字节 */

    const core_cfg_option_t *options; /* ENUM 必填 */
    uint8_t option_count;             /* 1..8 */

    const char *unit;       /* 可 NULL；<=16 字节 */
    const char *label_zh;   /* 非空；<=64 字节 */
    const char *label_en;   /* 非空；<=64 字节 */
    const char *help_zh;    /* 可 NULL；<=160 字节 */
    const char *help_en;    /* 可 NULL；<=160 字节 */
} core_config_setting_t;

/* 供内部/控制面序列化与 patch 使用的值 */
typedef struct {
    const char *id;
    bool reset_to_default;  /* 对应 JSON null：重置（APP 回默认；核心可选字段变为未设置） */
    core_cfg_type_t type;   /* 不匹配 schema 时校验失败 */
    bool b;
    int32_t i;
    double n;
    const char *s;
} core_config_value_t;

typedef struct {
    uint32_t generation;
    uint32_t schema_version;
} core_config_patch_result_t;
```

**API-20** Schema 校验必须检查：字段数量、id 格式/唯一性、类型合法、默认值合法（若 `has_default`）、INT/NUMBER 范围有限且包含默认值、STRING `max_length`、ENUM 选项非空/唯一/default 在选项内、标签/帮助/单位长度限制。APP schema 的 `has_default` 必须为 true。校验失败视为 Descriptor 无效（02 SDK-03）。

**实现辅助（内部，非 APP 公共 API）**

以下函数位于 `components/core_config/private_include/nomi/config_internal.h`，供注册/控制面/后续配置引擎复用，不改变 API-21..25 的公开读写/patch 契约：

```c
esp_err_t core_config_validate_settings(const core_config_setting_t *settings,
                                        size_t count,
                                        size_t max_count,
                                        bool require_defaults);
esp_err_t core_config_validate_value(const core_config_setting_t *settings,
                                     size_t count,
                                     const core_config_value_t *value);
```

- `core_config_validate_settings`：按 API-20 校验；`settings == NULL && count == 0` 合法；`count > max_count` 或 `settings == NULL && count > 0` 返回 `ESP_ERR_NOMI_VALIDATION`；`require_defaults` 为真时每个字段的 `has_default` 必须为真；只返回 `ESP_OK` 或 `ESP_ERR_NOMI_VALIDATION`，无状态、不修改输入。字段规则以本节类型/注释与 API-20 为准；其中 STRING `max_length` 为 1..1024，ENUM 选项 `value` 为 `[A-Za-z][A-Za-z0-9_./-]{0,31}`（允许 `/`，用于 `Asia/Shanghai` 等时区值）且标签非空、各 ≤64 字节；`has_default=false` 时忽略默认值字段。
- `core_config_validate_value`：在已校验 schema 中按 `value->id` 查找并校验单值；空/未知 id、type 不匹配、非重置值的范围/长度/枚举/有限数失败均返回 `ESP_ERR_NOMI_VALIDATION`；`reset_to_default=true` 仍先校验 type，匹配后直接成功。它不检查重复项、跨字段约束、generation 或持久化；这些由后续 `core_config` patch 计划实现。

### 5.2 核心配置 schema（当前 v3；v2 新增位置来源，v3 新增显示亮度/自动熄屏）

核心设置由固件定义；`core.get_schema` 向管理中心上报同一份 schema。初始集合（Phase 0/产品评审可增加字段并升 schema 版本）：

| id | 类型 | 默认/可选 | 约束 | 说明 |
| --- | --- | --- | --- | --- |
| `language` | enum | `zh-CN` | `zh-CN`/`en-US` | 系统/APP 本地化语言 |
| `timezone` | enum | `Asia/Shanghai` | 初始 `Asia/Shanghai`/`UTC`，可随固件扩展 | 设备时区 |
| `weather_enabled` | bool | `true` | — | 是否启用天气抓取 |
| `weather_provider` | enum | `auto` | `auto`/`tencent`/`open_meteo` | `auto` 表示腾讯优先、Open-Meteo 回退 |
| `weather_latitude` | number | **可选（无默认）** | -90..90 | 与经度同时存在才视为位置已配置 |
| `weather_longitude` | number | **可选（无默认）** | -180..180 | 同上 |
| `weather_location_name` | string | **可选（无默认）** | 空或 UTF-8，<=64 字节 | 仅供显示；仅在手动坐标有效时覆盖显示名，不参与请求必需参数 |
| `weather_location_mode` | enum | `auto_ip` | `auto_ip`/`manual` | 位置来源（schema 2 新增）：`auto_ip` 手动经纬度优先、未设置时用公网 IP；`manual` 只用手动坐标 |
| `weather_units` | enum | `metric` | `metric`/`imperial` | 温度/风速单位展示（内部可统一为 SI） |
| `weather_refresh_minutes` | int | `30` | 10..180 | 自动刷新周期（分钟） |
| `display_brightness` | enum | `percent_100` | `percent_20`/`percent_40`/`percent_60`/`percent_80`/`percent_100` | 系统显示亮度百分比（schema 3 新增；R1 字母前缀值） |
| `screen_off_timeout` | enum | `off` | `off`/`seconds_60`/`seconds_120`/`seconds_300` | 自动熄屏超时（schema 3 新增；`off`=从不，UI 显示关闭/1/2/5 分钟） |

位置配置必须由经纬度成对设置；仅有一个或坐标范围非法时，控制面校验失败。`weather_location_mode`（schema 2 新增）默认 `auto_ip`：`auto_ip` 下手动经纬度仍优先，未设置手动坐标时使用 §6.2 的公网 IP 自动定位；`manual` 下只使用手动坐标，缺少坐标时天气服务状态为 `LOCATION_UNSET`。任何模式都不得猜测默认城市。schema 1 核心配置加载时缺失字段取默认 `auto_ip`，已有有效手动坐标继续优先；下一次成功 patch 写入 schema 2，schema 1 的 patch 返回 `ESP_ERR_NOMI_SCHEMA_VERSION`。

**实现状态（2027-01-01；核心 schema v3）**：已实现 `display_brightness`（enum：`percent_20`/`percent_40`/`percent_60`/`percent_80`/`percent_100`，默认 `percent_100`，亮度百分比）与 `screen_off_timeout`（enum：`off`/`seconds_60`/`seconds_120`/`seconds_300`，默认 `off`，自动熄屏秒数；执行期 R1 字母前缀值）。既有 `language` 等字段不变；v2 数据加载时缺失的新字段取默认，下一次成功 patch 写入 schema v3；当前 schema 版本为 3、12 字段。主机测试 `test_core_config_engine`/`test_shell_control` 覆盖默认/枚举/调节循环/持久化；详见过 [12](12-启动器与系统页面与本地控制设计.md) SHELL-05/07 与 [05](05-数据与存储格式规范.md) §4.2。

### 5.3 读取 API

```c
/* 核心设置（任意任务，内存读取，不阻塞） */
esp_err_t core_config_get_core_bool(const char *id, bool *out);
esp_err_t core_config_get_core_int(const char *id, int32_t *out);
esp_err_t core_config_get_core_number(const char *id, double *out);
esp_err_t core_config_get_core_string(const char *id, char *out, size_t *inout_len);
esp_err_t core_config_get_core_enum(const char *id, char *out, size_t *inout_len);
esp_err_t core_config_get_core_generation(uint32_t *generation);
```

```c
/* APP 配置（由 app_sdk 封装为 app_config_get_*；app_id 必须已注册） */
esp_err_t core_config_get_app_bool(const char *app_id, const char *key, bool *out);
esp_err_t core_config_get_app_int(const char *app_id, const char *key, int32_t *out);
esp_err_t core_config_get_app_number(const char *app_id, const char *key, double *out);
esp_err_t core_config_get_app_string(const char *app_id, const char *key, char *out, size_t *inout_len);
esp_err_t core_config_get_app_enum(const char *app_id, const char *key, char *out, size_t *inout_len);
esp_err_t core_config_get_app_generation(const char *app_id, uint32_t *generation);
esp_err_t core_config_get_app_schema_version(const char *app_id, uint32_t *version);
```

- **API-21** 读取只返回当前有效值（已校验/已提交）；未知 key 返回 `ESP_ERR_NOMI_NOT_FOUND`；类型用错返回 `ESP_ERR_NOMI_VALIDATION`。每个 getter 只接受对应类型：`core_config_get_core_string` 仅 STRING、`core_config_get_core_enum` 仅 ENUM，APP 同理。字符串/enum 输出 `*inout_len` 是容量/输出实际字节数（含 NUL）；容量不足返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写回所需长度且不写 `out`。APP 必须通过 `app_sdk` 的 `app_config_get_*` 读取自身配置（由 `app_ctx_t` 取得自身 app_id）；`core_config_get_app_*` 传入的 app_id 必须先注册且格式合法，APP 代码不得传入其他 APP 的 id。归属隔离由 SDK/API 约定、代码评审和测试保证，不是运行期沙箱（`NFR-04`）。
- **API-22** 核心可选字段未设置时，读取返回 `ESP_ERR_NOMI_NOT_FOUND`；APP 配置因默认值必填，不会出现未设置（除非加载失败时回退默认并记录）。

### 5.4 内部写 API（仅 `app_shell`/`core_control` 使用）

```c
/* nomi/config_internal.h */
const core_config_setting_t *core_config_core_schema(size_t *out_count);
typedef void (*core_config_listener_fn_t)(const char *app_id, void *ctx);
typedef struct {
    const core_storage_nvs_backend_t *nvs;
} core_config_config_t;
esp_err_t core_config_configure(const core_config_config_t *config);
esp_err_t core_config_add_listener(core_config_listener_fn_t listener, void *ctx);
esp_err_t core_config_remove_listener(core_config_listener_fn_t listener, void *ctx);

esp_err_t core_config_register_app(const char *app_id, uint32_t settings_version,
                                   const core_config_setting_t *settings, size_t count);
esp_err_t core_config_app_patch(const char *app_id, uint32_t schema_version,
                                bool has_expected_generation, uint32_t expected_generation,
                                const core_config_value_t *values, size_t count,
                                core_config_patch_result_t *result);
esp_err_t core_config_core_patch(uint32_t schema_version,
                                 bool has_expected_generation, uint32_t expected_generation,
                                 const core_config_value_t *values, size_t count,
                                 core_config_patch_result_t *result);
```

**API-23** Patch 语义：

1. 校验目标（APP 已注册/核心 schema）、`schema_version` 匹配、`expected_generation`（若提供）、所有 value（未知 id、类型、范围、长度、枚举、跨字段约束如经纬度成对）——全部通过后才写入。
2. 支持部分更新：`values` 只含要修改的 id；`reset_to_default=true` 重置该字段（APP 回默认值；核心可选字段变为未设置）。空 patch 不改变任何值，仍应返回当前 generation（不得写入/递增）。
3. 持久化成功（NVS/原子文件）后，更新内存有效值与 generation（递增 1；0 保留给“尚无持久化配置”）；失败保持旧值/旧 generation。
4. 成功后按注册顺序调用 Core listener（不含 APP 回调）；由 App Shell 负责对活动 APP 投递 `on_config`（02 SDK-11..13）。
5. 同一配置写入必须串行化；`expected_generation` 冲突返回 `ESP_ERR_NOMI_CONFLICT` 并在结果中返回当前 generation（控制面层组装当前值/冲突详情）。
6. patch 的 `schema_version` 与当前注册版本不匹配、或对已加载到更高版本而处于只读的配置发起 patch，返回 `ESP_ERR_NOMI_SCHEMA_VERSION` 且不修改文件；加载更高版本文件本身成功但只读（使用默认/可识别值）。
7. 同一 patch 数组出现重复 id 返回 `ESP_ERR_NOMI_VALIDATION`；所有值/重复项校验通过后才应用并写入。核心经纬度等跨字段约束按**应用补丁后的最终状态**检查（仅一项存在即 `VALIDATION`）。
8. 空 patch 仍校验 `schema_version`/`expected_generation`；成功后返回当前 generation，不写入/不递增/不调用 listener。
9. generation 达到 `UINT32_MAX` 后再进行非空 patch 返回 `ESP_ERR_NOMI_CONFLICT` 并返回当前 generation，不写入。
10. 持久化前的序列化超过核心 blob 8 KiB、APP 文件 16 KiB 或 APP `values` 8 KiB 时返回 `ESP_ERR_NOMI_QUOTA`，不写存储；JSON/值校验失败也不得留下部分更新。
11. 只有成功且非空的 patch 才按注册顺序调用 listener；任何失败（含持久化失败）不改变内存有效值/generation，不调用 listener。

**API-24** 配置变更 listener：内部 API。listener 在提交成功的调用任务上下文被按注册顺序调用；成功且非空的 Core patch 传 `app_id = NULL`，成功且非空的 APP patch 传对应 app_id；不触发 APP `on_config`（由 App Shell 消费 listener/APP 状态后投递）。listener 不得阻塞、不得访问 LVGL、不得重入 patch。用于 `core_time` 重新应用时区、`core_weather` 重新读取天气设置等。

**API-25** `core_config` 负责调用 `core_storage` 完成文件/NVS 原子写与恢复（格式见 05）；不在 API 层暴露裸文件路径。核心配置写 NVS `nomi_cfg`/`core`，APP 配置经内部辅助写 `/data/apps/<app_id>/config.json`；核心 blob 超过上限或校验失败时按 05 回退默认并记录；不得扩大 NVS 用途到 APP 大配置。JSON 编解码使用 vendored cJSON v1.7.19（MIT），由 `core_config` 私有封装，cJSON 类型不暴露到公共头。

**实现口径（2026-12-31 主机层）**

- `core_config_configure` 校验 NVS 后端（`get_blob`/`set_blob`/`commit`）后清空旧 APP/listener 并加载核心 blob；blob 缺失、JSON/外层格式无效、NVS 读取错误或缓冲不足均回默认值/generation=0 并返回 `ESP_OK`；`format_version > 1` 或 `schema_version > 3`（当前核心 schema 支持版本为 3）时有效值取可识别字段/默认、`read_only=true`，原 blob 保留；schema 1/2/3 可加载（旧 schema 缺失字段取默认），下次成功 patch 写入当前 schema 3；高版本识别先于后续 header 的严格校验：`format_version > 1` 时允许缺少/改变 `schema_version`/`generation`/`app_id`，只要 `format` 匹配即仍按只读保留；高于当前支持版本的 `schema_version` 可缺少 `generation`，但 APP `app_id` 仍需匹配。非法配置返回 `VALIDATION` 且不覆盖先前状态；内存分配失败返回 `ESP_ERR_NO_MEM`。
- 核心 schema 当前为 v3、12 字段（§5.2；v1/v2 按默认值兼容加载）；`core_config_core_schema` 返回静态表，可用 `core_config_validate_settings(..., 32, false)` 校验。`core_config_add_listener` 追加（重新 configure 清空），无 listener 槽位上限但分配失败返回 `ESP_ERR_NO_MEM`；`core_config_remove_listener(listener, ctx)` 移除首个匹配的 listener（未配置 `NOT_READY`、参数空 `VALIDATION`、不存在 `NOT_FOUND`、成功 `OK`），供 App Shell 在重复 configure/start 时避免 listener 累积。
- 读取错误优先级：未配置 `NOT_READY` → 参数/类型/格式 `VALIDATION` → 未知 key/未注册 APP/核心可选未设置 `NOT_FOUND`；字符串/enum 容量不足 `BUFFER_TOO_SMALL` 写回所需长度。App schema 版本 getter 返回注册的 Descriptor 版本；旧文件 schema 版本只影响加载/迁移，不影响 getter。
- APP 注册：`core_config` 未配置或 `core_storage` 未配置返回 `NOT_READY` 且不留下 APP 状态；非法 app_id/版本/APP schema（`require_defaults=true`）/重复注册返回 `VALIDATION`。注册通过 `core_storage` 内部受管文件辅助加载；缺失/损坏/旧 schema/高版本只读按 05 DATA-08；NVS/文件 I/O 错误（非 `NOT_READY`）回默认值并注册成功；高版本格式/schema 文件只读且后续 patch `SCHEMA_VERSION`。
- patch 顺序：目标/版本/只读 → expected generation → 校验（重复 id、类型/范围/枚举/长度、跨字段最终状态）→ 复制当前值并应用 → 序列化（大小上限）→ 持久化 → 成功才替换快照/递增 generation/调用 listener。`result` 必须非 NULL；目标存在时失败也会返回当前 generation/schema_version；空 patch 按第 8 条返回当前值。
- 主机层不实现锁/并发保护；配置引擎使用堆内存保存快照、APP 表和字符串（受上面大小/数量上限约束），FreeRTOS 串行化、真实 NVS/FATFS 与目标断电测试归 2d/后续计划。
- 高版本识别只覆盖读取上限内的数据（核心 blob ≤8 KiB、APP 文件 ≤16 KiB）；超过上限的 blob/文件按大小限制回退为默认且可写。写入前识别超限高版本文件、禁止覆盖仍为未完成项（记录为 2026-12-31 计划评审裁决）；2d-a 已接入真实 NVS/FATFS 目标后端，但未实现该识别。
- **APP 管理状态持久化（3a，2026-12-31）**：`components/core_config/private_include/nomi/config_internal.h` 新增内部类型/API：
  ```c
  #define CORE_CONFIG_APPS_STATE_MAX (4u * 1024u)
  #define CORE_CONFIG_APP_ID_MAX_LEN 24u
  typedef struct { char *app_id; bool enabled; } core_config_app_enabled_t;
  typedef struct {
      uint32_t generation;
      char *current;
      core_config_app_enabled_t *enabled;
      size_t enabled_count;
      char **order;
      size_t order_count;
  } core_config_apps_state_t;
  esp_err_t core_config_apps_state_load(core_config_apps_state_t *out);
  esp_err_t core_config_apps_state_save(const core_config_apps_state_t *state,
                                        uint32_t *out_generation);
  void core_config_apps_state_free(core_config_apps_state_t *state);
  const core_storage_nvs_backend_t *core_config_internal_nvs(void);
  ```
  `load` 从 NVS `nomi_cfg`/`apps` 读取并严格解析 `nomi.apps-state` v1（05 §4.3；复用 core_config 私有 cJSON/严格 JSON 规则）：缺失/JSON 或字段无效/超过 4 KiB → 默认状态（generation=0、current=NULL、enabled/order 空）并返回 `ESP_OK`（不写回原 blob）；`format_version > 1` 返回 `ESP_ERR_NOMI_SCHEMA_VERSION`，保留原 blob，调用方不得覆盖。`save` 校验 id 格式/重复、current、序列化 ≤4 KiB（超出 `QUOTA`）、generation 溢出（`CONFLICT`）；已有更高 `format_version` blob 或超过 NVS 读取上限（无法检查版本）的 blob 时返回 `SCHEMA_VERSION` 且不覆盖；`load` 对超大 blob 返回默认状态；NVS 写失败返回底层错误且 `*out_generation` 不变；成功写入后 generation+1 并返回。本 API 与 getter 仅内部使用：主机测试通过 include 路径访问，目标接入时须仅以显式 PRIVATE include 加入（尚未接线），不进入公开 `INCLUDE_DIRS`、不暴露给 `app_sdk`/APP；`core_config_validate_settings` 同样由 Registry 通过该私有头复用。当前 `core_config` 未配置时返回 `NOT_READY`；尚未接入 `core_log` 记录回退/损坏日志。

### 5.5 核心设置值生效

- 配置提交成功后：`language` 由 App Shell/System UI 在 UI 任务应用；`timezone` 由 `core_time` listener 立即应用；天气相关由 `core_weather` listener 重新配置并视情况触发刷新。上述副作用失败必须记录并让配置仍保持已持久化的有效值；下次启动重新应用。
- 管理中心/控制面响应在持久化成功且内存有效值更新后返回；不等待 APP `on_config` UI 刷新（SDK-11）。

## 6. `core_weather`

### 6.1 归一化模型

```c
/* nomi/weather.h */
typedef enum {
    CORE_WEATHER_COND_UNKNOWN = 0,
    CORE_WEATHER_COND_CLEAR,
    CORE_WEATHER_COND_PARTLY_CLOUDY,
    CORE_WEATHER_COND_CLOUDY,
    CORE_WEATHER_COND_OVERCAST,
    CORE_WEATHER_COND_RAIN,
    CORE_WEATHER_COND_SHOWER,
    CORE_WEATHER_COND_SNOW,
    CORE_WEATHER_COND_SLEET,
    CORE_WEATHER_COND_FOG,
    CORE_WEATHER_COND_HAZE,
    CORE_WEATHER_COND_WINDY,
    CORE_WEATHER_COND_THUNDERSTORM
} core_weather_cond_t;

typedef enum {
    CORE_WEATHER_PROVIDER_NONE = 0,
    CORE_WEATHER_PROVIDER_TENCENT,
    CORE_WEATHER_PROVIDER_OPEN_METEO
} core_weather_provider_t;

typedef enum {
    CORE_WEATHER_ERROR_NONE = 0,
    CORE_WEATHER_ERROR_LOCATION_UNSET,
    CORE_WEATHER_ERROR_WAITING_NETWORK,
    CORE_WEATHER_ERROR_WAITING_TIME,
    CORE_WEATHER_ERROR_PROVIDER,
    CORE_WEATHER_ERROR_PARSE,
    CORE_WEATHER_ERROR_STORAGE,
    CORE_WEATHER_ERROR_TIMEOUT,
    CORE_WEATHER_ERROR_UNSUPPORTED,
    CORE_WEATHER_ERROR_LOCATION_FAILED
} core_weather_error_t;

typedef struct {
    bool available;               /* 存在最后有效数据（可能过期） */
    bool fresh;                   /* available 且 now < valid_until */
    bool fetching;                /* 正在刷新 */
    core_weather_provider_t provider;
    int64_t fetched_at;           /* 上次成功抓取的 UTC 秒 */
    int64_t observed_at;          /* 提供方观测时间（UTC 秒）；未知为 0 */
    int64_t valid_until;          /* 过期时间（UTC 秒）；由刷新策略/TTL 决定 */
    core_weather_error_t last_error;
    core_weather_cond_t condition;
    int16_t provider_condition_code; /* 提供方原始天气码；未知 -1 */
    float temperature_c;
    float temp_min_c;             /* 当天最低；未知用 NAN */
    float temp_max_c;             /* 当天最高；未知用 NAN */
    uint8_t humidity_pct;         /* 0..100；has_humidity=false 时未知（值为 0） */
    float wind_speed_kmh;         /* km/h；has_wind_speed=false 时未知（值为 0） */
    uint16_t wind_direction_deg;  /* 0..359；未知 0xFFFF */
    char location_name[64];       /* UTF-8，空串表示未知 */
    bool has_humidity;            /* 湿度值有效；0% 是合法值 */
    bool has_wind_speed;          /* 风速值有效；0 km/h 是合法值 */
} core_weather_snapshot_t;

typedef struct core_weather_sub core_weather_sub_t;
typedef void (*core_weather_cb_t)(const core_weather_snapshot_t *snapshot, void *user_ctx);

esp_err_t core_weather_get_snapshot(core_weather_snapshot_t *out); /* 任意任务，非阻塞 */
esp_err_t core_weather_request_refresh(void);                      /* 任意任务，非阻塞 */
esp_err_t core_weather_subscribe(core_ui_scope_t *scope, core_weather_cb_t cb,
                                 void *user_ctx, core_weather_sub_t *sub); /* UI 任务 */
esp_err_t core_weather_unsubscribe(core_weather_sub_t *sub);        /* UI 任务 */
```

- **API-26** `get_snapshot` 复制快照；无数据时返回 `ESP_OK` 且 `available=false`，用 `last_error` 表达原因（仅手动模式缺坐标的 `LOCATION_UNSET`、自动定位失败且无旧位置的 `LOCATION_FAILED`、等网络/等时间等）；不得返回管理中心数据，不得静默把错误显示为成功。`fresh` 在系统时间无效时不得标记为真（视为过期/未知）。
- **API-27** 订阅回调由 `scope` 投递到 UI 任务；同一订阅的回调不得并发；允许合并/丢弃中间快照，保证至少最终状态（或最新状态）可达；回调指针只在回调期间有效；`unsubscribe` 返回后不得再启动该订阅的新回调（已开始的一次可完成）；scope 销毁自动取消订阅。`core_weather_sub_t` 的存储由调用方提供，注册/退订都在 UI 任务调用。4c 实现中公开结构体含 `void *node`/`uint32_t token` 两个私有字段，仅由 `core_weather` 维护；调用方必须零初始化并保持同一对象地址，不得读取或改写字段；`unsubscribe` 成功后清零调用方句柄字段；scope 自动清理不回写调用方存储（旧句柄由调用方自行清零或忽略），重复退订返回 `ESP_OK`。最多 8 个活动订阅；重复句柄返回 `ESP_ERR_NOMI_CONFLICT`，节点满返回 `ESP_ERR_NOMI_QUEUE_FULL`，非 UI 任务调用 subscribe/unsubscribe 返回 `ESP_ERR_NOMI_NOT_READY`。**4c 评审修复后的实现语义**：每次 publish 都更新待投递快照（即使已有投递排队），dispatch 交付最新快照并按当前时间计算 `fresh`；UI 队列满时保留待投递状态并由后续 `core_weather_service_step` 重试；scope 自动清理不写回调用方存储，调用方存储在 subscribe/unsubscribe 调用期间有效即可；`unsubscribe` 对 cancel/cleanup-remove 的错误传播，失败时保留节点直到 scope cleanup 释放。
- **API-28** 刷新策略：配置 `weather_enabled` 为 false 时不请求；`weather_provider=auto` 时按腾讯→失败回退 Open-Meteo；强制 provider 时只使用该源，失败显示错误而不静默换源（可显示 provider 状态）。刷新周期取 `weather_refresh_minutes`；失败采用有界退避（基线 1/5/15 分钟封顶，Phase 0 校准）；手动刷新合并进行中的请求。位置来源按 `weather_location_mode`：有手动坐标（`auto_ip` 或 `manual`）时优先使用手动位置且不请求 IP 定位；`auto_ip` 且无手动坐标时先按 §6.2 完成公网 IP 定位（需 `weather_enabled`、`core_net` 为 `GOT_IP && ip_ready`、系统时间有效），再以定位坐标刷新天气；`manual` 且无手动坐标直接报告 `LOCATION_UNSET` 且不请求 IP。`auto_ip` 定位失败且没有旧自动位置时报告 `LOCATION_FAILED` 并沿用 1/5/15 分钟退避；已有旧自动位置（缓存或上次成功）时保留旧位置/快照继续天气刷新，不把旧位置冒充新定位结果。失败保留最后有效缓存（`available=true`，按 `valid_until` 显示 stale，并置 `last_error`）；成功写入缓存（05）。
- **API-29** 提供方适配器必须是 `core_weather` 私有实现；对上层只暴露归一化模型。适配器契约：输入经纬度/位置配置/超时/响应缓冲；输出归一化数据或明确错误；不直接调用 LVGL/APP 回调；不访问管理中心；请求 URL/请求头/字段解析/天气码映射和证书依赖在天气实现规格（Phase 0 PoC）中冻结并验证。4c 已将核验后的 Open-Meteo、BigDataCloud、腾讯 `wis.qq.com` 端点/字段/头/超时/证书依赖冻结在 §6.2；测试夹具保存在 `tests/host/weather_fixtures.h`（合成/脱敏）。后续接口变更必须同步更新本规格、夹具与合同测试。
- **API-30** 天气配置变化（位置/单位/提供方/刷新周期/开关/`weather_location_mode`）由 `core_config` listener 通知；位置变化后不得把旧位置缓存标记为新位置可用，应清空有效位置标记并等待新刷新；手动坐标或模式改变时清除自动位置检查状态与旧快照（避免旧位置缓存冒充新来源）；`weather_location_name` 仅在手动坐标有效时覆盖显示名，自动模式显示名来自自动定位结果；单位转换属于展示层/Core 约定，缓存统一存 SI/摄氏度。

### 6.2 实现状态（4c，2026-12-31）

`components/core_weather` 已实现 `nomi/weather.h`（公共模型与四个 API）、私有 `weather_parse.c`/`weather_cache.c`/`weather_provider.c`/`weather_service.c`/`weather_config.c` 与目标 `target/weather_task_esp.c`。组件依赖为 `REQUIRES core_common core_ui`，`PRIV_REQUIRES cjson core_net core_config core_storage core_time esp_timer`；`cjson` 仅用于私有解析/缓存编解码，不进入公开头；`app_sdk.h` 已转出 `nomi/weather.h` 并提供 `app_weather_subscribe/unsubscribe`，仍不转出 `nomi/net.h`。`weather` 任务为 8192 字节栈/优先级 3/核 0，订阅 TWDT 并在 HTTP 与缓存读写前后、主循环前后喂狗；目标在 `core_net_target_start()` 之后、`core_ui_start()` 之前启动天气服务。

**提供方与请求冻结（4c）**：

```text
Open-Meteo:
https://api.open-meteo.com/v1/forecast?latitude=<lat:%.4f>&longitude=<lon:%.4f>
  &current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,wind_direction_10m
  &daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto
BigDataCloud 反查:
https://api.bigdatacloud.net/data/reverse-geocode-client?latitude=<lat:%.4f>&longitude=<lon:%.4f>&localityLanguage=zh
腾讯:
https://wis.qq.com/weather/common?source=pc&weather_type=observe%7Cforecast_24h&province=<percent-encoded>&city=<percent-encoded>
```

- 请求仅设置 `Accept: application/json`，`timeout_ms=8000`，响应缓冲上限 8192 字节；经 `core_net_http_get` 使用 HTTPS 证书包校验、禁重定向；不发送 API Key、`Referer`、`User-Agent` 或其他自定义头；日志不打印响应正文、URL 查询串或精确位置。
- Open-Meteo 映射：`current.temperature_2m`（必填，°C）、`current.weather_code`（必填 WMO 整数，映射 `condition` 并存 `provider_condition_code`）、`current.relative_humidity_2m`（可选 0..100 整数）、`current.wind_speed_10m`（可选 0..500 km/h）、`current.wind_direction_10m`（可选 0..359 整数）、`daily.temperature_2m_max/min` 数组首项（可选，缺失为 NAN）；`current.time` 结合根 `utc_offset_seconds` 转为 UTC `observed_at`。
- BigDataCloud 反查只保留在内存：`principalSubdivision` 作为 province，`city` 为空回退 `locality`，province 为空回退 city；两者均空则失败。`weather_location_name` 仅用于显示，不参与腾讯请求。
- 腾讯映射：根 `status` 必须为 200；`data.observe.degree` 为必填温度；`humidity` 可选 0..100；`wind_power` 风级字符串映射 km/h、`wind_direction_name` 映射角度；`data.observe.weather` 与 `data.forecast_24h["0"].day_weather` 中文天气描述映射 `condition`；`day_weather_code` 优先、回退 `observe.weather_code` 存 `provider_condition_code`；`min_degree`/`max_degree` 为当天最低/最高；`observe.update_time` 按 UTC+8 解析为 `observed_at`。
- 公开 `core_weather_provider_t` 仍只有 `NONE`/`TENCENT`/`OPEN_METEO`；内部 `weather_provider_setting_t` 另有 `AUTO`/`TENCENT`/`OPEN_METEO` 用于配置。`auto` 先完成 BigDataCloud 反查再请求腾讯，任一步失败才回退 Open-Meteo；强制 provider 不跨源；两端均失败返回最后的 Open-Meteo 错误。快照/缓存 `provider` 记录实际成功来源。
- HTTP 错误映射：非 200/连接不可用/其他提供方错误（含响应容量不足）映射 `PROVIDER`，超时映射 `TIMEOUT`，响应空/超限/畸形/字段校验失败映射 `PARSE`，不支持设置映射 `UNSUPPORTED`，缓存写入失败映射 `STORAGE`。

**缓存、刷新与订阅（4c）**：

- `/data/weather/cache.json` 由 `weather_cache_encode/decode` 编解码，≤8 KiB；经 `core_storage_weather_cache_load/write` 受管原子路径读写，使用独立 8 KiB verify 缓冲，写入前要求 `/data` 空闲 ≥ 缓存长度 + 64 KiB；不直接访问 FATFS。缓存位置与当前配置经纬度差 ≤1e-6 度才加载（运行时位置变更使用同一容差）；provider 不同但位置匹配可作为最后有效数据；损坏/版本不支持/位置失配丢弃；`available=true` 且 `fresh` 由 `time_valid && now < valid_until` 动态计算（get_snapshot 与订阅回调均按当前时间计算）；缺失可选字段写为省略，不写 NaN/Infinity/null；`humidity_pct=0`/`wind_speed_kmh=0` 的显式值与未知值通过快照/缓存的 `has_humidity`/`has_wind_speed` 区分（0 是合法值）；位置名 UTF-8 安全截断到 63 字节（不产生半个码点）；缓存解码对时间戳上界 253402300799（9999-12-31 UTC）与 JSON 嵌套深度 8 做拒绝。设备验证已确认腾讯缓存跨重启加载；Open-Meteo 缓存写入未单独回读验证。
- 刷新条件（4c 手动坐标路径；`auto_ip` 自动定位见下方 2026-12-31 节）：`weather_enabled=true`、有可用位置（手动坐标或已取得的自动位置）、`core_net` 为 `GOT_IP && ip_ready`、系统时间有效；不满足分别报告 `LOCATION_UNSET`（仅 `manual` 缺坐标）/自动定位的 `LOCATION_FAILED`/`WAITING_NETWORK`/`WAITING_TIME`（同一错误状态不重复发布相同快照），不发起 HTTP。周期取 `weather_refresh_minutes`（10..180，默认 30）；失败退避 1/5/15 分钟封顶，成功后重置；手动刷新合并进行中的请求；provider/refresh/enabled/仅位置名变化都会递增 generation，使在途旧响应丢弃（仅位置名变化保留刷新计时），缓存写入前再次检查 generation；成功先更新内存和 `valid_until`，再写缓存，缓存失败保留快照并置 `STORAGE`；失败保留最后有效快照及缓存并置相应错误。若配置在缓存编码/写入的锁外窄窗口内变化，旧位置缓存可能被短暂写入，下次启动按位置失配丢弃；不把该窗口描述为完全消除。
- `core_weather_get_snapshot` 非阻塞复制快照，`request_refresh` 非阻塞；订阅仅 UI 任务，最多 8 个，绑定 scope cleanup/cancel，回调在 UI 任务且不在服务锁内执行，可合并中间快照；scope 销毁自动终止订阅；`unsubscribe` 返回后不再启动新回调。`weather_units` 不参与 4c 计算/缓存，Core 快照与缓存统一 °C/km/h；Today 自 2026-12-31 起在展示层按 `weather_units` 转换（不重新请求、不回写快照）。
- 目标 `weather` 任务的 TWDT 校准：4c 真机 Open-Meteo TLS 证书校验约 8.6 s，超过原 5 s 基线；按 ARC-29 将全局 TWDT 校准为 15 s，并在 HTTP、缓存 load/write 前后与主循环前后喂狗；未禁用 TWDT。当前 `sdkconfig.defaults` 未启用 `CONFIG_ESP_TASK_WDT_PANIC`，TWDT 触发时仍输出任务/回溯日志而非自动 panic；panic/复位行为待后续 Phase 0 校准。
- 解析健壮性：解析 Open-Meteo/腾讯/BigDataCloud 响应与加载缓存前先做独立 JSON 嵌套深度检查（上限 8，跳过字符串/转义），避免 8 KiB 任务栈上 cJSON 递归过深；`utc_offset_seconds` 缺失/非法时 `observed_at=0`（未知），daily 首项为 null 时对应温度为 NAN；HTTP 的 8000 ms 是 `core_net` 的 socket/读取超时而非整事务墙钟上限，慢速滴流可能超过 15 s TWDT（`core_net` 既有局限，4c 未增加总 deadline；TWDT panic 未启用时表现为日志/任务占用）。
- 主机验证：CTest 30/30（`test_core_weather_parse`/`provider`/`service`/`config`，以及扩展的 `test_core_ui_scope`/`test_core_weather_service`/`test_app_sdk`），ASan/UBSan 30/30、Python 45、门禁 5/5。设备验证：ESP32-S3 真实 Open-Meteo 与腾讯均成功、缓存重启加载、默认位置未设置不请求、无 panic/WDT/错误；未验证 auto 真实回退、强制 provider 失败、TLS/断网/时间无效等待、定时刷新/退避/手动刷新合并的设备负向路径；`T-INT-WEATHER-01` 保持部分覆盖。Today UI/控制面/`core_log` 不在 4c 范围。

**4c fresh 评审修复（2026-12-31）**：评审结论 0 Critical / 5 Important / 8 Minor；Important 修复为：订阅每次 publish 更新最新待投递快照且队列满后重试、回调 `fresh` 动态计算、scope/退订不再在释放后写调用方存储、`unsubscribe` UI 任务校验与 scope 错误传播、JSON 嵌套深度上限 8。Minor 处理包括位置容差统一、缓存 0 值 has 标志、位置名变化 generation、等待状态去重发布、缺失 offset 与 daily null、时间戳上界、UTF-8 截断回归、文档校准/慢速滴流说明；`core_net` 整事务 deadline 与历史章节旧措辞保留为后续事项。**

**Today 使用与验证（2026-12-31）**：Today 通过 `core_weather_get_snapshot` 读取快照、`app_weather_subscribe` 订阅 UI 任务回调，使用 `has_humidity`/`has_wind_speed` 区分缺失与合法 0；`weather_enabled=false` 隐藏整个天气块，`available=false` 显示占位与 `--`，`available=true` 保留数据并按 `last_error`/`fresh`/时间有效性显示状态（详见 `docs/apps/today/功能设计.md` §3.3）。目标构建后主机 CTest **31/31**（新增 `test_today_model` 7 函数，扩展 `test_core_weather_service` 断言语义）、ASan/UBSan **31/31**、Python **46**；真机最终干净固件 sha256 `86f9831919b13f389c4190779e36ed43f9671238a1928f9583ee88a3a25f8d5d`、镜像 `0x1bb1b0`、DIRAM `261073/341760`，自测真实 Open-Meteo 通过订阅显示（`provider=2 cond=4 temp=5 min=3 max=12 hum=82 has_hum=1 wind=18 has_wind=1`），无 panic/WDT/错误。4c 的其他设备负向路径（auto 真实回退/强制 provider 失败/TLS 负向/断网/时间无效等待/刷新退避合并）仍未验证；`T-INT-WEATHER-01` 保持部分覆盖。


**IP 自动定位与手动覆盖（2026-12-31，核心 schema 2）**

- 新增私有 `weather_location.c/h`：固定请求 `https://ipwho.is/?lang=zh-CN`，仅设置 `Accept: application/json`、`timeout_ms=8000`、响应上限 **2048 字节**（实际 cap=min(caller_cap, 2048)）；仅接受 HTTP 200、响应长度 1..cap。解析先做 JSON 嵌套深度 ≤8；根 `success` 必须为布尔 `true`；`latitude`/`longitude` 必须是有限数且分别位于 -90..90/-180..180；`city`/`region`/`country` 若存在必须是字符串（缺失/null 视为空），显示名按 city→region→country 选第一个非空值并 UTF-8 安全截断至 63 字节；无有效名称时允许空名但坐标必须有效；其他字段（包括 IP）一律忽略。任何请求/状态/解析错误返回非 `ESP_OK`，由服务映射为 `LOCATION_FAILED`；不记录/持久化公网 IP、原始响应、查询 URL 列表或位置历史，不发送 API Key、Cookie、设备标识或 MAC。
- 位置来源状态机：`weather_location_mode=AUTO_IP`（默认）且无手动坐标时启用自动定位；`weather_enabled=false` 不定位；网络未就绪/时间无效分别报告 `WAITING_NETWORK`/`WAITING_TIME` 并保持待检查；网络就绪且时间有效后请求一次，成功后同一网络会话不周期重查；网络丢失/恢复重新置为待检查并重查。启动时未检查；加载 `auto_location=true` 缓存会先将其坐标/名称用于显示并保持待检查，网络/时间就绪后重新定位一次。定位成功坐标与上次自动位置不同（或无旧位置）时清空旧天气快照并安排下一次天气抓取；坐标相同只更新名称/检查状态，保留仍有效的天气/缓存。定位请求在途时配置 generation 变化必须丢弃结果。定位失败且无旧自动位置时报告 `LOCATION_FAILED` 并沿用 1/5/15 分钟退避；已有旧自动位置时保留旧位置与快照并继续天气刷新，不新增可见错误、不把旧位置当作新定位结果。
- 缓存（05 §6）：自动定位成功后的天气缓存保存实际自动坐标/名称并写根字段 `"auto_location": true`；手动坐标/`manual` 模式天气缓存省略该字段。自动模式下无手动坐标时仅加载 `auto_location=true` 的缓存；手动坐标有效时仅加载 `auto_location=false` 且坐标匹配的缓存；`manual` 模式无坐标不加载自动缓存。`auto_location` 缺失视为 false，存在但非 bool 视为无效缓存。缓存文件（`/data/weather/cache.json`）与 8 KiB 上限不变。
- Today：不直接网络/定位/缓存；只消费快照。`available=false` 且 `LOCATION_FAILED` 显示 `定位失败`/`Location unavailable` 与占位 `--`；`available=true` 且 `LOCATION_FAILED` 保留数据并显示同一状态行（优先于 `离线`/过期文案，即使系统时间无效）；`LOCATION_UNSET` 仅用于手动模式缺坐标。Today 私有字体已加入 `定位失败` 字形（`today_small_16/20/22` 与生成头文件重新生成），定位结果名仍受既有字符覆盖检查（不可渲染则省略位置名，不影响数值）。
- TLS 依赖：如 core_net 目标的交叉签名校验说明，`sdkconfig.defaults` 启用 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CROSS_SIGNED_VERIFY=y`；证书验证保持开启。
- 主机验证（2026-12-31）：CTest **31/31**、ASan/UBSan **31/31**、Python **46**（`run_all.py` 最终结果见本计划 Task 7）；新增/扩展 `test_core_weather_parse`（IP 定位解析/请求 fixture/失败类型/2048 上限/UTF-8 截断、缓存 `auto_location` true/false/缺失/非 bool）、`test_core_weather_service`（9 个新状态机测试：自动定位→天气、网络/时间等待、手动覆盖、manual 缺位置、定位失败 1/5/15 退避、旧自动位置保留、缓存重校验/换位置、手自动切换、配置变化丢弃）、`test_core_weather_config`（默认 auto_ip/patch manual/schema 1 旧配置手动坐标优先）、`test_today_model`（LOCATION_FAILED 中英文/数据保留/时间无效优先状态行）；目标构建无 warning/error。
- 设备验证（2026-12-31，ESP32-S3，NVS/data 未擦除；临时未提交 `weather_selftest`，日志仅本机 `/tmp`，真实自动位置/IP/响应不提交）：交叉签名配置启用后自动定位成功（`nomi.weather: http kind=geo` 后接腾讯天气请求；快照 `available=1 fresh=1 provider=1 cond=4 temp=20°C min=17 max=24 hum=86 wind=16 km/h name=<自动位置>`，缓存 `auto_location=1`）；`manual` + 公开测试坐标 `31.2304,121.4737`/名称 `测试市` 时只发生天气请求（无 geo 请求），快照/缓存 `auto_location=0`、名称/坐标来自手动覆盖；恢复 `auto_ip` 并清空手动坐标/名字后重新发生 geo 请求、快照/缓存回到自动位置且 `auto_location=1`；重启后缓存 `auto_location=1` 可加载并重新定位（`/tmp/nomi-weather-selftest-boot2-clean.log`、`-boot4-clean.log`、`-boot5-clean.log`）。最终干净固件（无自测/诊断代码）sha256 `e2745414d3889c7606563e7db4e235cd35b9069ada0f3913ab1e6c53cab2117b`、镜像 **1,821,584 字节 / 0x1bcb90**、factory 余量 71%、DIRAM **261185/341760（76.42%）**、Today `objects=42`、`ui stack_hwm=1076–1080`、`weather stack_hwm=3496–3500`、`heap_free≈6.210–6.215 MB`、`psram_free=6.158 MB`；默认启动/重启日志 `/tmp/nomi-weather-clean-boot1-clean.log`、`-boot4-clean.log`、`-boot5-clean.log` 无 panic/WDT/错误（仅既有 CO5300 初始化 warning）；用户确认 Today 未配置位置时直接显示天气、湿度、风速和位置名。
- 显示名回退（4c 既有行为）：手动坐标有效但 `weather_location_name` 清空时，刷新后的显示名可来自 provider（腾讯反查城市）；启动加载缓存且配置名为空时沿用缓存显示名（重启后下一次刷新前可能再次显示缓存名）；该显示名回退不改变坐标/自动定位判定，也不把旧位置当作新位置。
- 未验证/限制：自动定位失败/超时/TLS 负向/HTTP 429/断网/时间无效的**设备**路径未逐一验证（主机测试覆盖解析/失败/退避/缓存）；离线启动仅由主机缓存用例与启动读取设计覆盖，未做完整断网矩阵；未实现 GPS/GNSS 或 WiFi BSSID 扫描定位；ipwho.is 仅城市/区域级精度，受运营商出口/NAT/VPN 影响；免费层限额/条款执行前复核（约 1000 次/天/客户端 IP，超限 HTTP 429，作为定位失败处理）；自动位置名超出 Today 418 个常用位置名字形的字符时按既有规则省略位置名（不影响天气数值）。

## 7. `core_storage`

### 7.1 APP 数据 API

```c
/* nomi/storage.h */
typedef enum {
    CORE_STORAGE_AREA_STATE = 0, /* /data/apps/<app_id>/state/ */
    CORE_STORAGE_AREA_CACHE       /* /data/apps/<app_id>/cache/ */
} core_storage_area_t;

esp_err_t core_storage_read_file(const char *app_id, core_storage_area_t area,
                                 const char *rel_path, void *buf, size_t *inout_len);
esp_err_t core_storage_write_file_atomic(const char *app_id, core_storage_area_t area,
                                         const char *rel_path, const void *data, size_t len);
esp_err_t core_storage_delete_file(const char *app_id, core_storage_area_t area,
                                   const char *rel_path);
```

- **API-31** `app_id` 必须属于已注册 APP；路径是相对该 APP 的 `state`/`cache` 根目录；路径规则：最多 4 层、每段 `[A-Za-z0-9._-]{1,64}`、不得 `.`/`..`、不得绝对路径、总长 ≤160 字节；写入自动建立所需目录。不得访问 `config.json`、其他 APP、`/data/weather`、`/data/system` 或任意 VFS 路径。任意路径段等于 `config.json` 的 `rel_path` 均视为保留名并返回 `ESP_ERR_NOMI_VALIDATION`。
- **API-32** 配额（基线）：每 APP `state`+`cache` 合计 ≤256 KiB、文件数 ≤64、单文件 ≤64 KiB；超过返回 `ESP_ERR_NOMI_QUOTA`；全局剩余空间不足返回 `ESP_ERR_NOMI_STORAGE_FULL`；`config.json` 不计入 APP 配额但计入全局。写入采用 05 的原子写/恢复流程（临时文件 + 备份）；失败不得留下半文件或影响旧版本。实现口径（2026-12-30）：APP 配额按 `state`+`cache` 下实际普通文件统计（含 `.bak`/`.corrupt`/残留 `.tmp`，不含目录）；`write` 在格式/参数/注册校验后，先对 `len > 64 KiB` 返回 `ESP_ERR_NOMI_QUOTA`（在恢复目标之前），其余长度再恢复目标既有状态，然后检查当前文件数 + 1 ≤ 64、当前字节 + `len` ≤ 256 KiB；全局要求 `free("/data") ≥ len + 64 KiB`。恢复在配额/空间/目录检查之前执行，其已产生的文件变化（例如从 `.tmp`/`.bak` 恢复出主文件或清理临时文件）在后续检查失败后仍然保留；这些检查本身不会执行新的写入或创建新的 `.tmp`。
- **API-33** 文件 API 可阻塞，默认只读小文件（≤4 KiB）可在 UI 任务快速调用；大文件/写入必须从工作线程/动作上下文执行（不得在 UI 回调长时间阻塞）。首期 Today 不依赖 APP 状态文件；后续 Custom 等的大资源使用独立资源方案（见 05）。
- **API-34** 删除/覆盖写入后 APP 进程内读写一致性由 Core 保证；断电/异常重启一致性由 05 的恢复流程保证。`core_storage` 必须检查 FreeRTOS 语义与 FATFS 挂载状态，在挂载失败/降级模式下返回 `ESP_ERR_NOMI_STORAGE_IO`。

**公共 API 错误与读写删语义（2026-12-30）**

- 未配置运行时返回 `ESP_ERR_NOMI_NOT_READY`；app_id/area/rel_path/函数参数非法返回 `ESP_ERR_NOMI_VALIDATION`；格式合法但注册回调返回 false 返回 `ESP_ERR_NOMI_NOT_FOUND`。归属隔离由后续 App SDK 封装保证（`core_storage` 只验证已注册 app_id）。
- `core_storage_read_file` 的 `*inout_len` 为输入容量/输出实际长度；容量不足返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL` 并写回所需长度（API-03）；首次访问按 §7.2 受管层恢复；文件缺失返回 `ESP_ERR_NOMI_NOT_FOUND`。
- `core_storage_delete_file` 删除主文件及 `.tmp`/`.bak`/`.corrupt` 四个受管变体；至少存在一个返回 `ESP_OK`，全部不存在返回 `ESP_ERR_NOMI_NOT_FOUND`，后端删除错误原样返回。删除顺序为主文件 → `.tmp` → `.bak` → `.corrupt`；中途失败时已删除的变体不回滚、剩余变体保留（不保证删除原子性）。

### 7.2 核心内部存储 API（不对 APP 公开）

- `core_storage_nvs_*`（主机层为 `read/write/erase`，带命名空间/键长度校验；目标层真实 NVS 适配器见本节末「目标后端（2d-a，2026-12-31）」）：只允许 `core_config`、`core_net`、`core_control` 等核心服务在内部头中使用；命名空间和键见 05。
- 受管文件原子写/恢复（`/data/apps/<id>/config.json`、`/data/weather/cache.json`）由 `core_storage` 内部接口提供；主机层 `config.json` 辅助为 `core_storage_build_app_config_path`、`core_storage_app_config_load/write`；`core_config`/`core_weather` 不得自己拼路径或直接调用 FATFS。
- 秘密读写（`nomi_sec`）只提供内部受控 API；不得有公开读接口；错误/日志不回显值。

**core_storage 内部接口（内部，不暴露给 APP）**

以下为 `components/core_storage/private_include/nomi/storage_internal.h` 的主机层当前契约：

```c
#ifndef NOMI_STORAGE_INTERNAL_H
#define NOMI_STORAGE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nomi/errors.h"
#include "nomi/storage.h"

#define CORE_STORAGE_MANAGED_PATH_MAX 256
#define CORE_STORAGE_APP_FILE_MAX 65536u
#define CORE_STORAGE_APP_QUOTA_BYTES (256u * 1024u)
#define CORE_STORAGE_APP_QUOTA_FILES 64u
#define CORE_STORAGE_DATA_RESERVE_BYTES (64u * 1024u)
#define CORE_STORAGE_APP_CONFIG_FILE_MAX (16u * 1024u)
#define CORE_STORAGE_NVS_NAME_MAX 15u
#define CORE_STORAGE_NVS_KEY_MAX 15u
#define CORE_STORAGE_NVS_BLOB_MAX (8u * 1024u)

typedef esp_err_t (*core_storage_validate_fn_t)(const uint8_t *data, size_t len,
                                                void *ctx);

typedef bool (*core_storage_app_registered_fn_t)(const char *app_id, void *ctx);

typedef struct {
    void *ctx;
    esp_err_t (*file_size)(void *ctx, const char *path, size_t *out_size);
    esp_err_t (*read_file)(void *ctx, const char *path, uint8_t *buf, size_t len,
                           size_t *out_len);
    esp_err_t (*write_file)(void *ctx, const char *path, const uint8_t *data,
                            size_t len);
    esp_err_t (*remove_file)(void *ctx, const char *path);
    esp_err_t (*rename_file)(void *ctx, const char *from, const char *to);
    esp_err_t (*dir_stats)(void *ctx, const char *path, size_t *out_bytes,
                           size_t *out_files);
    esp_err_t (*ensure_dir)(void *ctx, const char *path);
    esp_err_t (*free_space)(void *ctx, const char *path, size_t *out_free_bytes);
} core_storage_backend_t;

typedef struct {
    const core_storage_backend_t *backend;
    const char *path;
    size_t max_size;
    core_storage_validate_fn_t validate;
    void *validate_ctx;
} core_storage_file_t;

typedef enum {
    CORE_STORAGE_RECOVERY_SOURCE_NONE = 0,
    CORE_STORAGE_RECOVERY_SOURCE_MAIN,
    CORE_STORAGE_RECOVERY_SOURCE_TMP,
    CORE_STORAGE_RECOVERY_SOURCE_BAK
} core_storage_recovery_source_t;

/* data and verify_buf must not overlap; overlapping ranges return VALIDATION. */
esp_err_t core_storage_managed_write(const core_storage_file_t *file,
                                     const void *data, size_t len,
                                     void *verify_buf, size_t verify_capacity);

esp_err_t core_storage_managed_load(const core_storage_file_t *file,
                                    void *out_buf, size_t out_capacity,
                                    size_t *out_len,
                                    core_storage_recovery_source_t *out_source);

bool core_storage_app_id_valid(const char *app_id);
bool core_storage_rel_path_valid(const char *rel_path);
esp_err_t core_storage_build_area_path(const char *app_id, core_storage_area_t area,
                                       char *out, size_t out_size);
esp_err_t core_storage_build_app_path(const char *app_id, core_storage_area_t area,
                                      const char *rel_path, char *out, size_t out_size);
esp_err_t core_storage_build_app_config_path(const char *app_id, char *out,
                                             size_t out_size);

esp_err_t core_storage_app_config_load(const char *app_id,
                                       core_storage_validate_fn_t validate,
                                       void *validate_ctx, void *out_buf,
                                       size_t out_capacity, size_t *out_len,
                                       core_storage_recovery_source_t *out_source);
esp_err_t core_storage_app_config_write(const char *app_id, const void *data,
                                        size_t len,
                                        core_storage_validate_fn_t validate,
                                        void *validate_ctx);

typedef struct {
    const core_storage_backend_t *backend;
    uint8_t *work_buf;
    size_t work_buf_size;
    core_storage_app_registered_fn_t app_registered;
    void *app_registered_ctx;
} core_storage_config_t;

esp_err_t core_storage_configure(const core_storage_config_t *config);

typedef struct {
    void *ctx;
    esp_err_t (*get_blob)(void *ctx, const char *name, const char *key,
                          void *out, size_t *inout_len);
    esp_err_t (*set_blob)(void *ctx, const char *name, const char *key,
                          const void *data, size_t len);
    esp_err_t (*erase_key)(void *ctx, const char *name, const char *key);
    esp_err_t (*commit)(void *ctx);
} core_storage_nvs_backend_t;

esp_err_t core_storage_nvs_read(const core_storage_nvs_backend_t *backend,
                                const char *name, const char *key,
                                void *out, size_t *inout_len);
esp_err_t core_storage_nvs_write(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key,
                                 const void *data, size_t len);
esp_err_t core_storage_nvs_erase(const core_storage_nvs_backend_t *backend,
                                 const char *name, const char *key);

#endif
```

- 后端 `core_storage_backend_t` 暴露八种原始操作：`file_size`/`read_file`/`write_file`/`remove_file`/`rename_file`/`dir_stats`/`ensure_dir`/`free_space`。`file_size` 与 `rename_file` 缺失源路径返回 `ESP_ERR_NOMI_NOT_FOUND`；`remove_file` 幂等；`write_file` 仅在完整写入并完成同步/关闭后返回 `ESP_OK`；`rename_file` 目标存在时替换。`dir_stats` 递归统计目录下普通文件的总字节数和文件数（包含 `.bak`/`.corrupt`/残留 `.tmp`），目录不存在返回 `ESP_ERR_NOMI_NOT_FOUND`；`ensure_dir` 递归创建目录（已存在返回 OK）；`free_space` 返回指定路径所在文件系统的剩余字节数。2d-a 已提供真实 ESP-IDF/VFS 实现（见本节末「目标后端（2d-a，2026-12-31）」）；不得绕过该函数表直接访问文件系统。
- `core_storage_managed_write` 先校验参数/输入数据（含 `len <= max_size`、校验回调、路径与派生后缀容纳于 `CORE_STORAGE_MANAGED_PATH_MAX`），再按 05 §7.3 恢复目标既有状态；随后写 `.tmp`、读回校验大小/字节/校验回调、删除旧 `.bak`、按需将主文件改名 `.bak`、再将 `.tmp` 改名主文件。最终改名失败时保留 `.tmp` 并尝试用 `.bak` 恢复主文件，返回 `ESP_ERR_NOMI_STORAGE_IO`；此前失败必须清理 `.tmp` 并返回原始错误。
- `core_storage_managed_load` 依次检查主文件、`.tmp`、`.bak`，返回有效数据与 `core_storage_recovery_source_t`；主文件内容无效时尽力保留一份 `.corrupt`；候选顺序固定 `.tmp` → `.bak`。主文件读取/大小查询的后端错误（含 I/O 与 `ESP_ERR_NOMI_VALIDATION`）不得当作内容无效，应原样返回。候选读取/大小查询的后端错误继续尝试后续候选；没有有效版本时，若候选出现后端错误（含 `ESP_ERR_NOMI_VALIDATION`）则返回第一个此类错误（优先于 `NOT_FOUND`），否则返回 `ESP_ERR_NOMI_NOT_FOUND`。公共 APP 文件 API 以单文件上限 64 KiB 作为 `max_size`：既有主文件超过 64 KiB 时按内容无效处理（尽力改名为 `.corrupt`，返回 `ESP_ERR_NOMI_NOT_FOUND`），不返回部分内容。
- 调用方提供 `verify_buf`/`out_buf`，容量必须至少为 `max_size`，不足时在任何后端调用前返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`；`data` 与 `verify_buf` 不得重叠，重叠时在任何后端调用前返回 `ESP_ERR_NOMI_VALIDATION`；校验回调 `core_storage_validate_fn_t` 使用传入数据与字节长度。受管文件层不分配堆内存、不持有全局状态、不实现 JSON/schema 校验或恢复日志。
- 公共 APP 文件 API 使用文件内单例运行时配置：`core_storage_configure` 保存 `core_storage_config_t` 的浅拷贝（backend、调用方提供的至少 64 KiB `work_buf`、`app_registered` 回调及上下文），不接管其内存所有权；`backend`、`work_buf` 和 `app_registered_ctx` 指向的对象必须在后续公共 API 调用期间保持有效（直至重新配置或不再调用公共 API）。公共 `read` 的 `buf` 与 `write` 的 `data` 不得与配置的 `work_buf` 范围重叠，重叠时在任何后端调用或恢复之前返回 `ESP_ERR_NOMI_VALIDATION`。后端/工作缓冲/回调任一项无效返回 `ESP_ERR_NOMI_VALIDATION` 且不覆盖先前有效配置；公共 API 未配置返回 `ESP_ERR_NOMI_NOT_READY`。运行时配置是唯一的静态状态；不分配堆内存、当前不实现并发/重入锁（目标 FreeRTOS 计划负责）。
- 公共 `write` 在参数/路径/注册与重叠检查后，对 `len > 64 KiB` 返回 `ESP_ERR_NOMI_QUOTA`；长度合法时先用配置的 `work_buf` 恢复目标既有文件，再调用 `dir_stats` 汇总 `state`+`cache`（`ESP_ERR_NOMI_NOT_FOUND` 视为 0 字节/0 文件，其他错误传播），按 §7.1 的物理配额检查文件数/字节（`len` 已在上一步检查），再调用 `free_space("/data")` 检查全局预留、`ensure_dir` 创建父目录，最后复用 `core_storage_managed_write`。配额/空间/目录检查失败时不执行本次新写入，也不创建新的 `.tmp`；但恢复在检查之前已执行，其材料化/清理结果会保留。公共 `read`/`delete` 使用同一 app 注册与路径校验。
- NVS 门面 `core_storage_nvs_read/write/erase`：namespace/key 必须非空且 ≤15 字节；read 的 `*inout_len` 为容量/实际或所需长度，缓冲不足返回 `BUFFER_TOO_SMALL` 并写回所需长度，缺失返回 `NOT_FOUND`，后端错误原样传播；write 要求 data 非空、1..8 KiB，先 `set_blob` 成功后再 `commit`；erase 先 `erase_key` 成功后再 `commit`，失败不提交。后端指针/操作缺失或参数错误返回 `VALIDATION`。该门面不持有状态、不分配堆；2d-a 已注入真实 `nvs_get_blob`/`nvs_set_blob`/`nvs_erase_key`/`nvs_commit` 适配（见下方）。
- 受管 APP 配置辅助：`CORE_STORAGE_APP_CONFIG_FILE_MAX=16 KiB`；`core_storage_build_app_config_path` 构造 `/data/apps/<app_id>/config.json`（容量不足不修改输出）。`core_storage_app_config_load` 以 16 KiB `max_size` 和传入校验回调调用 `core_storage_managed_load`，未配置返回 `NOT_READY`。`core_storage_app_config_write` 参数校验/不与 `work_buf` 重叠后 `len > 16 KiB` 返回 `QUOTA`；先恢复目标（错误传播），再要求 `free_space("/data") ≥ len + 64 KiB`（否则 `STORAGE_FULL`），`ensure_dir("/data/apps/<app_id>")`，最后 `core_storage_managed_write`；不统计 APP state/cache 配额。恢复副作用在后续空间/目录检查失败后保留；这些检查本身不创建新的 `.tmp`。
- 本接口仅内部使用，不暴露给 APP；2d-a 已提供真实 ESP-IDF/VFS 后端目标适配器（见下方）；FreeRTOS 锁、目标配额统计与完整故障注入仍待后续计划。归属隔离由后续 App SDK 封装保证（`core_storage` 只验证 app_id 已注册）。

**目标后端（2d-a，2026-12-31，仅目标构建）**

声明在 `components/core_storage/private_include/nomi/storage_target.h`，仅供 `core_config`/`main` 等通过组件私有 include 使用，不进入公开头或 APP/SDK：

```c
esp_err_t core_storage_target_nvs_init(void);
const core_storage_nvs_backend_t *core_storage_target_nvs_backend(void);
esp_err_t core_storage_target_data_mount(void);
const core_storage_backend_t *core_storage_target_file_backend(void);
```

- **初始化**：`core_storage_target_nvs_init()` 先关闭可能存在的未提交 NVS 句柄，再调用 `nvs_flash_init()` 并原样返回 IDF 错误；不自动擦除 NVS，遇到 `ESP_ERR_NVS_NO_FREE_PAGES`/`ESP_ERR_NVS_NEW_VERSION_FOUND` 由调用方处理（2d-a 设备测试在用户确认后整片擦除）。`core_storage_target_data_mount()` 按 `ESP_PARTITION_TYPE_DATA`/`ESP_PARTITION_SUBTYPE_DATA_FAT`/标签 `data` 查找分区，缺失返回 `ESP_ERR_NOMI_NOT_FOUND`；成功后记录 `wl_handle` 与已挂载标志并在进程生命周期内不卸载，重复调用直接返回 `ESP_OK`；挂载或目录建立失败返回映射后的错误（`/data/apps`、`/data/weather`、`/data/system`）。
- **NVS 适配器语义**：`get_blob` 每次打开临时只读句柄，先查询所需长度；容量不足写回所需长度并返回 `ESP_ERR_NOMI_BUFFER_TOO_SMALL`，缺失返回 `ESP_ERR_NOMI_NOT_FOUND`，成功后关闭只读句柄。`set_blob`/`erase_key` 打开读写句柄并保留为“待提交句柄”，由随后的 `commit` 提交（`nvs_commit`）并关闭；`commit` 无待提交句柄时返回 `ESP_OK`。`set_blob`/`erase_key` 的打开或写入失败立即关闭句柄并清空待提交状态；新的 `set_blob`/`erase_key` 或 `nvs_init` 会先关闭旧的未提交句柄。由于门面 `commit(ctx)` 无命名空间参数，同一时间只支持一个待提交句柄；并发/多写者安全不在 2d-a 范围内。
- **NVS 错误映射**：`ESP_ERR_NVS_NOT_FOUND` → `ESP_ERR_NOMI_NOT_FOUND`；`ESP_ERR_NVS_NOT_ENOUGH_SPACE` → `ESP_ERR_NOMI_STORAGE_FULL`；`ESP_ERR_NVS_INVALID_LENGTH` → `ESP_ERR_NOMI_BUFFER_TOO_SMALL`；其他非 `ESP_OK` 错误 → `ESP_ERR_NOMI_STORAGE_IO`；参数无效 → `ESP_ERR_NOMI_VALIDATION`。
- **文件后端语义**：只接受 `/data` 或 `/data/...` 路径（否则 `ESP_ERR_NOMI_VALIDATION`）。`file_size` 要求普通文件（非普通文件返回 `STORAGE_IO`），缺失 `ENOENT`/`ENOTDIR` → `NOT_FOUND`；`read_file` 读取请求长度，短读按 `EIO` 映射为 `STORAGE_IO`，其他失败按 errno 映射；`write_file` 循环写满、`fflush`、`fsync`（`ENOSYS`/`EINVAL` 视为不支持并忽略，以关闭结果为准）、`fclose`，`ENOSPC` → `STORAGE_FULL`，其余失败 → `STORAGE_IO`；`remove_file` 缺失（`ENOENT`）返回 `OK`；`rename_file` 源缺失 → `NOT_FOUND`，目标存在时先移除目标（`ENOENT` 忽略），再 `rename`，失败按 errno 映射（`ENOSPC` → `STORAGE_FULL`，其余 → `STORAGE_IO`）；`dir_stats` 递归统计普通文件字节数/文件数，目录缺失 → `NOT_FOUND`，`readdir` 返回 NULL 时若 errno 非 0 按 errno 映射（`EIO`→`STORAGE_IO`，`ENOSPC`→`STORAGE_FULL`），路径拼接溢出 → `STORAGE_IO`，子项 `stat`/递归失败按 errno 映射；`ensure_dir` 递归 `mkdir`（`EEXIST` 容忍，失败按 errno 映射），最终必须为目录否则 `STORAGE_IO`；`free_space` 通过 `esp_vfs_fat_info("/data", ...)` 返回剩余字节数（超出 `size_t` 时截断），失败 → `STORAGE_IO`。
- **FATFS 挂载/格式化限制**：`core_storage_target_data_mount()` 用 `esp_vfs_fat_spiflash_mount_rw_wl("/data", "data", &mount_config, &wl_handle)` 挂载（磨损均衡），`mount_config.max_files = 8`、`allocation_unit_size = 0`、LFN 使用堆（`CONFIG_FATFS_LFN_HEAP=y`）。仅当分区前导 `min(partition->size, 4096)` 字节全部为 `0xFF`（空白/首次使用）时 `format_if_mount_failed = true`；非空白分区一律 `false`，挂载失败返回 `ESP_ERR_NOMI_STORAGE_IO`，不触发 FAT 格式化或分区擦除（`esp_vfs_fat_spiflash_mount_rw_wl` 的 wear-levelling 挂载可能更新 WL 元数据；细节见 05 §2.2）。挂载后确保 `/data/apps`、`/data/weather`、`/data/system` 存在；目录创建失败返回映射后的错误。
- **主任务栈要求**：`sdkconfig.defaults` 设置 `CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`。设备实测（2026-12-31）默认 3584 字节栈在 `test_app_config_persistence` 的 FATFS `stat` 处触发任务看门狗并挂起，原因是 `core_config_configure`/解码路径在栈上保存两个 `core_config_doc_t`（约 1.8 KiB/个）并叠加 FATFS 栈帧；提高到 16 KiB 后同一固件两阶段均通过。16 KiB 是当前目标自测入口已验证的配置值（未做更小值的二分验证），未测栈高水位；后续 App Shell/工作线程必须按实际任务单独校准栈，不能直接假设所有任务都可用默认栈。
- **验证与限制**：真实设备自测覆盖目录/挂载、核心与 APP 配置经真实 NVS/FATFS 持久化（APP 注册后不建文件、全部 5 字段、空 patch 不改文件）、公共文件读写删、损坏主文件 + 有效 `.bak` 恢复、读取上限内高版本（`format_version=2`）只读、自动重启后持久化与不擦除二次启动（见 07 §4、05 §2.2）。`dir_stats` 的 `readdir` 错误传播由主机回归 `test_core_storage_target_dir_stats` 覆盖。**未覆盖**写入中物理断电（2d-b 待另行计划/夹具）、非空白文件系统挂载失败/IO 错误注入、配额/满/只读错误路径、并发锁、控制面与 UI。高版本只读仍受 8 KiB/16 KiB 读取上限限制：超限的高版本文件/ blob 在写入前识别并禁止覆盖尚未实现。

## 8. `core_log`

- 公开宏：`NOMI_LOGE(tag, fmt, ...)`、`NOMI_LOGW`、`NOMI_LOGI`、`NOMI_LOGD`，映射到 ESP-IDF 日志；编译期级别可裁剪。
- **API-35** 标签使用 `nomi.<层>[.<模块/APP>]`（01 ARC-25）；日志宏不得自动打印秘密。调用方必须在传入前移除/替换秘密；禁止的字段见 01 ARC-26。
- 首期不提供运行时业务日志上传/远程日志命令；控制面只返回结构化状态/错误，不返回原始日志。诊断日志文件不在首期范围。

## 9. `core_control`（内部边界）

`core_control` 提供给 `main/app_shell` 的内部 API 形态（完整协议见 04）：

```c
typedef struct control_backend control_backend_t;
/* app_shell 在启动时实现 handler 表并注册；core_control 不 include app_shell/apps */
esp_err_t core_control_init(const control_backend_t *backend);
esp_err_t core_control_start_usb(void);
esp_err_t core_control_start_lan(void); /* 在 IP ready 后调用/由 core_control 监听网络状态 */
```

- **API-36** `core_control` 的传输、鉴权、限流、方法元数据和信封错误码必须符合 04；任何 handler 不得直接操作 LVGL；`core_control` 不得引用 APP 私有符号。
- **API-37** `core_control` 不提供任意命令/文件执行、APP 安装/更新、固件 OTA/远程刷写数据通道；刷写边界见 04/06。

## 10. 限制汇总（接口级）

| 项目 | 上限/约束 | 条款 |
| --- | --- | --- |
| APP id / setting id | 24 / 32 字节；下划线小写 | 02、API-20 |
| APP 设置 | ≤32 字段；values ≤8 KiB；文件 ≤16 KiB | 02、05 |
| core/config 字符串 | ≤1024 字节；标签/帮助/单位见 schema | API-20 |
| UI 投递队列 | 32 项基线；非阻塞；scope 取消 | API-08/09 |
| 配置冲突 | generation 单调递增；不匹配返回 CONFLICT | API-23 |
| HTTP GET | HTTPS、≤512 字节 URL、≤64 KiB 响应、≤15 s | API-16 |
| APP 存储 | 每 APP 256 KiB / 64 文件 / 单文件 64 KiB | API-32 |
| 天气缓存 | ≤8 KiB；只存最后有效快照 | 05、API-28 |
| 控制面请求/响应 | 请求 ≤16 KiB；响应 ≤128 KiB（详见 04） | 04 |

## 11. 需求追溯

| 需求 | 本规格条款 |
| --- | --- |
| FR-APP-08/09/16 | API-04/05/06/08/09/31/32 |
| FR-CFG-01..07 | API-20/21/22/23/24/25、02 SDK-11/12 |
| FR-STANDALONE-04/05/06/07/08/09/10 | API-12/13/14/16/26/27/28/29/30 |
| FR-STANDALONE-18/21 | API-26/28、01 ARC-07 |
| NFR-03/04/06/08/10/11 | API-01/02/07/20/23/25/35 |
| FR-STANDALONE-15、FR-APP-05/06（Shell 首期部分） | API-38/39、[12](12-启动器与系统页面与本地控制设计.md) SHELL-01/03/05/06/08（已实现并完成 Task 6 验证） |

## 12. `core_board` 与 `core_power`（2027-01-01 已实现并验证）

- **API-38（已实现）** `core_board` 是板载 GPIO14/15、400 kHz I²C master bus 的唯一所有者，向 `core_ui`（CST9217 触摸）与 `core_power`（AXP2101）提供同一共享总线/设备句柄；不得创建第二个占用同一引脚的 I²C master。它只承载板级总线资源，不包含 APP/Shell 业务；host 测试不编译目标 I²C 实现。实际接口（`components/core_board/include/nomi/board.h`）：`esp_err_t core_board_i2c_bus(i2c_master_bus_handle_t *out);`；实现使用 I²C port 1、GPIO14 SCL/GPIO15 SDA，首次调用懒创建后复用；设备速率由各设备配置决定，总线本身不改设备设置。详见 [12](12-启动器与系统页面与本地控制设计.md) SHELL-08、[ADR-0005](adr/0005-系统页面与本地显示电源控制.md)。
- **API-39（已实现）** `core_power` 提供系统重启/关机适配（目标端使用 AXP2101 最小软件关机，不改充电/电源轨/ADC；失败必须返回错误且不得显示成功）。AXP 初始化失败为非致命；系统重启不依赖 PMIC 初始化成功。`core_power` 不由 `app_sdk` 转出，APP 不得直接调用 Shell 电源兜底。实际接口（`components/core_power/include/nomi/power.h`）：
```c
esp_err_t core_power_init(void);
bool core_power_shutdown_available(void);
esp_err_t core_power_shutdown(void);
esp_err_t core_power_restart(void);
```
目标实现（`target/power_port_esp.c`）经共享 I²C 访问 AXP2101（0x34），读 reg 0x03 探测；关机读改写 reg 0x10 bit0；重启调用 `esp_restart()`。`app_main` 在天气启动后、`core_ui_start` 前调用 `core_power_init()`（非致命）；Shell 电源页确认后调用并处理失败错误提示。Task 6 真机 `AXP2101 ready`，用户确认重启成功/关机断电并 PWR 上电（详见 07 §4）。详见 12 SHELL-05/08/09。
