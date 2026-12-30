# 示例：一个原生天气 APP 模块的结构与执行流程

> 状态：配套 [APP平台需求与架构设计.md](APP平台需求与架构设计.md) v0.8  
> 说明：本文是原生模块架构示例，不是已实现代码；App Descriptor/App SDK 的精确签名在 Phase 0 冻结。旧的 Lua 天气示例已被本稿取代。  
> 示例 APP：`weather_detail`（“天气详情”），作为独立的原生 APP，不替代内置 Today 天气页。

> 工程规格见 [design/README.md](design/README.md)（v0.1，2026-12-30，待评审）。本文代码块是结构示意，不是最终 API；正式接口/线程/数据格式以规格为准，`weather_detail` 仍不是首期产品 APP。

## 1. 这个例子是什么

`weather_detail` 是一个**编译进固件的原生 C APP 模块**：

- 它有自己的 LVGL 页面 C 代码、生命周期回调和 APP 描述符；
- 它通过公开 Core API 读取共享 Weather 服务的数据（天气提供方、缓存、重试都在 Core 里）；
- 它没有 `.dapp`、manifest 包、Lua 脚本或运行期安装器；
- 新增/修改它，需要把它的 C 模块加入固件构建，重新编译并刷写固件；
- 它不会修改 Today/自定义/Nomi APP 的内部实现。

天气数据的共享服务由 Core 负责，所以 `weather_detail` 不需要重新实现腾讯/Open-Meteo 请求逻辑；Today 也可以继续用同一个 Weather 服务。

## 2. 需要做的工作

| 工作 | 产物 | 责任层 |
| --- | --- | --- |
| 共享 Weather/UI/网络能力 | `core_weather`、`core_ui`、`core_net` 等 | 平台 C；如果已有则复用 |
| 天气 APP 模块 | 自己的 C 文件、UI、生命周期、描述符、配置 schema | 新 APP 的 C 模块 |
| 注册 | 在 `app_registry.c` 增加一条描述符注册、更新构建依赖 | 固件集成 |
| 固件 | 重新编译整个固件并刷写设备 | 发布/维护 |
| 配置 | 管理中心显示 descriptor 的 settings 表单并写入设备 | 中心 + 核心配置 |
| 验证 | 编译/刷写、启动、切换、配置、离线缓存、回归 | 开发/测试 |

开发顺序建议：

1. 确认 `core_weather` 和 `core_ui/core_time/core_config` 的公开 API 已就绪。
2. 新建 `components/apps/weather_detail/`，写 UI、生命周期和描述符。
3. 在 App Registry 和构建配置中注册 APP。
4. 写单元/集成测试；编译固件，刷写设备。
5. 用管理中心配置 APP 选项，验证页面和配置持久化。
6. 回归 Today/自定义/Nomi APP；确认未改动它们的内部源码。

## 3. 模块结构和职责

```text
components/apps/weather_detail/
├── CMakeLists.txt
├── include/                 # 只暴露给 App Shell 注册/内部使用的头
└── src/
    ├── weather_app.c        # UI、生命周期、描述符
    ├── weather_app.h
    └── weather_ui.c         # LVGL 页面/组件（可选拆分）
```

- `weather_app.c` 提供 `app_descriptor_t`、`activate/deactivate`、配置变化处理等。
- 页面 UI 用 LVGL + `core_ui` 的主题/字体/安全区；可以完全自定义布局、颜色、文字、图片、圆环、列表和动画。
- 数据通过 `core_weather` 的公开 API 获取；APP 不实现天气提供方网络请求。
- 配置通过自己的描述符 `settings` 声明；由管理中心渲染/写入；APP 只读取。
- 清理：退出时取消 Weather 订阅、释放 LVGL 对象和 APP 自己的堆内存。

### 3.1 职责边界

| 工作 | Core 平台（C，共享） | `weather_detail` APP（C） | 管理中心 |
| --- | --- | --- | --- |
| 天气源请求/重试/缓存 | 腾讯优先、Open-Meteo 回退、字段解析 | 不实现 | 不代理 |
| 天气数据 | 通过公开 API 提供最新状态/事件 | 读取数据、格式化显示 | 可配置全局天气位置 |
| UI 绘制 | LVGL、主题、字体、安全区、线程调度 | 自己的页面布局和控件 | 不参与 |
| App Shell/切换 | 启动器、前台容器、生命周期调度 | 实现 activate/deactivate | 可查看/启用/排序 |
| 配置存储 | 校验/原子写入 `/data/apps/weather_detail/config.json` | 描述配置字段；读取配置 | 按 schema 编辑 |
| 配置表单 | 设备上报 descriptor/schema | 声明 schema | 动态渲染并提交 |
| APP 逻辑 | 提供 Core 服务 | 加载/成功/失败/刷新策略 | 不执行代码 |

