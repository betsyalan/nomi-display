# 目标 UI 运行时、App Shell 接线与设备首次运行验证（3c） Implementation Plan

> 评审/执行状态：已获用户确认（2026-12-31），已按 `executing-plans` 本地内联完成 Task 1–4 实现、构建与设备真机验证（2026-12-31）；fresh whole-branch 评审/合并/远端状态见最终报告与账本。
> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking. 用户已指定本地内联执行；计划确认后才执行。

**Goal:** 在真实 ESP32-S3 设备（Waveshare ESP32-S3-Touch-AMOLED-1.75）上首次运行 Nomi 框架：真实 UI 任务 + LVGL 9.4 + CO5300 QSPI 显示 + CST9217 I²C 触摸 + App Shell/激活作用域 + 最小 `smoke` 测试 APP；把固件刷写到设备并验证启动、显示、触摸、配置 `on_config` 投递、当前 APP 重启恢复与资源基线。

**Architecture:** `core_ui` 新增目标端 UI 任务（自有任务、绑定 UI 任务身份、`lv_timer_handler` + 每帧回调）与 LVGL 全屏缓冲/分块 DMA 刷新、CO5300/CST9217 初始化，以及 `core_ui_screen_info`/根容器接口；`app_sdk` 增加 `app_ctx_root`，App Shell 在激活前创建根容器、停用后先销毁作用域再删除根容器；目标 `main` 接入真实 App Shell、编译期 APP 清单与一个非产品的 `smoke` 测试 APP，并用临时启动自检触发配置 `on_config`；最后刷写设备做真机验收。主题/字体/颜色/UI Kit、Today 产品 APP、网络/时间/天气、动作/控制面不在本计划。

**Tech Stack:** C11、ESP-IDF 6.0.2、ESP32-S3、LVGL 9.4.0、`espressif/esp_lcd_co5300` 2.1.0、`espressif/esp_lcd_touch` 1.2.1、`waveshare/esp_lcd_touch_cst9217` 2.0.0、FreeRTOS、CMake ≥3.20、CTest、pthread（仅主机测试）、ESP-IDF 组件管理器。

**Spec:** [03-Core服务接口规范](../../design/03-Core服务接口规范.md) §2.1（API-08/09/10/11）、§2.2；[02-App框架与SDK规范](../../design/02-App框架与SDK规范.md) §3.1/§4/§7/§8/§9；[01-系统架构与线程模型](../../design/01-系统架构与线程模型.md) §3.1/§4.1/§5.1/§5.2/§8（ARC-07/08/11/12/14/15/22/25/29）；[07-测试与验收规范](../../design/07-测试与验收规范.md) §3（T-UNIT-UI-01）、§4（T-COMP-SCOPE-01）、§5（T-INT-UI-THREAD-01、T-INT-APPSWITCH-01）；[Today UI 设计](../../apps/today/UI设计.md) §2 安全圆半径 190px（43px 边距）作为初始固定安全区基线（设计草案，待主题计划校准）。

## Global Constraints

- 不修改 3a/3b 已有关键语义与断言（作用域 32 项/单调 token/销毁顺序、App Shell 生命周期与持久化）；新增根容器生命周期的断言不得放宽旧断言。
- 旧项目只作硬件事实与组件 API 参考；不复制旧 BSP/业务实现代码；使用组件注册表中的官方/微雪组件与自己的新代码。LVGL 集成不引入 `esp_lvgl_adapter`（它自建 LVGL 任务，不符合 `core_ui` 自有 UI 任务与每帧钩子需求）；直接使用 LVGL 9.4 显示/输入 API。
- LVGL 只能在目标端编译；主机测试保持 LVGL-free（`nomi/ui.h`/`app_sdk.h` 只前置声明 `lv_obj_t`，匹配 LVGL 9 的 `struct _lv_obj_t`）。任何 LVGL 调用/根容器创建销毁必须在 UI 任务；Debug 构建断言 UI 任务身份。
- `main/app_shell` 与 Core 不写死任何具体 APP id；`main/app_registry.c` 是唯一 APP 登记处；`smoke` 是框架验证用测试 APP，不是产品 APP，不实现 Today。
- 不实现主题/字体/颜色角色、共享 UI Kit、CJK 字体、启动器/系统页面 UI、旋转/PPA/局部刷新优化、`app_post_ui` 非 UI 任务设备路径、`core_log`、动作/控制面/网络/时间/天气、并发锁或 2d-b 断电注入。
- 目标端硬件/驱动代码无法在主机运行；以主机全量回归 + 目标构建 + Task 5 真机验收作为验证（07 目标组件测试）。设备验证需要用户目视屏幕并触摸确认；agent 用串口日志佐证，不能代替用户目视。
- 刷写前不得擦除 NVS/`data`（不执行 `erase-flash`/`erase-region`）；分区表不变。刷写必须使用用户明确要求的设备端口 `/dev/cu.usbmodem101` 并经 `idf.py -B build/target -p /dev/cu.usbmodem101 flash`。
- 任何设备验证后的固件代码修改都必须重新构建、重刷并至少复验启动/显示/触摸日志与用户确认；不得声称未验证的代码已在设备运行。
- 目标构建环境：`set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u`，构建目录 `build/target`；不要运行 `install.sh`/`export.sh`。主机构建 `build/host`、ASan/UBSan `build/host-asan`。
- 已知 2c 远端 `host-tests` Linux CI 失败按用户指示保持未处理；`design-guards` 应通过。所有测试/验证命令必须在本轮实际运行并读取输出/退出码。

## Review Focus

