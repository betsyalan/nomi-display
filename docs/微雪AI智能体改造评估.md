# 旧 dotii-display 固件借鉴微雪 AI 智能体的改造评估

> 命名说明：本文为历史评估，文中 Dotii 指旧项目 `dotii-display` 的固件；新项目统一称 **Nomi Display**，对应的表情 APP 现名 **Nomi APP**。  
> 日期：2026-12-28  
> 参考：Waveshare `ESP32-S3-Touch-AMOLED-1.75` 的 AI 应用教程、小智 AI、MimiClaw（OpenClaw）、ESP-Claw  
> 当前项目：`dotii-display`（固件版本 1.2，ESP-IDF 6.0.2，目标 ESP32-S3）
> 后续说明：本文的“管理中心 AI 网关 / Key 不落设备 / 固件只加显示状态”等是阶段性评估，已被后续“设备端运行期 APP、整机脱离管理中心、设备直连 DeepSeek”的决策取代；最终功能与架构见 [APP平台需求与架构设计.md](APP平台需求与架构设计.md)。

## 结论

**可以借鉴，但不建议把整套小智 AI 固件直接并入当前固件。**

更合适的做法是：

1. **保留 Dotii 现有的“管理中心 → 快照 → 圆屏/音频提示”架构。**
2. **把 AI 编排放在 Mac 管理中心**：模型调用、工具调用、记忆、API Key 都不放进固件。
3. **固件只增加一个“AI 状态/消息”层**，把监听、思考、回答、错误等状态映射到 Dotii 现有表情和圆屏消息卡片。
4. **先做无语音的 AI 助手**（可由管理网页/本地 MCP 工具调用）；再评估按键说话、语音交互，最后才是唤醒词和全双工。

当前板子硬件具备语音潜力：ESP32-S3、8 MB PSRAM、16 MB Flash、466×466 触摸 AMOLED、ES8311 扬声器 codec、ES7210 麦克风 ADC、板载双麦克风和 AEC 电路。麦克风是板载 MIC1/MIC2，没有独立的麦克风插孔；主板的 MX1.25 2P 接口是扬声器输出，可接 8Ω 2W 喇叭。当前固件只使用了扬声器播放提示音，未使用麦克风。

## 1. 三套参考实现分别是什么

微雪的 AI 页面提供的是**三个独立固件/应用方案**，不是当前出厂固件里的一个开关：

| 项目 | 定位 | 关键能力 | 与 Dotii 的关系 |
| --- | --- | --- | --- |
| 小智 AI (`78/xiaozhi-esp32`) | 实时语音 / 多模态 AI 设备端 | 离线唤醒词、音频采集、AEC、Opus、WebSocket 或 MQTT+UDP、屏幕表情、设备端 MCP Server、OTA、在线激活 | 最值得参考“语音状态机 + 表情 + MCP”，但它是另一套完整固件 |
| MimiClaw / OpenClaw | 运行在 ESP32-S3 上的文本 AI Agent | 纯 C/FreeRTOS，IM/Telegram/飞书接入，ReAct 工具循环，本地 Markdown/JSONL 记忆，Cron、Heartbeat、WebSocket 服务 | 可参考 Agent Loop、工具注册、记忆、定时任务；其无屏幕/无语音，不适合直接替换 Dotii |
| ESP-Claw | 乐鑫官方边缘 Agent 框架 | Rust Agent Core + C 服务 + Lua 5.5，事件路由、本地规则、LLM 回退、MCP Server/Client、结构化记忆、Web Console | 架构思想最值得借鉴；完整运行时偏重，当前仓库未见 1.75 现成板级配置 |

许可证：

- 小智 AI：MIT
- MimiClaw：MIT
- ESP-Claw：Apache-2.0

参考时仍需遵守各自许可证和第三方依赖许可证。

### 1.1 小智 AI 的实际边界

来源：<https://github.com/78/xiaozhi-esp32>

