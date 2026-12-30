# 开源语音唤醒与 AI 对话方案调研

> 命名说明：本文为历史调研，文中“当前 Dotii 固件/架构”指旧项目 `dotii-display`；新项目统一称 **Nomi Display**，对应的表情 APP 现名 **Nomi APP**。  
> 调研日期：2026-12-28  
> 目标硬件：ESP32-S3、16 MB Flash、8 MB PSRAM、双麦克风 + ES7210 ADC、ES8311 扬声器、466×466 AMOLED  
> 目标功能：离线提示词唤醒 → 录音 → ASR → LLM → TTS → 喇叭播放

## 结论

有。最值得参考的不是单一项目，而是几个项目各取一部分：

1. **`liyangzmx/esp32-s3-ds4f-iva`**：最接近目标，已经完整实现 **MultiNet7 自定义唤醒 + VADNet 自动判停 + DeepSeek ASR + DeepSeek LLM + DeepSeek 流式 TTS**。纯 C、MIT、16 MB Flash + 8 MB PSRAM；主要障碍是它的硬件驱动针对 INMP441/MAX98357A/SSD1306，需要替换成当前板的 ES7210/ES8311/AMOLED。
2. **`raullenchai/esp32-thinks`**：使用 ESP-SR WakeNet10 + VAD + 任意 OpenAI 兼容的 STT/chat/TTS，流式句子级 TTS 和说话/聆听状态机值得参考。默认唤醒词是 “Hi, ESP”，不是 Hi Nomi；目标板是 Seeed SenseCAP Watcher。
3. **`kahrendt/microWakeWord`**：适合训练自定义低功耗唤醒词，Apache-2.0，TFLite Micro；网上已有模型约 100+ KB。代价是需要自己训练，官方也说明训练自定义模型是高级用户工作。
4. **`openai/openai-live-esp32`**：有当前 **1.75 圆屏板的完整示例**，但使用 OpenAI Live API/WebRTC，触摸 Start/Stop，不做唤醒词；可参考其音频/网页 RTC/板级实现，不能直接接 DeepSeek。
5. **`wangzongming/esp-ai`**：完整 Node.js 服务端 + Arduino/IDF 客户端方案，支持 ESP32-S3/C3 和 IAT+LLM+TTS；但项目本身仍把内置离线唤醒的精准度列为待改进项，完整架构比当前固件重。
6. **`xinnan-tech/xiaozhi-esp32-server`**：小智的后端替代实现，支持 DeepSeek 和多种 ASR/TTS；适合直接采用小智完整产品，不适合把它当作当前 Dotii 固件内的小改动。

**对当前项目的建议**：继续采用已经选定的 **MultiNet 自定义词路线**，但不要再从零写语音链路；优先阅读/裁剪 `esp32-s3-ds4f-iva`，再沿用 XiaoZhi 的唤醒词和状态机思路。若 “Hi Nomi” 的英文 MultiNet 效果不理想，再考虑 `microWakeWord` 自训练或定制 WakeNet。

## 项目对比