- **非 UI 任务触碰 LVGL**：LVGL 初始化、显示/输入创建、flush/indev 回调、根容器创建/删除、`lv_timer_handler`、APP `activate/deactivate/on_config` 全部只在 `ui` 任务；`core_ui_root_create/destroy`/`core_ui_scope_*` 有 UI 任务断言，smoke 日志记录 `core_ui_is_ui_task()==1`，main 任务不得调用这些路径。
- **PSRAM 帧缓冲与 DMA/超时**：整屏 466×466 RGB565 帧缓冲在 PSRAM，内部 DMA 分块 12 行；每块 `esp_lcd_panel_draw_bitmap` 必须等待完成信号量并有超时，无论成功/失败都调用 `lv_display_flush_ready`，不能挂死 UI 任务；DMA 缓冲必须在内部 RAM。
- **真机方向/坐标/色序**：CO5300 有 0x06 列偏移、原生扫描方向；触摸需与面板一致（初始 `mirror_x=true, mirror_y=true, swap_xy=false`）；任何错位/镜像/颜色异常必须在设备验收中由用户可见现象与日志暴露并修正，不得仅凭主机测试通过声称显示正确。
- **作用域/根容器生命周期**：根容器在 `activate` 前创建、回调期间有效、`deactivate` 返回后才删除；作用域先销毁（丢弃待处理投递）再删除根；激活失败/持久化失败/根创建失败/launcher/系统页面/configure 均清理；旧 `ctx` 的 `app_ctx_root` 返回 NULL；配置 patch 从 main 任务经 listener → 作用域 → UI 帧钩子 → `on_config`，必须最终送达。
- **刷机后启动与数据保留**：不擦除分区/NVS；首次启动由目标接线激活首个可见 APP（当前为 `smoke`）并保存 current；二次启动从 `nomi.apps-state` 恢复 `smoke`，自检配置已写入则跳过重复 patch；不得出现启动循环、看门狗、旧 2d-a 自测继续覆盖数据或 `smoke` 配置写失败。

## Scope and Decisions

- 3c 是 Step 3 的第二个切片，目标可刷写、可观察、可回归；不是 Step 3 全量完成。
- 新增公开 API：`core_ui_screen_info_t`/`core_ui_screen_info()`、`app_ctx_root()`。新增私有内部 API：`core_ui_root_create/destroy()`、`core_ui_start()` 与 UI 线程/帧钩子配置（目标端）。
- 面板/触摸硬件常量（Waveshare ESP32-S3-Touch-AMOLED-1.75，只作为硬件事实）：LCD QSPI CS=GPIO12、PCLK=GPIO38、D0..D3=GPIO4/5/6/7、RST=GPIO39、无背光 GPIO、SPI2_HOST、40 MHz、RGB565、列起始偏移 6；触摸 I²C 端口 1、SCL=GPIO14、SDA=GPIO15、400 kHz、CST9217 地址 0x5A、RST=GPIO40、INT=GPIO11；触摸方向初始 `swap_xy=false, mirror_x=true, mirror_y=true`（与旧板参考默认一致，真机复核）。
- CO5300 初始化使用下表（Waveshare 1.75 已知可用配置；`0x2A/0x2B` 已含列偏移，后续 `set_gap(0x06,0)`）：

  ```c
  {0xFE, {0x20}, 1, 0}, {0x19, {0x10}, 1, 0}, {0x1C, {0xA0}, 1, 0},
  {0xFE, {0x00}, 1, 0}, {0xC4, {0x80}, 1, 0}, {0x3A, {0x55}, 1, 0},
  {0x35, {0x00}, 1, 0}, {0x53, {0x20}, 1, 0}, {0x51, {0xFF}, 1, 0},
  {0x63, {0xFF}, 1, 0}, {0x2A, {0x00,0x06,0x01,0xD7}, 4, 0},
  {0x2B, {0x00,0x00,0x01,0xD1}, 4, 600}, {0x11, NULL, 0, 600}, {0x29, NULL, 0, 0},
  ```
- 固定初始主题常量：屏幕 466×466、`round=true`、内容安全矩形 `(43,43,380,380)`（圆半径 190px）；`app_ctx_root` 返回全屏 (466×466) 根容器；实现裁决为黑色不透明背景（AMOLED 初始固定主题，避免默认浅色屏幕；待主题/字体计划校准），APP 自行使用安全区。
- 依赖清单（`components/core_ui/idf_component.yml`）：`lvgl/lvgl: "9.4.0"`、`espressif/esp_lcd_co5300: "2.1.0"`、`waveshare/esp_lcd_touch_cst9217: "2.0.0"`、`idf: ">=6.0.0"`；`components/apps/smoke/idf_component.yml` 声明 `lvgl/lvgl: "9.4.0"`。生成并提交根 `dependencies.lock`，不提交 `managed_components/`。
- `sdkconfig.defaults` 新增（保留 `CONFIG_ESP_MAIN_TASK_STACK_SIZE=16384`、`CONFIG_FATFS_LFN_HEAP=y`、16MB/分区配置）：`CONFIG_SPIRAM=y`、`CONFIG_SPIRAM_MODE_OCT=y`、`CONFIG_SPIRAM_SPEED_80M=y`、`CONFIG_SPIRAM_FETCH_INSTRUCTIONS=y`、`CONFIG_SPIRAM_RODATA=y`、`CONFIG_SPIRAM_XIP_FROM_PSRAM=y`、`CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y`、`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y`、`CONFIG_FREERTOS_HZ=1000`、`CONFIG_LV_COLOR_DEPTH_16=y`、`CONFIG_LV_DEF_REFR_PERIOD=16`、`CONFIG_LV_FONT_MONTSERRAT_14/16/20/24/28/32=y`、`CONFIG_LV_USE_BUTTON=y`、`CONFIG_LV_USE_LABEL=y`。`sdkconfig` 是本地生成/忽略文件，重建时删除后由 `set-target` 重新生成。
- `smoke` 测试 APP 的 schema 只有一个字段：`greeting`（STRING，默认 `"Nomi"`，max_length 32，标签 `问候语`/`Greeting`），`settings_version=1`。目标启动自检把 `smoke` 的 `greeting` 改为 `"Nomi online"`（已相等则跳过），用于真机验证配置持久化与 UI 作用域 `on_config`。
- 目标启动顺序（3c 临时接线）：存储 → 配置 → `core_ui_start`（UI 任务内初始化显示/触摸/LVGL）→ UI 线程钩子 `app_shell_configure/app_shell_start` → 若启动器且存在可见 APP，临时激活首个可见 APP（launcher UI 尚未实现；不写死 APP id）→ main 任务做一次配置自检 → 返回。2d-a `target_selftest.c` 不再编译/调用，保留为历史设备自测源码（非 3c 固件）。
- 明确不验证：Today UI/视觉/语言/圆屏布局（T-INT-UI-01 保持 planned）；完整启动器/系统页面；`app_post_ui` 从非 UI 任务的真机路径（3b 主机已覆盖，真机由配置 listener→scope 路径覆盖跨任务投递）；网络/时间/天气/控制面/管理中心/产品 APP。