- 设备端负责**离线唤醒、音频采集、AEC、Opus 编解码、屏幕表情、拍照和本地外设 MCP 控制**。
- ASR、LLM、TTS、声纹、长期记忆和外部工具主要在云端。
- 支持 WebSocket（开发/调试）和 MQTT+UDP（默认生产链路）两套通信。
- 仓库已经有 `waveshare/esp32-s3-touch-amoled-1.75` 板级目录；其 1.75 配置启用 `CONFIG_USE_DEVICE_AEC=y`。
- 16 MB Flash 的常见分区会给应用留出双 OTA 槽；其中一部分方案还包含约 960 KB 的 `model` 唤醒词分区，或约 8 MB 的 assets 分区。
- 微雪教程明确说明：刷入小智后原程序**不能一起使用，也不能一键切换**，要重新烧录；小智也不能离线运行。

这意味着：如果把当前 Dotii 固件直接替换成小智，会失去：

- 管理中心配置与回环管理 API
- USB `DTU1` 会话
- BLE 配网与设备绑定
- 天气/Bambu 快照和圆屏业务状态
- 电池/深睡/圆屏交互的现有行为

### 1.2 MimiClaw（OpenClaw）值得参考的部分

来源：<https://github.com/memovai/mimiclaw>

- C/FreeRTOS，无 Linux、无 Node.js；适合作为当前 C 固件的代码风格参考。
- 典型任务布局：Core 0 做网络/串口 I/O，Core 1 做 Agent Loop；消息通过 FreeRTOS 队列传递。
- 工具有明确的 JSON Schema 注册表，Agent 在 ReAct 循环中调用工具，且有最大迭代次数和总时间预算。
- 本地记忆按文件保存：`SOUL.md`、`USER.md`、`MEMORY.md`、每日笔记、对话 JSONL 和 Cron 任务。
- Heartbeat 周期检查待办并注入 Agent Loop；Cron 任务可以在重启后恢复。
- 16MB Flash 的参考分区是 2MB×2 OTA + 约 12MB SPIFFS，和当前 Dotii 的 5MB factory + 10MB raw storage 明显不同。

### 1.3 ESP-Claw 最值得参考的是“分层”和“事件路由”

来源：<https://github.com/espressif/esp-claw>

- 三层：Rust Agent Core（推理/会话/记忆/工具）＋ ESP-IDF 原生服务（持久状态、IM、HTTP、MCP、调度器、硬件）＋ Lua 规则运行时。
- 事件路由使用有界队列、固定执行槽、超时、不可变规则快照、不可伪造的执行身份；队列满时拒绝而不是阻塞。
- 处理顺序是：确定性规则优先，无法处理时再交给 LLM；这比所有操作都调用模型更可靠。
- 记忆分为对话记录、档案文件和结构化长期记忆；档案每轮重新读取。
- MCP 同时支持 Server 和 Client，但官方文档也提示其 MCP 开发端点默认关闭且当前未启用鉴权，只能在可信局域网中开启。
- ESP-Claw 官方最低要求 8MB Flash + 8MB PSRAM，支持 ESP32-S3；不过当前仓库里的 Waveshare 板级目录中未看到 1.75 的现成配置。

## 2. 当前 Dotii 固件现状和约束

### 2.1 硬件不是主要短板

当前 BSP 已提供：

- `bsp_audio_codec_speaker_init()`：ES8311 扬声器
- `bsp_audio_codec_microphone_init()`：ES7210 麦克风 ADC
- I2S 收/发通道
- 466×466 AMOLED、触摸、按键、AXP2101 电源管理、PSRAM

当前 `audio_chime` 只初始化扬声器并播放整点/打印完成提示音，没有接入麦克风。小智的 1.75 板级配置使用 24 kHz 输入/输出并启用参考输入和 AEC；这说明音频硬件路线可复用，但当前固件需要新增音频调度、录音缓冲、音频上传与播放互斥。

音频引脚参考（来自 BSP）：I2S MCLK=GPIO42、BCLK=GPIO9、WS=GPIO45、DOUT=GPIO8、DIN=GPIO10；扬声器功放使能/控制=GPIO46。ES8311（0x18）负责输出，ES7210（0x40）负责麦克风采集。

### 2.2 当前架构已经是很好的 AI 边界