| 项目 | 唤醒方式 | AI/语音链路 | 硬件契合度 | 许可证/状态 | 可借鉴部分 |
| --- | --- | --- | --- | --- | --- |
| [liyangzmx/esp32-s3-ds4f-iva](https://github.com/liyangzmx/esp32-s3-ds4f-iva) | ESP-SR **MultiNet7** 常驻监听；示例为中文 “小李小李”；带 VADNet 自动停止 | DeepSeek ASR → `deepseek-flash`（可开联网搜索）→ WebSocket 流式 TTS（24k PCM 环形缓冲） | ESP32-S3/N16R8 一致；驱动为 INMP441 + MAX98357A，需要移植到当前板 | MIT；2026-11-28 | **最完整的语音闭环与 VAD/环形缓冲实现** |
| [raullenchai/esp32-thinks](https://github.com/raullenchai/esp32-thinks) | ESP-SR WakeNet10；默认 “Hi, ESP”；PTT 旋钮 | 三个独立 OpenAI 兼容端点：STT/chat/TTS；chat SSE 流式，分句 TTS；可选本地 openmuse 记忆/工具 | ESP32-S3、IDF 6.0.x；目标 Seeed Watcher；需要换板和音频驱动 | MIT；2026-10-19 | **状态机、VAD/防误触、流式 TTS、服务端兼容设计** |
| [kahrendt/microWakeWord](https://github.com/kahrendt/microWakeWord) | 自定义 TFLite Micro 唤醒词；单声道 16 kHz；两阶段特征提取 | 只负责唤醒，不带 ASR/LLM/TTS | ESP32-S3 可用（经 ESPHome）；模型小、CPU 开销低 | Apache-2.0；早期版本 | 自定义词训练的替代路线；配合自己的 AI 管线 |
| [openai/openai-live-esp32](https://github.com/openai/openai-live-esp32) | 不做唤醒词；当前 1.75 示例为触摸 Start/Stop；连接内可等语音开始 | OpenAI Live API，WebRTC + Opus，24 kHz PCM | **有 1.75 圆屏 + ES7210/ES8311 完整板级示例**；需 IDF 5.5.6，当前项目是 6.0.2 | Apache-2.0；OpenAI 组织下实验项目，README 声明非正式支持 | 当前板的音频、WebRTC、双麦/功放和圆屏集成参考 |
| [wangzongming/esp-ai](https://github.com/wangzongming/esp-ai) | 可定制离线唤醒，另有按钮/串口/外接 ASRPro | Node.js 服务端 + Arduino/IDF 客户端；全链 ASR/LLM/TTS、插件化 | 支持 ESP32-S3/C3；需要 Node.js 服务和完整客户端 | MIT | 完整服务端/客户端的产品化结构和插件设计 |
| [xinnan-tech/xiaozhi-esp32-server](https://github.com/xinnan-tech/xiaozhi-esp32-server) | 由小智设备端 WakeNet 或自定义唤醒 | 小智设备协议；支持 DeepSeek、FunASR、TTS、VAD 等 | 小智固件有本板支持，但这是独立完整产品 | MIT | 作为完整替代产品评估；不适合直接塞进当前 Dotii 固件 |
| [espressif/esp-claw](https://github.com/espressif/esp-claw) | 事件驱动 + 可配规则；不主打低功耗唤醒词 | Rust Agent + C 服务 + Lua，MCP Server/Client | 支持 ESP32-S3；当前没有 1.75 板级配置 | Apache-2.0 | 事件路由、规则优先、本地记忆、MCP |

补充：

- [espressif/brookesia_agent_openai](https://components.espressif.com/components/espressif/brookesia_agent_openai) 是乐鑫官方的 OpenAI Agent Manager 组件，当前文档要求 ESP-IDF `>=5.5,<6`；和当前 6.0.2 不兼容，而且也是 OpenAI Live API/WebRTC 方向。
- [espressif/esp-sr](https://github.com/espressif/esp-sr) 是 WakeNet/MultiNet 的底层；自定义 WakeNet 需要乐鑫的付费定制训练，MultiNet 可以用自定义英文命令词。
- [vletroye/ESP32-S3-Voice-Assistant](https://github.com/vletroye/ESP32-S3-Voice-Assistant) 面向 ESP32-S3-BOX-3，功能很多，但仓库未看到 LICENSE，若要复用代码需先确认许可。
- [tangyiyong/esp32-webrtc-openai](https://github.com/tangyiyong/esp32-webrtc-openai) 面向带摄像头的 ESP32-S3/P4 板，使用 OpenAI Realtime/WebRTC，和当前无摄像头板/DeepSeek 链路不直接匹配。

## 最接近的仓库：esp32-s3-ds4f-iva

该仓库是本轮搜索结果中最直接匹配目标的：

- 目标配置：`16MB Flash + 8MB Octal PSRAM`，ESP32-S3。
- 唤醒：MultiNet7 常驻监听自定义中文词，示例为 `xiao li xiao li`；“唤醒词”通过 pinyin 命令词配置，不是固定 WakeNet 词。
- 录音结束：VADNet（`vadnet1_medium`）自动判断静音，带 320 ms 预缓冲；也支持再次按 BOOT 手动停止。
- 链路：DeepSeek ASR（`POST /v1/tools/asr`）→ `deepseek-flash`，可开启 `deepseek_web_search` → WebSocket TTS。
- 播放：24 kHz/16-bit LE/单声道 PCM，512 KB PSRAM 环形缓冲，支持边合成边播。
- 还带 SoftAP 配网、DeepSeek key 持久化、串口命令、OLED 状态页。

但它不是“插上当前板就能用”：

1. **音频驱动不同**：它默认 INMP441 数字麦克风和 MAX98357A DAC；当前板是 ES7210 ADC + ES8311 codec + NS4150B 功放。需要替换 `main/board/board_audio.c` / `board_config.h`，并处理双麦和 I2S 格式。
2. **显示不同**：它默认 SSD1306 OLED；当前板是 466×466 AMOLED + LVGL。可以保留其语音状态机，把状态映射到现有圆屏。
3. **唤醒模型**：该仓库默认 `mn7_cn` 中文 MultiNet。要实现 “Hi Nomi”，需要切换 `mn7_en` 英文模型并加入英文命令词/阈值测试。
4. **API Key 位置**：它把 DeepSeek key 保存在设备 NVS。当前 Dotii 架构更建议把 key 留在 Mac 管理中心，设备仅把录音上传给管理中心。
5. **分区**：它使用 4 MB factory + 4 MB model；当前是 5 MB factory + 10 MB raw storage（后者目前只用了约 434 KB 自定义帧）。模型区需要重新规划，或利用当前 16 MB 尾部约 960 KB 的未分配空间。
6. **外观/UX**：它没有 Dotii 的天气/Bambu/自定义页/深睡/管理网页；只能借鉴语音部分，不能整体替换。

## microWakeWord 作为“Hi Nomi”的另一条路

`microWakeWord` 是 Home Assistant / ESPHome 生态的离线唤醒库：

- 输入：16 kHz、单声道；每 30 ms 推理，10 ms 步进生成频谱特征。
- 运行时：TensorFlow Lite for Microcontrollers，模型可以在 ESP32-S3 上跑；公开模型如 `okay_nabu.tflite` 约 115 KB，实际 CPU/内存取决于模型和构建。
- 训练：需要 Piper 合成样本、负样本、训练 notebook 和调参；作者明确说“训练新模型面向高级用户，通常需要反复实验”，并非输入一句文字即可得到可靠模型。
- 集成：主要通过 **ESPHome `micro_wake_word`**；要放到纯 ESP-IDF 的 Dotii 固件里，需要自行移植 TFLite 推理/特征提取或通过 ESPHome 维护该功能。
- 优点：自定义词不需要向乐鑫付费；相对 MultiNet，模型小，适合常开；问题：训练门槛、当前早期版本、ESPHome 集成路线与当前自定义 LVGL/管理中心的融合成本。

适合的决策：

- 先把 MultiNet 的 “Hi Nomi” 做通并验证误唤醒率；
- 若 MultiNet 的 CPU/PSRAM 过高或英文识别不稳定，再用 `microWakeWord` 训练 “Hi Nomi”，只替换唤醒引擎，保留后面的录音/DeepSeek/TTS 管线。

## 其他值得参考的工程点

### 来自 esp32-thinks

- chat 输出按句子切分后逐句合成 TTS，模型还在生成时就能开始播放。
- 录音前先维护 1 秒预缓冲，避免吞掉开头。
- 使用能量 + 轻量 VAD 判断有效语音，过滤太短的误触录音。
- 状态明确区分 listening / thinking / speaking；播放时对唤醒做门控。
- STT/chat/TTS 完全独立配置，可接任意 OpenAI 兼容服务。

### 来自 OpenAI Live ESP32 的 1.75 示例

- 当前板共享的 I2S：MCLK=GPIO42、BCLK=GPIO9、WS=GPIO45；扬声器 DOUT=GPIO8，麦克风 DIN=GPIO10，功放使能 GPIO46。
- ES7210 的 MIC1/MIC2 为前置立体声道；它明确不使用厂家的四声道 AEC 配置。
- 24 kHz/16-bit PCM 全双工、每路 20 ms DMA、120 ms 播放缓冲。
- 这些验证过的音频参数可作为我们移植时的基准；但该项目本身不做唤醒词，也不是 DeepSeek。

## 建议的下一步

1. 先基于 `esp32-s3-ds4f-iva` 验证 **MultiNet7 英文模型 + `hi nomi` 命令词** 是否能在当前板双麦上稳定唤醒。
2. 将 `esp32-s3-ds4f-iva` 的 `wuw_detector.c`、`vad_recorder.c`、`asr_client.c`、`tts_client.c` 作为逻辑参考，不直接照搬板级驱动。
3. 使用当前 BSP 的 ES7210/ES8311 驱动替换 INMP441/MAX98357A，并沿用当前 466×466 LVGL 界面。
4. 保留当前 Dotii 的管理中心架构：设备传音频给 Mac 管理中心，由管理中心持有 DeepSeek Key 并代理 ASR/LLM/TTS。
5. 先构建一个最小 PoC：唤醒并打印识别结果；再做 TTS 播放；最后接入 Dotii 状态显示和深睡。

## 参考来源

- <https://github.com/liyangzmx/esp32-s3-ds4f-iva>
- <https://github.com/raullenchai/esp32-thinks>
- <https://github.com/kahrendt/microWakeWord>
- <https://github.com/esphome/micro-wake-word-models>
- <https://github.com/openai/openai-live-esp32>
- <https://github.com/wangzongming/esp-ai>
- <https://github.com/xinnan-tech/xiaozhi-esp32-server>
- <https://github.com/78/xiaozhi-esp32>
- <https://github.com/espressif/esp-claw>
- <https://github.com/espressif/esp-sr>

本轮查看的仓库快照：`esp32-s3-ds4f-iva` e30c023、`esp32-thinks` 8891cb2、`microWakeWord` 4665173、`openai-live-esp32` 4d7aacd。