---

### Task 1: `core_ui_screen_info` 固定屏幕/安全区信息

**Files:**
- Modify: `components/core_ui/include/nomi/ui.h`
- Create: `components/core_ui/src/ui_screen.c`
- Modify: `components/core_ui/CMakeLists.txt`
- Test: `tests/host/test_core_ui_scope.c`
- Test build: `tests/host/CMakeLists.txt`

**Interfaces:**
- Produces: `typedef struct { uint16_t width, height; uint16_t safe_x, safe_y, safe_w, safe_h; bool round; } core_ui_screen_info_t;` 与 `const core_ui_screen_info_t *core_ui_screen_info(void);`
- Values: `{466, 466, 43, 43, 380, 380, true}`；返回静态只读指针，可跨任务查询，不需要 UI 初始化。

- [ ] **Step 1: Write the failing test** — 在 `tests/host/test_core_ui_scope.c` 增加 `test_screen_info`（断言 width/height 466、safe_x/safe_y 43、safe_w/safe_h 380、round 为真、同一指针稳定），加入测试表；`tests/host/CMakeLists.txt` 的 `test_core_ui_scope` 源列表加入 `../../components/core_ui/src/ui_screen.c`。

```c
static int test_screen_info(void)
{
    const core_ui_screen_info_t *info = core_ui_screen_info();
    TEST_ASSERT(info != NULL);
    TEST_ASSERT(info->width == 466 && info->height == 466);
    TEST_ASSERT(info->safe_x == 43 && info->safe_y == 43);
    TEST_ASSERT(info->safe_w == 380 && info->safe_h == 380);
    TEST_ASSERT(info->round);
    TEST_ASSERT(core_ui_screen_info() == info);
    return 0;
}
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`
Expected: 编译失败（`core_ui_screen_info` 未声明/未定义）；其他目标不回归。

- [ ] **Step 3: Implement** — 在 `ui.h` 增加 `#include <stdint.h>`、结构体与函数声明；新建 `src/ui_screen.c` 返回静态 const；把 `src/ui_screen.c` 加入 `core_ui/CMakeLists.txt` 的 SRCS。

- [ ] **Step 4: Run test to verify it passes**

Run: `cmake --build build/host && ctest --test-dir build/host --output-on-failure`
Expected: 17/17 通过（`test_core_ui_scope` 6→7 个测试函数）。

- [ ] **Step 5: Commit**

```bash
git add components/core_ui/include/nomi/ui.h components/core_ui/src/ui_screen.c components/core_ui/CMakeLists.txt tests/host/test_core_ui_scope.c tests/host/CMakeLists.txt
git commit -m "feat: expose core ui screen info"
```

---

### Task 2: `app_ctx_root` 与 App Shell 根容器生命周期

**Files:**
- Modify: `components/core_ui/include/nomi/ui.h`（前置声明 `typedef struct _lv_obj_t lv_obj_t;`）
- Modify: `components/core_ui/private_include/nomi/ui_internal.h`
- Modify: `components/app_sdk/include/app_sdk.h`
- Modify: `components/app_sdk/src/app_sdk.c`
- Modify: `components/app_sdk/private_include/nomi/app_ctx_internal.h`
- Modify: `main/app_shell/src/app_shell.c`
- Test/fake: `tests/host/fake_ui_port.h`, `tests/host/fake_ui_port.c`, `tests/host/test_app_sdk.c`, `tests/host/test_app_shell_lifecycle.c`, `tests/host/test_app_shell_state.c`

**Interfaces:**
- Produces: `lv_obj_t *app_ctx_root(const app_ctx_t *ctx);`（无效 ctx 或 root 为空返回 NULL）。
- Produces: `lv_obj_t *core_ui_root_create(void);`、`void core_ui_root_destroy(lv_obj_t *root);`（私有内部，仅 UI 任务；主机由 fake 提供）。
- `app_ctx_t` 私有结构新增 `lv_obj_t *root;`。
- Fake API：`void fake_ui_port_set_root_create_fail(bool fail);`、`int fake_ui_port_root_create_count(void);`、`int fake_ui_port_root_destroy_count(void);`、`lv_obj_t *fake_ui_port_last_root(void);`；`fake_ui_port_reset()` 清零计数/失败标志/最后根。

- [ ] **Step 1: Write failing tests**
  - `tests/host/test_app_sdk.c` 新增 `test_ctx_root`：`ctx.root` 非空时 `app_ctx_root(&ctx)==ctx.root`；`app_ctx_root(NULL)==NULL`；`ctx.root==NULL` 时返回 NULL。
  - `tests/host/test_app_shell_lifecycle.c` 的 `test_app_t` 增加 `root`，在 `activate`/`deactivate` 回调记录 `ctx->root`；新增 `test_activation_root_lifecycle`：激活 alpha 后 `app_ctx_root(alpha->ctx)==alpha->root!=NULL`、fake create=1；activate/deactivate/on_config 回调期间 root 有效；停用/切换后 fake destroy=1、`alpha->ctx->root==NULL`、`app_ctx_root(alpha->ctx)==NULL`；重新激活得到新的非空 root；launcher/系统页面/configure 均销毁 root；新 `test_root_create_failure`：开启 fake root 创建失败后 `app_shell_activate("alpha")` 返回 `ESP_ERR_NO_MEM`、activate 回调未调用、状态 `FAILED`、前景 launcher、current 清除；关闭失败后可重试成功并得到 root。扩展 `test_activation_failure_and_switch_failure` 断言失败后 root 销毁与 `app_ctx_root(alpha->ctx)==NULL`。
  - `tests/host/test_app_shell_state.c` 在重启恢复用例断言活动 APP 的 root 非空且等于 ctx root。

- [ ] **Step 2: Run tests to verify RED** — `cmake --build build/host` 应因 `app_ctx_root`/`core_ui_root_create`/fake 函数缺失而失败。记录 RED 输出。