```text
天气 / Bambu / 自定义设置
            ↓
      Mac 管理中心
   （配置、令牌、第三方凭据）
            ↓ 5 秒轮询：schema_version=1 快照
      Dotii 固件
   （LVGL、圆屏、触摸、音频提示）
```

- 管理中心持有外部服务的令牌/凭据。
- 固件只解析有界快照，不持有外部服务凭据。
- 设备通过 USB 或 Wi-Fi 获取同一份快照。
- 当前管理接口 `/api/v1/admin/*` 只接受回环地址。

所以把 LLM、MCP 工具、记忆和 API Key 放在 Mac 管理中心，比放进固件更符合现有设计，也更容易安全测试。

### 2.3 资源和分区现状

当前 `partitions.csv`：

| 分区 | 偏移 | 大小 | 实际用途 |
| --- | --- | ---: | --- |
| `factory` | `0x10000` | 5 MB | 当前应用；目前二进制 2,770,288 字节，约 47% 空闲 |
| `storage` | `0x510000` | 10 MB | 当前仅存放一张 466×466 RGB565 自定义帧（约 434 KB）和头信息，绝大部分空闲 |
| `nvs` | `0x9000` | 24 KB | Wi-Fi、显示配置、去重状态等 |

当前没有 OTA 分区。若引入小智式的双 OTA、唤醒词模型或 8 MB 资源区，需要重新划分 Flash，并迁移当前自定义图片。

### 2.4 AI 交互需要改的现有限制

- 设备以 5 秒间隔拉取快照，不适合实时语音流。
- 当前是单槽快照，旧值会被新值覆盖；适合“最新状态”，不适合需要事务确认的一次 AI 动作。
- 当前固件没有通用通知/文字卡片模型。已有 `custom` 页面是用户自定义内容，不应被 AI 随便覆盖。
- 当前字体资源有 7,544 个字形（`ui_font_detail_20.c`），适合常用中文，但没有 emoji 等任意 Unicode 字形。
- 默认 300 秒空闲会深睡；持续唤醒/监听会影响电池续航。
- 当前没有 OTA，也没有对外 MCP 服务。

## 3. 建议借鉴清单

### 3.1 第一优先级：从零风险、可复现的部分开始

| 借鉴项 | 来源 | 在 Dotii 上的落点 | 风险 |
| --- | --- | --- | --- |
| AI 状态机 | 小智 `DeviceState` | 新增 `ai.state`：`idle/listening/thinking/speaking/error`；映射到现有 Dotii 表情、圆屏文字或消息条 | 低 |
| 可选快照字段 | 小智/ESP-Claw 的能力分层 | 在 schema v1 增加可选 `ai` 对象；旧固件忽略，新固件缺失时安全回退 | 低 |
| MCP 工具化 | 小智/ESP-Claw | 在 Mac 管理中心加 MCP Server，先用已有管理 API 做 `dotii.*` 工具 | 低到中 |
| 本地确定性规则优先 | ESP-Claw | 管理中心先判断“该做什么”：天气提醒、打印完成、静音、显示切换；只有自然语言/复杂意图才调用 LLM | 低 |
| 本地记忆/人设 | MimiClaw/ESP-Claw | 存放在管理中心运行目录：`ai/SOUL.md`、`USER.md`、`MEMORY.md`、`sessions/*.jsonl`；不写入固件 | 低 |
| 主动提醒/Heartbeat | MimiClaw | Mac 端定时生成短消息，下一次快照推送；设备端只用现有提示音/新 AI 消息条展示 | 低到中 |
| 工具确认机制 | ESP-Claw 安全边界 | 只读工具直接执行；Bambu 暂停/停止、固件烧录、清空配置等必须二次确认 | 必要 |

#### 推荐的可选 `ai` 快照字段

```json
{
  "ai": {
    "state": "idle",
    "message": "",
    "source": "local",
    "revision": 3,
    "expires_at_epoch": 0
  }
}
```

只给固件传递显示所需的短文本和状态。LLM 提示词、工具结果全文、记忆、API Key 不进入快照，也不进入固件 NVS。

#### 推荐先做的 MCP 工具