## 4. 示意代码

下面是形状示意，不是最终 API；重点看它如何接入 App Shell 和共享服务。

### 4.1 App Descriptor 与注册

```c
/* 示意：具体字段/回调名在 Phase 0 冻结 */
#include "app_sdk.h"

esp_err_t weather_app_activate(lv_obj_t *root, const app_activation_t *ctx);
void weather_app_deactivate(void);
void weather_app_on_config(const app_config_view_t *cfg);

const app_descriptor_t weather_detail_app = {
    .id = "weather_detail",
    .name = "天气详情",
    .version = "1.0.0",
    .icon = NULL,
    .category = APP_CATEGORY_INFO,
    .default_order = 20,
    .default_enabled = true,
    .activate = weather_app_activate,
    .deactivate = weather_app_deactivate,
    .on_config = weather_app_on_config,
    .settings_schema = WEATHER_DETAIL_SETTINGS_SCHEMA,
    .actions = WEATHER_DETAIL_ACTIONS,
};
```

```c
/* app_registry.c：只加一行，不改其他 APP */
extern const app_descriptor_t weather_detail_app;

const app_descriptor_t *const g_app_registry[] = {
    &today_app,
    &weather_detail_app,
    &custom_app,
    &nomi_app,
    &ai_app,
    NULL,
};
```

新增 APP 不修改 Today/自定义/Nomi APP 的内部文件；APP 的私有头文件也不被其他 APP include。

### 4.2 UI 与 Core Weather 订阅

```c
/* 示意 */
static lv_obj_t *s_root;
static lv_obj_t *s_temp_label;
static lv_obj_t *s_desc_label;
static weather_subscription_t s_sub;

static void ui_apply_weather(const weather_view_t *w)
{
    /* 必须运行在 LVGL/UI 任务 */
    if (!s_root) return;
    if (w && w->available) {
        lv_label_set_text_fmt(s_temp_label, "%.1f°C", w->temperature_c);
        lv_label_set_text(s_desc_label, weather_condition_text(w->condition_code));
    } else {
        lv_label_set_text(s_temp_label, "--°C");
        lv_label_set_text(s_desc_label, "离线/暂无数据");
    }
}

static void on_weather_event(const weather_view_t *w, void *user_ctx)
{
    /* Weather 回调可能来自网络任务，不能在这里直接操作 LVGL。
       先把数据快照投递到 UI 任务，再由 UI 任务调用 ui_apply_weather()。 */
    weather_ui_post_update(w);   /* 示意：线程安全投递，由 App Shell/core_ui 提供 */
}

esp_err_t weather_app_activate(lv_obj_t *root, const app_activation_t *ctx)
{
    s_root = root;
    /* 创建本 APP 的 LVGL 页面/容器，示例从略 */
    /* 订阅 Core Weather；不自己发 HTTP 请求 */
    return core_weather_subscribe(&s_sub, on_weather_event, NULL);
}

void weather_app_deactivate(void)
{
    core_weather_unsubscribe(&s_sub);
    app_ui_cancel_pending();
    s_root = NULL;
    s_temp_label = NULL;
    s_desc_label = NULL;
}
```

要点：

- Core Weather 提供“最新天气状态 + 变化事件”，APP 只做显示。
- 网络/音频等核心回调不直接在非 UI 任务操作 LVGL；必须通过 App Shell/Core 的线程安全 UI 投递。
- 这个 APP 的界面代码完全在自己的模块中；以后要做完全不同的页面布局/视觉，只要在 `weather_ui.c` 里写 C/LVGL，不需要先扩展某个中央“运行时控件白名单”。
- 退出 APP 时必须取消订阅、释放 UI 和 APP 自己分配的内存。

### 4.3 配置与动作

```c
/* 示意：配置 schema 静态声明，由管理中心动态渲染 */
static const app_setting_desc_t weather_settings[] = {
    {
        .id = "show_feels_like",
        .type = APP_SETTING_BOOL,
        .default_bool = true,
        .title = APP_I18N("体感温度", "Feels like"),
    },
    {
        .id = "compact",
        .type = APP_SETTING_BOOL,
        .default_bool = false,
        .title = APP_I18N("紧凑布局", "Compact layout"),
    },
    {0}
};
```