- [ ] **Step 3: Implement**
  - `ui.h` 前置声明 `lv_obj_t`；`ui_internal.h` 声明 root create/destroy。
  - `app_ctx_internal.h` 加 `root`；`app_sdk.c` 实现 `app_ctx_root`（校验 `ctx_valid` 与 root）。
  - fake 实现 root 创建（递增计数、返回唯一非空 sentinel 指针）、销毁计数与失败开关；`root_create` 失败返回 NULL。fake 不要求真实 LVGL。
  - `app_shell.c`：`app_shell_activate` 按 scope create → root create → 设置 `g_ctx.scope/root/app_id` → `activate` 的顺序；scope 或 root 创建失败：清理已创建对象、状态 `FAILED`、前景 launcher、`g_active=NULL/g_ctx.app_id=NULL`、尽力 `persist_current(NULL,NULL)`，返回 `ESP_ERR_NO_MEM`（scope 失败保持原有 `ESP_ERR_NO_MEM` 语义）。activate 失败：调用 APP `deactivate`（root/scope 仍有效）→ `core_ui_scope_destroy` → `core_ui_root_destroy` → 清空 ctx 字段/标志 → FAILED/launcher → 清 current；持久化 current 失败：同样清理 → INACTIVE/launcher。`deactivate_active`：APP `deactivate` → scope destroy → root destroy → 清空 ctx 字段/标志 → 清 active/foreground。`shell_reset`：若存在先销毁 scope 再销毁 root 并清空指针。保持 3b 的 on_config pending/queued 语义不变。

- [ ] **Step 4: Run tests to verify GREEN** — 主机 CTest 17/17（`test_app_sdk` 5→6、`test_app_shell_lifecycle` 9→11，`test_app_shell_state` 4）；ASan/UBSan 17/17；`git diff --check` 干净。

- [ ] **Step 5: Commit**

```bash
git add components/core_ui components/app_sdk main/app_shell tests/host
git commit -m "feat: add app ctx root lifecycle"
```

---

### Task 3: 目标端 UI 任务、LVGL 9.4、CO5300 显示与 CST9217 触摸

**Files:**
- Create: `components/core_ui/idf_component.yml`
- Modify: `components/core_ui/CMakeLists.txt`
- Modify: `components/core_ui/private_include/nomi/ui_internal.h`
- Create: `components/core_ui/target/ui_display_esp.c`
- Create: `components/core_ui/target/ui_touch_esp.c`
- Create: `components/core_ui/target/ui_task_esp.c`
- Create: `components/core_ui/private_include/nomi/ui_target.h`（目标内部声明）
- Modify: `sdkconfig.defaults`

**Interfaces:**
- `ui_internal.h`（或 `ui_target.h`）新增：
```c
typedef void (*core_ui_thread_fn_t)(void *arg);
typedef struct {
    uint32_t stack_size;      /* 0 -> 8192 */
    int priority;             /* 0 -> 5 */
    int core_id;              /* <0 -> 1 */
    core_ui_thread_fn_t on_thread_start;
    void *on_thread_start_ctx;
    core_ui_thread_fn_t on_frame;
    void *on_frame_ctx;
} core_ui_start_config_t;
esp_err_t core_ui_start(const core_ui_start_config_t *config);
```
- `core_ui_start` 在 main 任务调用：创建 `ui` 任务并在 UI 任务内完成显示/触摸/LVGL 初始化、`core_ui_port_bind_ui_task()`、执行一次 `on_thread_start`，然后等待初始化结果后返回；初始化失败返回错误（main 记录并 `esp_restart()`，ARC-08）。UI 任务循环每轮调用 `on_frame`（若设置）、`lv_timer_handler()`、`esp_task_wdt_reset()`、按返回值/固定小延迟让出 CPU；订阅 TWDT（失败记录警告）。
- `core_ui_root_create()`：UI 任务内断言；在 `lv_screen_active()` 上创建全屏 466×466 根容器，透明无样式、清除 `LV_OBJ_FLAG_SCROLLABLE` 与 `LV_OBJ_FLAG_CLICKABLE`；失败返回 NULL。`core_ui_root_destroy()`：UI 任务内断言，`lv_obj_delete(root)`，NULL 安全。
- 显示：`esp_lcd_panel_io_spi` QSPI（GPIO 常量见 Scope）；CO5300 初始化序列、`set_gap(6,0)`、reset/init/disp_on/亮度 100；LVGL 9.4 `lv_init`、`lv_tick_set_cb(esp_timer_get_time 毫秒)`、`lv_display_create(466,466)`、RGB565、`LV_DISPLAY_RENDER_MODE_FULL`、全屏帧缓冲 `heap_caps_calloc(466*466, sizeof(uint16_t), MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)`、内部 DMA 分块 `466*12*sizeof(uint16_t)`（`MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA`）、二进制信号量；flush 按 12 行分块复制到内部缓冲→`esp_lcd_panel_draw_bitmap(panel, 0, y, 466, y_end, dma_buf)`（`x_end/y_end` 为不含端点，见 IDF 头文件）→等待 IO 完成信号量（超时记录错误）→最后始终 `lv_display_flush_ready(disp)`；不忽略 `esp_lcd_panel_draw_bitmap` 错误，失败时仍 flush_ready 避免 UI 挂死。
- 触摸：I²C 端口 1、SCL 14、SDA 15、400 kHz；`esp_lcd_new_panel_io_i2c` + `ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG()` + `esp_lcd_touch_new_i2c_cst9217`（x/y_max=466、RST=40、INT=11、levels.reset=0/interrupt=0、swap_xy=false/mirror_x=true/mirror_y=true）；`lv_indev_create` pointer + read 回调（`esp_lcd_touch_read_data`/`esp_lcd_touch_get_data` 填 `lv_indev_data_t`，`PRESSED`/`RELEASED`）。
- UI 任务参数只来自 `core_ui_start_config_t`：stack 默认 8192、priority 5、core 1；不要在 `core_ui` 中引用 app_shell/具体 APP。可观测日志标签 `nomi.ui`：显示就绪 `CO5300 panel ready 466x466`、触摸就绪 `CST9217 touch ready`、任务启动 `ui task started`；启动后约 5 秒及之后每 30 秒记录 `ui stats stack_hwm=... heap_free=... psram_free=... flushes=...`（用于资源基线，不刷屏）。