- `dotii.get_status`：读取连接、电量、打印、天气等摘要
- `dotii.get_weather` / `dotii.set_weather_location`
- `dotii.set_display`：亮度、休眠、旋转等已有配置
- `dotii.show_message`：新增的 AI 消息条（受长度限制）
- `dotii.set_ai_state`：状态机状态
- `dotii.bambu.command`：暂停、继续、停止，需用户确认
- `dotii.flash_firmware`：**不应暴露给 LLM**，或必须由人工在管理中心独立确认

### 3.2 第二优先级：语音能力（Push-to-Talk 可作为降级/调试入口）

小智已经证明这块 1.75 板可以运行语音交互；但完整搬入需要：

- 麦克风 ES7210 初始化与 I2S RX 通道
- AEC/参考输入
- 音频缓冲、音量与播放通道管理
- Opus 编解码
- 唤醒词模型（ESP-SR）
- WebSocket 或 MQTT 的长连接、鉴权与重连
- 与 LVGL、摄像头、提示音任务的 CPU/内存调度

如果用户要求“直接喊唤醒词”，按 6.1 节的唤醒词路线实现；下面的按键说话仍建议保留为调试与降级入口：

1. 复用现有扬声器提示音链路，统一成音频管理器，避免提示音与 TTS 抢 codec。
2. 按钮按下录音，松开后按短音频上传到 Mac 管理中心或云端。
3. Mac 返回文字/音频，设备显示状态并播放。
4. 先不做持续唤醒词，避免模型分区和耗电问题。
5. 语音链路稳定后，再评估是否引入小智式离线唤醒和全双工 AEC。

### 3.3 第三优先级：暂时不要直接搬的

- **不要搬到设备上的 LLM API Key**：当前管理器已经承担凭据与网络服务，放在固件会扩大泄露面。
- **不要直接整套搬入 MimiClaw 的 12 MB SPIFFS 记忆结构**：可以在 Mac 端复用其文件格式思想。
- **不要直接搬 ESP-Claw 的 Rust + Lua 运行时**：它功能强，但对当前纯 C、已占用 2.77 MB 应用的固件来说过重；先借鉴事件路由、超时、权限边界。
- **不要第一版就做 8 MB assets + 双 OTA + 唤醒词分区**：先证明 AI 状态条和 MCP 工具有用，再决定是否重构分区。
- **不要启用未鉴权的局域网 MCP**：仅限回环或带鉴权的可信客户端。

## 4. 推荐的分阶段落地路线

### 阶段 1（建议先做）：无语音的 AI 桥接

- 固件：只增加 `ai` 可选字段、消息卡片/状态映射，以及简单的超时恢复。
- 管理中心：
  - 新增一个本地 AI 服务/脚本，调用 LLM 或规则引擎；
  - 新增 MCP Server，封装现有管理 API；
  - 新增文件式人设、用户资料、记忆和会话；
  - `show_message` 之类的新接口只接受有界文本，权限最小化；
  - 不把 AI 服务和固件绑定死，管理中心关闭时设备仍正常工作。
- 验证：
  - 旧固件在缺少 `ai` 字段时行为不变；
  - `ai` 超长/非法/过期时回退到空闲；
  - 设备断网、管理中心重启、USB/Wi-Fi 切换时显示不异常；
  - AI 文本不超出字形覆盖范围；
  - 所有写操作可审计、可拒绝。

### 阶段 2：离线唤醒 + 管理中心语音接口

- 用现有双麦 + AEC、ESP-SR 实现“Hi Nomi”唤醒，再录音/上传；PTT 保留为调试与降级入口；
- 将录音/播放放到独立音频任务，避免和 LVGL 抢资源；
- 需要新增音频上传接口、会话 ID、超时、重试和取消；
- 用实测数据决定是否需要 AEC、Opus、更大分区。

### 阶段 3：再评估完整小智式语音产品

只有当前两个阶段无法满足需求时，才考虑把 XiaoZhi 的音频前端、唤醒词、设备 MCP 和云端协议作为一个**独立固件/独立应用**维护，并单独解决：

- 分区表和 OTA
- 唤醒词模型资源
- 与现有 UI 的整合或迁移
- 功耗/深睡策略
- 云端账户、激活和隐私

## 5. 最适合 Dotii 的产品化方向