- 管理中心按设备上报的 descriptor schema 生成表单；用户提交后通过控制面 `config.patch` 下发。
- 设备 Core 校验后写入 `/data/apps/weather_detail/config.json`，并调用 APP 的 `on_config`；APP 重新布局/渲染。
- 天气位置/提供方属于 Core 天气配置；`show_feels_like`、`compact` 属于该 APP 的配置。两类配置在中心分开显示。
- 也可以在 descriptor 中声明动作（如“立即刷新”），由中心或 APP 自己的按钮触发已实现的 C 函数；中心不能注入任意代码。

## 5. 设备上的执行流程

### 5.1 构建与刷写（新增/修改 APP 时）

1. 把 `weather_detail` 组件加入固件构建依赖。
2. 在 `app_registry.c` 添加描述符；编译整个固件。
3. 用 USB/管理中心刷写固件；刷写后 APP 出现在启动器。
4. 管理中心连接设备后可取得它的描述符/配置 schema，显示 APP 配置。
5. 不存在“上传 `.dapp` 到中心后由中心安装”的步骤。

### 5.2 运行时

1. **启动**：Core 初始化、加载配置、启动 App Shell；APP 集合来自固件内 `g_app_registry`。
2. **打开**：用户从启动器选择天气详情；App Shell 调用旧 APP 的 `deactivate`，调用 `weather_app_activate`，传入 LVGL 容器和上下文。
3. **创建 UI**：APP 在自己的 C 代码中创建 LVGL 控件，调用 `core_weather_subscribe`。
4. **获取数据**：Core Weather 根据设备本地配置抓取/缓存天气，回调通知订阅者；APP 通过线程安全通道回到 UI 任务，更新标签/图形。
5. **刷新周期**：由 Core Weather 按刷新策略驱动；APP 不创建后台线程/定时器阻塞系统。
6. **配置更新**：管理中心修改 APP 配置 → 控制面 `config.patch` → Core 校验、原子写入 → `on_config` → APP 重新布局/显示。
7. **退出/切换**：App Shell 调用 `deactivate`；APP 取消订阅、释放 LVGL/堆内存；Core Weather 仍可为 Today 等服务。

### 5.3 管理中心离线

- 固件内的 Weather APP 继续运行；Core Weather 直连配置的提供方。
- 已保存的 APP 配置和位置继续有效；无法修改 APP/核心配置直到中心重新上线。
- 管理中心不向设备提供天气数据、UI 或 APP 代码。

## 6. 哪些部分需要 C 编译

- **整个固件需要 C 编译**：包括所有原生 APP 和 Core 服务。新增/修改这个天气 APP 需要重新构建、刷写。
- **APP 自己的 C 代码**：页面、生命周期、配置读取、模板/动画、错误/成功状态；放在 `weather_detail` 模块内。
- **共享 Core 代码**：天气提供方网络/缓存、LVGL 平台、配置存储、网络、UI 线程调度、设备驱动；复用现有服务。
- 如果 APP 需要 Core 尚未提供的新能力（例如新硬件/协议/图形组件），先加 Core 服务或共享 UI 能力；这属于固件内的一次实现，其他 APP 后续可复用。
- 这个原生架构没有 Lua、通用运行期脚本引擎、`.dapp` 或动态安装；不同的页面 UI 用不同的 C/LVGL 代码，不需要为每种 UI 新增一个“通用运行时控件”。

## 7. 验证清单

- [ ] 新 APP 模块加入后，现有 APP 的源文件没有被修改（只有注册/构建配置变化）。
- [ ] 启动/切换/退出后，旧 APP 的订阅/UI/内存已释放；重复进入无泄漏或悬挂回调。
- [ ] Weather 回调来自非 UI 任务时，线程安全投递正确；没有跨任务直接操作 LVGL。
- [ ] 管理中心按 schema 显示配置并能写入；重启后配置保持；中心离线仍使用最后配置。
- [ ] 关闭中心、断开 USB 后 Weather APP 仍读取本地/设备直连天气源。
- [ ] 重新刷写固件后，兼容的 APP 配置/数据保留或按文档迁移；旧配置字段安全处理。
- [ ] 新 UI 由 APP 自己的 C 代码实现，无中央控件白名单限制，也不改变 App Shell 的系统手势。

## 8. 一句话理解

**每个原生 APP 就像一个独立的小模块：自己写 UI 和业务，自己注册到 App Shell；共享 Core 提供天气、网络、音频、配置等公共能力。新增/修改 APP 要重新编译并刷固件，但不需要改旧 APP 的内部代码。**