- [ ] **Step 1: Add dependencies/config and target sources** — 写 `idf_component.yml`、`sdkconfig.defaults` 与上述目标文件；`core_ui/CMakeLists.txt` 加入 `src/ui_screen.c` 与三个 target 源文件；`PRIV_REQUIRES` 加入 `esp_lcd`、`esp_timer`、`esp_driver_i2c`、`esp_driver_spi`、`esp_driver_gpio`、`lvgl__lvgl`、`esp_lcd_co5300`、`esp_lcd_touch_cst9217`（按 IDF 实际组件名修正并在账本记录）。
- [ ] **Step 2: Regenerate target config and build** — 确认 `sdkconfig`/`sdkconfig.old` 为本地生成且被忽略后删除它们（不要触碰 `partitions.csv`/数据分区），运行：
```bash
set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u
idf.py -B build/target set-target esp32s3
idf.py -B build/target build
```
Expected: 组件管理器下载/解析锁定版本并生成根 `dependencies.lock`；`managed_components` 存在 `lvgl__lvgl`、`espressif__esp_lcd_co5300`、`waveshare__esp_lcd_touch_cst9217`；`ui_display_esp.c.obj`、`ui_touch_esp.c.obj`、`ui_task_esp.c.obj` 编译，无 warning/error；`grep` 生成的 `sdkconfig` 含 `CONFIG_SPIRAM=y`、`CONFIG_SPIRAM_MODE_OCT=y`、`CONFIG_LV_COLOR_DEPTH_16=y`、`CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=240`、`CONFIG_FREERTOS_HZ=1000`。记录 `idf.py -B build/target size` 结果。
- [ ] **Step 3: Run host regression** — `cmake -S tests/host -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure`（17/17）、ASan/UBSan 17/17；主机目标不编译任何 LVGL 文件。
- [ ] **Step 4: Commit**

```bash
git add components/core_ui sdkconfig.defaults dependencies.lock
git commit -m "feat: add target lvgl ui runtime"
```

---

### Task 4: 目标 App Shell 接线、APP 清单与 `smoke` 测试 APP

**Files:**
- Modify: `CMakeLists.txt`（`EXTRA_COMPONENT_DIRS` 指向 `components/apps`）
- Create: `components/apps/smoke/idf_component.yml`
- Create: `components/apps/smoke/CMakeLists.txt`
- Create: `components/apps/smoke/include/smoke_app.h`
- Create: `components/apps/smoke/src/smoke_app.c`
- Create: `main/app_registry.h`
- Create: `main/app_registry.c`
- Create: `main/target_selfcheck.c`
- Modify: `main/app_main.c`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `smoke_app`：`const app_descriptor_t`，`id="smoke"`、`version="0.1.0"`、`name_zh="框架自检"`、`name_en="Smoke"`、`icon=NULL`、`default_order=10`、`default_enabled=true`、`settings_version=1`、1 个 `greeting` 字符串设置（默认 `"Nomi"`、max_length 32）、无 actions；导出 `components/apps/smoke/include/smoke_app.h`。
- `main/app_registry.h`：`extern const app_descriptor_t *const g_app_registry[];`、`extern const size_t g_app_registry_count;`、`bool app_registry_contains(const char *app_id);`；`main/app_registry.c` 唯一登记 `&smoke_app, NULL`（count=1），不写死其他 APP。
- `main/app_main.c`：`core_storage_config_t.app_registered = target_app_registered`（遍历 `g_app_registry`，替代 2d-a 写死的 `today`）；初始化 storage/config；`core_ui_start` 配置：`stack_size=8192, priority=5, core_id=1, on_thread_start=target_shell_start, on_frame=target_shell_frame`；UI 线程钩子执行 `app_shell_configure(&cfg)`、`app_shell_start()`；若 `app_shell_active()==NULL && app_shell_visible_count()>0` 临时 `app_shell_activate(app_shell_visible_get(0)->id)`（不写死 id，待 launcher UI 计划替换）；记录 `nomi.target: shell ready active=<id>` 或错误；`on_frame` 只调用 `app_shell_process_ui()`。`core_ui_start` 返回后若 UI 初始化/shell 配置失败：记录 `nomi.target` 错误并 `esp_restart()`；成功后调用临时 `nomi_target_selfcheck_config_patch()`，记录 `nomi.target: NOMI target ready` 并返回 main 任务（UI 任务持续运行）。
- `target_selfcheck_config_patch()`（`main/target_selfcheck.c`，3c 临时代码，非 Core/Shell）：读取 `smoke.greeting`；若已是 `"Nomi online"` 记录 `nomi.selfcheck: greeting already applied` 并返回；否则用 `core_config_value_t{.id="greeting", .type=CORE_CFG_TYPE_STRING, .s="Nomi online"}` 调用 `core_config_app_patch("smoke", 1, false, 0, &value, 1, &result)`，记录 `nomi.selfcheck: greeting patched generation=<n>` 或错误。
- `smoke` UI（仅 UI 任务；只用 `app_ctx_root`/公开 SDK/`nomi/ui.h` + LVGL；不创建任务/定时器；不删除根）：在根容器内创建居中内容（全部位于安全圆内，ASCII 文本，避免未实现的 CJK 字体）：标题 `Nomi`、说明 `App Shell · LVGL 9`、greeting 标签（来自配置，初始 `Nomi`，自检后 `Nomi online`）、按钮 `Tap me`、计数标签 `Taps: 0`；按钮 `LV_EVENT_CLICKED` 增加计数、更新标签并记录 `nomi.app.smoke: tap count=<n>`。`activate` 记录 `smoke activate root=%p ui_task=%d`；`deactivate` 记录 `smoke deactivate`，不删除根；`on_config` 重新读取 greeting 更新标签并记录 `smoke on_config greeting=<s>`；所有 LVGL 回调只在 UI 任务。`app_ctx_root(ctx)==NULL` 时 `activate` 返回 `ESP_ERR_NOMI_NOT_READY`。
- `main/CMakeLists.txt`：SRCS 改为 `app_main.c app_registry.c target_selfcheck.c app_shell/src/app_shell.c app_shell/src/app_registry.c`（不再编译 `target_selftest.c`，保留文件但非 3c 固件）；`PRIV_REQUIRES core_storage core_config core_ui core_common app_sdk nvs_flash fatfs cjson smoke`；PRIVATE include 加上 `main` 根、`app_shell/include`、`app_sdk/private_include`、`core_ui/private_include`、`core_config/private_include`、`core_storage/private_include`。
- 根 `CMakeLists.txt` 在 `project()` 前设置 `set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components/apps")`，使 `components/apps/<id>/` 被 IDF 组件发现（IDF 只扫描 `components/*` 一层）。