对“桌面状态屏”来说，**“AI 作为解释层/主动提示层”比“AI 作为语音聊天机器人”更贴近现有价值**：

- “帮我把今天的天气和打印进度总结成一句短话。”
- “打印完成后提醒我，并在屏幕上显示完成消息。”
- “这张 Bambu 相机画面有没有明显打印失败？”（相机帧已经在 Mac 管理中心，不需要设备加摄像头）
- “用自然语言设置屏幕亮度、休眠时间、天气位置。”
- “提醒我下次给打印机换耗材。”

这些功能大部分可以在 Mac 管理中心实现，只需极少量固件改动；同时能保留现有 UI、深睡、USB/WiFi 连接和安全性。

## 6. 当前 DeepSeek API 下的语音闭环

截至 2026-12-28，DeepSeek 官方 API 已提供独立的 ASR 和 TTS 接口，因此语音闭环不必再额外接第三方 ASR/TTS：

- **ASR**：`POST https://api.deepseek.com/v1/tools/asr`，`multipart/form-data` 的 `file` 字段，支持 16 位 PCM WAV 或 Ogg Opus；最长 120 秒、最大 8 MiB；整段上传，**不支持流式识别**。
- **TTS**：`POST https://api.deepseek.com/v1/tools/tts`，或 WebSocket 流式合成；整段合成可返回 WAV 或 PCM，PCM 为 24 kHz、16 位、单声道，适合直接送到 ES8311 播放。
- **聊天**：使用 DeepSeek Chat Completions（或 Responses/Messages）接入模型。

因此硬件条件基本齐备：

- 语音输入：板载双麦克风 → ES7210 → ESP32-S3 I2S；
- 语音输出：ESP32-S3 I2S → ES8311 → NS4150B → MX1.25 2P 喇叭；
- 存储：8 MB PSRAM 可放录音/播放缓冲；
- 联网：2.4 GHz Wi-Fi 已可用；
- AEC：板载电路可用，但首版按键说话可以不用。

最小可行链路：

```text
按键/触摸开始录音
  → 采集 16 kHz、16 位、单声道 WAV（可放 PSRAM）
  → POST 给 Mac 管理中心的本地语音端点
  → 管理中心调用 DeepSeek ASR
  → 文本发给 DeepSeek 对话模型
  → 回答发给 DeepSeek TTS（优先请求 PCM）
  → 管理端回传 PCM/音频给设备
  → ES8311 通过喇叭播放
```

推荐把 API Key 留在 Mac 管理中心；设备只持有访问管理中心的设备令牌。这样与当前“固件不持有外部服务凭据”的设计一致。

当前固件还缺的软件主要是：麦克风初始化、录音/WAV 封装、与提示音共享的音频调度、管理中心语音端点、文本/音频回传、以及 `thinking/ speaking` 状态显示。由于 ASR 不支持流式，第一版应做 **Push-to-Talk（按一下说一句）**，不适合直接做连续对话/随时唤醒。

DeepSeek 官方文档：

- <https://api-docs.deepseek.com/zh-cn/guides/asr/>
- <https://api-docs.deepseek.com/zh-cn/guides/tts/>
- <https://api-docs.deepseek.com/zh-cn/guides/build_a_chatbot/>

### 6.1 “Hi Nomi” 直接唤醒方案

可以做到“喊 Hi Nomi → 等待语音 → 录音 → 上传识别”，但“Hi Nomi”不是一个现成配置项。ESP32-S3 上目前有两条可行路线：

| 路线 | 精确支持 Hi Nomi | 训练/费用 | 资源特点 | 适用阶段 |
| --- | --- | --- | --- | --- |
| **MultiNet 自定义命令词**（小智当前 `Custom Wake Word` 路线） | 需要英文 MultiNet 模型和命令词资源；不能直接把中文拼音示例套到英文 | 无需向乐鑫定制训练；但要做命令词配置、资源和阈值测试 | 官方 MultiNet7 在 ESP32-S3 上约 2.92 MB PSRAM、11 ms/32 ms 帧（不含 AFE/AEC 与应用）；常开检测的 CPU 开销明显高于 WakeNet | 先做可用原型 |
| **乐鑫定制 WakeNet** | 可以精确定制英文 “Hi Nomi” | 乐鑫提供英文等多语言唤醒词定制；一次性定制费；可使用 TTS 样本或真实语料，训练周期需与乐鑫确认 | 官方 WakeNet10 在 S3 上约 434–447 KB PSRAM、单帧 3.27–4.92 ms；常开更省电 | 量产推荐 |
| 现成 WakeNet 唤醒词 | 一般不是 Hi Nomi | 立即使用 | 最省资源 | 仅作为临时替代 |

小智当前的 `Custom Wake Word` 使用 MultiNet 命令词检测，ESP32-S3 上支持中文/英文命令词；它的文档给出的配置方式对中文是空格分隔拼音（例如 `xiao tu dou`）。因此：

- 如果走 MultiNet 路线，应使用 **英文 MultiNet 模型**并添加 `hi nomi` 的英文命令词/音素资源，或使用自定义 assets 中的 `multinet_model.commands`；中文拼音配置不能直接当作英文词。
- “Hi Nomi” 三个音节符合乐鑫关于唤醒词通常 3–6 个音节的建议，但实际误唤醒率/漏唤醒率必须在当前双麦、外壳、环境和播放音量下测试。
- MultiNet 用于常开唤醒属于工程折中；乐鑫文档通常把它作为 WakeNet 后的命令识别。正式产品应优先评估专用 WakeNet，MultiNet 先用于验证。

推荐的固件内状态机：

```text
常开 AFE + 双麦/AEC
  → 检测 "hi nomi"
  → 播提示音 + 显示 listening + 清空录音缓冲
  → VAD/静音超时结束录音（最长 10–15 秒）
  → 转成 WAV / Ogg Opus，上传给 Mac 管理中心
  → 显示 recognizing / thinking
  → DeepSeek ASR → DeepSeek LLM → DeepSeek TTS (PCM 24 kHz/16-bit/mono)
  → 显示 speaking 并播放
  → 播放结束回常开唤醒
```

注意：

- DeepSeek ASR 是整段上传，不能把“识别结果”流式实时显示；要等待录音结束后才会出文字。TTS 流式合成可以缩短回答播放延迟。
- 第一版可以在播放 TTS 时暂停唤醒检测，避免自己的声音触发；AEC 硬件为后续“边播放边唤醒/打断”保留了条件。
- 语音状态需要和当前圆屏页面的 `dotii` 表情、音频提示音协调；不要让唤醒/录音任务阻塞 LVGL。
- “Hi Nomi” 的唤醒词模型资源需要单独存放；当前 16 MB Flash 尾部有 0xF0000（960 KB）未分配空间，适合较小模型；MultiNet 模型若更大，需要从当前 10 MB `storage` 中划出资源区并做一次分区迁移。当前应用 2.77 MB/5 MB，加入 ESP-SR/音频任务后还要实际构建确认 app 分区余量。

## 7. 参考来源

- 微雪 AI 应用教程：<https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-1.75/ESP32-AI-Tutorials/>
- 小智 AI 教程：<https://docs.waveshare.net/ESP32-S3-Touch-AMOLED-1.75/XiaoZhi_AI/>
- 小智 AI 仓库：<https://github.com/78/xiaozhi-esp32>
- MimiClaw/OpenClaw 教程：<https://docs.waveshare.net/MimiClaw/>
- MimiClaw 仓库：<https://github.com/memovai/mimiclaw>
- ESP-Claw 教程：<https://docs.waveshare.net/ESPClaw/>
- ESP-Claw 仓库：<https://github.com/espressif/esp-claw>
- 小智唤醒词文档：<https://docs.xiaozhi.me/zh/development/wake-words.html>
- 乐鑫 WakeNet 定制：<https://docs.espressif.com/projects/esp-sr/en/latest/wake_word_engine/ESP_Wake_Words_Customization.html>
- 乐鑫 MultiNet 命令词：<https://docs.espressif.com/projects/esp-sr/en/latest/speech_command_recognition/README.html>

本次阅读的仓库快照：XiaoZhi `1fd830a`、MimiClaw `4bb3122`、ESP-Claw `1402b2f`。