- [ ] **Step 1: Implement target wiring and smoke APP** — 按上述接口创建/修改文件；不复制旧项目 UI 代码；不实现 Today；不引入 `app_shell` 的 APP id 特判。
- [ ] **Step 2: Build target** — `idf.py -B build/target build`；Expected:`smoke_app.c.obj`、`app_shell.c.obj`、`app_registry.c.obj` 编译，无 warning/error；`idf.py -B build/target size` 记录镜像大小与余量；`git diff --check -- . ':(exclude)components/cjson'` 干净。
- [ ] **Step 3: Run host regression** — 主机 CTest 17/17、ASan/UBSan 17/17；Python 43、`run_all.py` 5/5（在 Task 6 最终再跑一次并记录）。本任务无新增主机可执行行为（目标 LVGL UI 无法在主机运行；smoke 描述符/生命周期由现有 Registry/Shell 通用测试与 Task 5 设备验收覆盖）。
- [ ] **Step 4: Commit**

```bash
git add CMakeLists.txt components/apps/smoke main
git commit -m "feat: wire target app shell and smoke app"
```

---

### Task 5: 刷写设备并完成首次真机验收

**Files:** 无源码改动（若发现问题按 Task 1–4 的 TDD/构建流程修复并重跑）；证据记录到本计划 Execution Results / 07 / 账本。

- [ ] **Step 1: Preconditions** — Task 1–4 已提交，主机 17/17、ASan 17/17、目标构建成功；`git status` 仅包含预期改动；确认 `/dev/cu.usbmodem101` 存在且未被占用（`lsof /dev/cu.usbmodem101`）。固件为 Task 4 提交构建产物；不得使用 `erase-flash`/`erase-region` 或手工清空 NVS/`data`。
- [ ] **Step 2: Verify build config and artifacts** — 确认生成的 `sdkconfig` 含 PSRAM（OCT/80M）/CPU 240MHz/FREERTOS_HZ 1000/LVGL 16bpp，`idf.py -B build/target build` 成功；记录 `nomi_display.bin` 大小与分区余量。
- [ ] **Step 3: Flash** — 运行：
```bash
set +u; source "$HOME/.espressif/tools/activate_idf_v6.0.2.sh"; set -u
idf.py -B build/target -p /dev/cu.usbmodem101 flash
```
Expected: bootloader/partition/app 写入并 `Hash of data verified`/成功复位；保存输出到 `/tmp/nomi-3c-flash.log`。若出现超时/端口占用，停止占用进程后重试并记录，不得转而擦除数据。
- [ ] **Step 4: Boot 1 serial capture** — 用受管后台任务运行 `idf.py -B build/target -p /dev/cu.usbmodem101 monitor`，捕获到 `/tmp/nomi-3c-device-1.log`，等待 ≥20 秒。Expected 关键日志（实际文案以实现为准，记录到文档）：`esp_psram` 检测到 8MB PSRAM；`nomi.ui: CO5300 panel ready 466x466`；`nomi.ui: CST9217 touch ready`；`nomi.ui: ui task started`；`nomi.target: shell ready ...`；首次启动 `bring-up activate first visible id=smoke` / `active id=smoke`；`nomi.app.smoke: activate root=... ui_task=1`；`nomi.selfcheck: greeting patched generation=...`；`nomi.app.smoke: on_config greeting=Nomi online`；无 panic/WDT/反复重启。记录 UI 任务统计日志（stack_hwm/heap_free/psram_free/flushes）。
- [ ] **Step 5: Visual/touch acceptance with user** — 监控保持运行，向用户确认：屏幕是否显示 `Nomi`/`App Shell · LVGL 9`/`Nomi online`/`Tap me`/`Taps: 0`（位于圆屏安全区、无花屏/错位/颜色异常）；请用户点击 `Tap me`，确认计数变为 `Taps: 1` 且日志出现 `nomi.app.smoke: tap count=1`。用户确认结果写入 07/本计划；如报告黑屏、花屏、方向/坐标异常、触摸无效，按 `systematic-debugging` 定位并修复重刷，不得带着失败结论合并。
- [ ] **Step 6: Boot 2 persistence** — 结束/重启 monitor（或用户断电/复位）后再次捕获 `/tmp/nomi-3c-device-2.log`。Expected：`nomi.target: shell ready active=smoke`（由 `nomi.apps-state` current 恢复）；`nomi.app.smoke: activate ...`；`nomi.selfcheck: greeting already applied`（不重复写配置）；屏幕显示 `Nomi online`；无存储/挂载错误。记录两次启动日志摘要与资源数据。
- [ ] **Step 7: Record evidence** — 保存关键日志行（不提交原始日志，/tmp 本机保留）；记录刷写时间、固件提交、镜像大小、两次启动、触摸/视觉确认、资源基线、设备当前固件为 3c（替换 2d-a 自测固件；NVS/data 未擦除）。若 Task 1–4 之后有代码修复，重复 Step 3–6。

---

### Task 6: 文档/测试/追溯同步、完整回归与 fresh 评审合并

**Files:**
- Modify: `docs/design/01-系统架构与线程模型.md`、`02-App框架与SDK规范.md`、`03-Core服务接口规范.md`、`07-测试与验收规范.md`
- Modify: `docs/design/traceability/ui.csv`（及需要时 `apps.csv`、`traceability/README.md`）
- Modify: `README.md`、`AGENTS.md`、`docs/CONTEXT_HANDOFF.md`、本计划（状态/Execution Results）
- 视评审/设备结果修改代码（TDD + 重新构建/重刷复验）

- [ ] **Step 1: Sync docs**
  - 01：§3.2 目标工程结构（`components/apps/smoke`、target UI 源、`main/app_registry.c`）、§3.5（3c 目标 UI/App Shell 接线现状）、§4.1 已实现的启动步骤与未实现项、§5.1/资源测量（UI 任务栈高水位、堆/PSRAM、镜像大小）、ARC-01 允许表（`main` 对 `app_sdk` 私有头/`core_ui` 私有头/`smoke` 公共描述符头的 PRIVATE include）、ARC-11/29 实现证据。
  - 02：§3.1 `app_ctx_root` 实现与根容器归属；§7 根生命周期；§9.3（3c）目标运行状态、`smoke` 为测试 APP 且非产品、`app_post_ui`/天气/动作/控制面仍未实现；保持 Today/其他 APP 未实现。
  - 03：§2.1 API-08/09/10/11 实现状态（真实 UI 任务、LVGL 9.4、CO5300/CST9217、全屏模式/分块 DMA、`core_ui_screen_info`、根容器、公开 `lv_obj_t` 前置声明）；§2.2 主题/字体/颜色/UI Kit 仍未实现；记录硬件常量/安全区/任务参数/已知限制（旋转/局部刷新/主题字体/CJK 待后续）。
  - 07：新增 **T-COMP-UI-01**（目标 UI 运行时：显示/触摸/LVGL/UI 任务/根容器/App Shell 启动，含 3c 设备验收证据与用户确认）；更新 T-COMP-SCOPE-01（真实 UI 任务/设备作用域/配置 `on_config` 投递已覆盖部分；完整并发压力/LVGL 错误任务断言仍待后续）；更新 T-INT-UI-THREAD-01（结构化 UI 任务 + Debug 断言/日志证据；不含全量 APP 违规扫描）；T-INT-APPSWITCH-01 仍 planned（仅单 `smoke` + 重启恢复，不声称切换/launcher/系统页面完成）；T-INT-UI-01 仍 planned（Today 未实现）；更新主测试函数计数（`test_core_ui_scope` 7、`test_app_sdk` 6、`test_app_shell_lifecycle` 11、`state` 4；CTest 17/17）与 3c 证据（主机/ASan/Python/门禁/目标镜像/启动日志/资源/设备确认）。
  - traceability：`ui.csv` 更新 T-UNIT-UI-01/T-COMP-SCOPE-01/T-INT-UI-THREAD-01，新增 T-COMP-UI-01 行并映射 FR/ARC/API；`apps.csv` 更新 app_ctx_root（若表中有对应项）；README 更新 3c 状态、计划链接；AGENTS/CONTEXT 更新 3c 已完成与设备验证、下一步（主题/字体/UI Kit、Today、time/weather/net、动作/控制面等）与设备当前固件；计划头部改为已确认/已完成并写 Execution Results/Whole-Branch Review。
- [ ] **Step 2: Full verification** — 运行并记录实际输出/退出码：主机 CTest 17/17；ASan/UBSan 17/17（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）；Python 43 OK；`run_all.py --base <base> --head HEAD` 5/5；目标 `idf.py -B build/target build` 成功 + size；`git diff --check -- . ':(exclude)components/cjson'` 干净；`check_links.py`、`check_traceability.py` 通过。若任何固件代码在设备验收后修改，必须重建、重刷并复验（至少启动日志 + 用户确认）。
- [ ] **Step 3: Fresh whole-branch review** — 派发只读评审（范围从 main 基线到 HEAD），重点核对 Review Focus 全部条目、目标代码边界/内存/超时/作用域/文档如实性；Critical/Important 用 TDD 修复并回归（必要时重刷设备），Minor 记录到计划/账本。
- [ ] **Step 4: Merge/push/CI** — `git merge --ff-only` 到 `main`，在 main 复跑 Step 2 全量验证；推送 `origin/main`；轮询 GitHub API 记录 `design-guards`（期望 success）与 `host-tests`（已知 2c Linux 构建失败，按用户指示不调查，记录 run 链接）；更新账本与最终报告。

## Execution Results（2026-12-31）

- **提交**：`398dd58`（Task 1 `core_ui_screen_info`）、`5218e10`（Task 2 `app_ctx_root` 与根容器生命周期）、`3585f35`（Task 3 目标 UI 任务/LVGL/CO5300/CST9217/依赖锁定）、`0d122ca`（Task 4 目标 App Shell 接线、`main/app_registry.c` 与 `smoke` 测试 APP）；文档同步与评审修复提交见分支后续提交。
- **主机验证**：CTest **17/17**（`test_core_ui_scope` 7、`test_app_sdk` 6、`test_app_shell_lifecycle` 11、`test_app_shell_state` 4）；ASan/UBSan **17/17**（`ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1`）；Python **43 OK**；`scripts/checks/run_all.py` **5/5**；`check_links.py`/`check_traceability.py` 通过；`git diff --check -- . ':(exclude)components/cjson'` 干净。
- **目标构建**：ESP-IDF 6.0.2 + ESP32-S3；`nomi_display.bin` **0xa9500** 字节，factory 0x600000，余量 **0x556b00（89%）**；DIRAM **206405/341760（60.39%）**；无 warning/error。`dependencies.lock` 锁定 lvgl 9.4.0、esp_lcd_co5300 2.1.0、esp_lcd_touch_cst9217 2.0.0（传递 esp_lcd_touch 1.2.1、cmake_utilities 0.5.3）。
- **设备验证**（`/dev/cu.usbmodem101`，**未擦除 NVS/data**；最终固件提交 `0d122ca`）：首刷 `idf.py -B build/target -p /dev/cu.usbmodem101 flash` 写入 bootloader/partition/app（0x10000 起 693504 字节）并 `Hash of data verified`。串口确认 PSRAM 8 MB、`CO5300 panel ready 466x466`、`CST9217 touch ready`、`smoke activate root=... ui_task=1`、`shell ready active=smoke`、`restored current=smoke`、`greeting already applied`、`tap count=1..12`、无 panic/WDT/错误；资源 `stack_hwm=1300`、`heap_free=7479760`、`psram_free=7302016`、`flushes=1`（静态）并随触摸增长。用户两次确认（首刷后与最终固件）：屏幕显示 `Nomi`/`App Shell | LVGL 9`/`Nomi online`/`Tap me`/`Taps: 0` 位于圆屏安全区、点击后 `Taps: 1`、显示/触摸正常。
- **`on_config` 设备直证**：临时（未提交）改 `target_selfcheck` 目标值为 `Nomi online!`，用 esptool `--after no-reset` 刷写并捕获 `greeting patched generation=2` → `on_config greeting=Nomi online!`（`flushes=2`）；随后 `git checkout -- main/target_selfcheck.c` 恢复源码、重建并刷回最终固件 `0d122ca`，捕获 `greeting patched generation=3` → `on_config greeting=Nomi online`；最终重启 `greeting already applied`。首刷后的首次启动日志因监视器接入前已完成复位未捕获，其结果由持久化状态（`current=smoke`、`greeting=Nomi online`）证明。所有原始串口日志仅保存在本机 `/tmp`（`nomi-3c-flash.log`、`nomi-3c-device-1.log`、`nomi-3c-device-2.log`、`nomi-3c-stage-boot.log`、`nomi-3c-final-boot.log`、`nomi-3c-final-boot2.log`），不提交。
- **执行裁决/边界**：根容器采用 AMOLED 初始固定黑色不透明背景（计划原文“透明”，为避免默认浅色屏幕；待主题计划替换）；目标端直接集成 LVGL 9.4（未引入 `esp_lvgl_adapter`，它自建 LVGL 任务，不满足自有 UI 任务/帧钩子）；`main/app_shell` 在 `main` 内编译、`components/apps` 通过 `EXTRA_COMPONENT_DIRS` 发现（IDF 只扫描 `components/*` 一层）；`target_selftest.c` 保留但不编译/运行；`main/target_selfcheck.c` 为 3c 临时自检并硬编码 `smoke` id（不属于 Core/Shell，待控制面替换）；`app_registry_contains()` 替代目标入口写死的 `today` 注册检查。设备验证后固件代码未再修改（后续评审若修改代码必须重建、重刷并复验）。
- **未完成/后续**：主题/字体/颜色角色、共享 UI Kit/CJK 字体、启动器/系统页面 UI、旋转/局部刷新/PPA 优化、`app_post_ui` 非 UI→APP 的直接设备路径（3b 主机已覆盖）、Today/产品 APP、网络/时间/天气、动作执行/控制面/管理中心、`core_log`、完整并发压力、2d-b 物理断电注入。`T-COMP-UI-01` 已用 `smoke` 测试 APP 验证；`T-COMP-SCOPE-01`/`T-INT-UI-THREAD-01`/`T-INT-APPSWITCH-01`/`T-INT-UI-01` 仍为 planned（部分覆盖）。3c 不声称 Step 3 全量完成。

### Whole-Branch Review（2026-12-31）

- 评审范围 `3223036..908ebd3`，fresh 只读评审员；评审复查主机 CTest 17/17、ASan/UBSan 17/17、Python 43、`run_all` 5/5、目标构建/镜像 0xa9500/89%、设备日志与全部 Review Focus 条目。
- 结论：**With fixes — 0 Critical / 1 Important / 6 Minor**。未发现正确性、线程归属、内存、生命周期或构建边界缺陷。
- **Important（已修复）**：`README.md` 状态横幅开头仍保留 3a/3b 的“尚未接入目标启动/无设备验证”和“App Shell 目标集成/UI 仍为设计/计划阶段”，与同段 3c 已完成目标接线/设备验证矛盾。已重写为 3c 现状（目标 UI 运行时/App Shell/`smoke` 已接入并真机验证；产品 UI/网络/控制面/启动器/Today 等仍待后续），并提交文档修正。
- **Minor（已处理/文档类）**：计划中“透明根容器”改为实际裁决的黑色不透明根容器；02 §9.1/§9.2 的历史“未接入目标启动/无设备验证”已标注为 3a/3b 当时状态并指向 3c；CONTEXT 中 `components/app_storage` 路径笔误改为 `components/core_storage/target/{nvs_target.c,storage_target.c}`；`ui.csv` 的 `T-COMP-UI-01` 的 `test_ref` 改为设备证据位置（07 §4），并在 notes 说明主机根容器测试与人工/日志证据范围。
- **Minor（记录为后续加固，未改已验证固件）**：`app_sdk.h` 的旧注释仍把 `app_ctx_root`/`app_post_ui` 写成未来项；`core_ui_start` 15 s 超时后保留 task/semaphore 状态（当前唯一路径是 main 立即 `esp_restart()`，重试返回 `ESP_ERR_INVALID_STATE`），应显式化为失败/不可重试；display flush 错误/超时后的在途 DMA 与 `dma_tile` 复用竞态、以及忽略 `area`/`px_map` 仅依赖 `LV_DISPLAY_RENDER_MODE_FULL` 单缓冲假设（建议失败后停刷并文档化/改状态机）；display/touch 部分初始化失败未逐项释放（当前按致命重启处理）；这些均为错误路径/注释加固，不阻塞 3c，设备已验证固件（`0d122ca`）未改动，后续 UI/显示计划一并处理。
- **范围/未验证（评审员亦不判断）**：像素级显示质量/触摸坐标精度仅依据用户两次目视/触摸确认；首刷后首次启动日志未捕获（由持久化状态推断）；设备固件身份仅由 App version 日志确认；帧率/延迟/长时稳定性未测。主题/字体/UI Kit、Today、launcher/系统页面、网络/时间/天气、动作/控制面、`core_log`、完整并发压力、2d-b 仍待后续计划；`T-COMP-SCOPE-01`/`T-INT-UI-THREAD-01`/`T-INT-APPSWITCH-01`/`T-INT-UI-01` 保持 planned（部分覆盖）。3c 不声称 Step 3 全量完成。

---

## Verification Notes

- 本计划包含用户明确要求的设备刷写；仅允许刷写 `/dev/cu.usbmodem101` 的 `build/target` 固件，不执行擦除。若设备不可用/被占用/用户取消，应停在 Task 5 并报告，不得声称设备验证完成。
- 每个主机行为先写失败测试并观察 RED，再实现 GREEN；目标硬件代码以目标构建 + 设备验收作为验证并记录裁决；不得复制旧项目实现代码或引入旧版兼容层。
- 不把 `core_ui`/App Shell 私有头暴露到公开 include；`smoke` 仅通过 `app_sdk`/公开 Core 头/LVGL 访问 UI；不在 Core/Shell 写死 `smoke`/`today` 等 APP id（临时 `target_selfcheck.c` 只作 3c 目标自检并记录为临时）。
- 本计划完成不等于 Step 3 全量完成：主题/字体/颜色、共享 UI Kit、CJK 字体、启动器/系统页面 UI、旋转/局部刷新/PPA 优化、真实 UI 任务下的完整并发压力、Today APP、time/weather/net、动作执行、`core_log`、控制面/管理中心、2d-b 断电注入仍需后续计划评审确认。
- 设备视觉/触摸验收依赖用户；agent 只能提供串口日志、镜像与用户确认记录，不能把日志通过等同于屏幕/触摸体验通过。
