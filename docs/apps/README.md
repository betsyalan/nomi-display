# APP 设计文档

> 状态：目录规范 v0.1；Today 设计 v1.0 已确认并已实现（部分真机验证，2026-12-31）；Custom、Nomi APP、AI 尚未设计。
> 日期：2026-12-30  
> 相关：[工程规格索引](../design/README.md)、[图表样式规范](../design/08-图表样式规范.md)

每个 APP 的功能、UI、交互、配置和验收设计位于独立目录 `docs/apps/<app_id>/`，便于查询、评审和按 APP 维护。**设计文档不替代实现/验收证据；当前 Today 已实现并部分验证，其余 APP 仍未设计。**

## 1. 目录约定

```text
docs/apps/
├── README.md                  # 本索引与目录规范
├── today/                     # app_id = today（首期）
│   ├── README.md              # 入口、摘要、状态、待确认
│   ├── 功能设计.md
│   ├── UI设计.md
│   ├── 配置规范.md
│   ├── 验收与测试.md
│   └── ui/                    # 界面原型 SVG/PNG（产品 UI，不是架构框图）
├── custom/                    # 后续（待创建）
├── nomi/                      # 后续（待创建）
└── ai/                        # 后续（待创建）
```

规则：

- 目录名和 `app_id` 必须与 App Descriptor 的 `id` 一致（`today`、`custom`、`nomi`、`ai`）。
- 每个已设计 APP 至少包含：入口 `README.md`、功能设计、UI 设计、配置规范、验收与测试；UI 原型存于该 APP 的 `ui/` 子目录。
- APP 设计不得偏离 [docs/design](../design/README.md) 的工程契约；需要新的 Core 能力（如字体角色、图标库、配置通知）时，先更新对应规格并评审，不能在 APP 文档中静默假设已存在。
- 架构图、框图、流程图、状态机图、时序图等示意图仍按 [08-图表样式规范](../design/08-图表样式规范.md) 用 `fireworks-tech-graph` 生成并存放在 `docs/design/diagrams/`；`ui/` 中的界面原型产品稿不等于框图。
- 配置字段、动作、数据/隐私、线程/生命周期与测试要求均在各自 APP 目录中明确；配置仍由管理中心按 Descriptor schema 动态渲染，设备端不提供通用 APP 设置页（用户已确认）。
- 变更流程：先改 APP 设计 → 需要时同步工程规格/ADR → 用户评审确认 → 实现 → 按验收测试验证并记录。

## 2. APP 索引

| APP | app_id | 设计目录 | 状态 | 阶段 |
| --- | --- | --- | --- | --- |
| **Today** | `today` | [today/](today/README.md) | **v1.0 已确认；已实现并部分真机验证（2026-12-31）** | 首期第一个产品 APP，用于验证框架；启动器/控制面/完整验收后续补齐 |
| **Custom（自定义）** | `custom` | 待创建 | 未设计 | 后续（Today 通过后） |
| **Nomi APP** | `nomi` | 待创建 | 未设计 | 后续 |
| **AI（原 Voice）** | `ai` | 待创建 | 未设计 | 后续（依赖音频/唤醒/AI 核心） |

> `weather_detail` 只是原生模块结构示例（见 [天气原生APP示例与执行流程](../天气原生APP示例与执行流程.md)），不是产品优先 APP，不建立 `docs/apps/` 目录。

## 3. 当前优先事项

1. **Today 实现后的验收缺口**：完成启动器/系统页面、控制面/管理中心、完整离线/视觉/交互/生命周期/长跑性能验收；逐项状态见 `today/验收与测试.md` 与 `docs/design/traceability/today.csv`。Today 实现与部分设备验证已完成，尚未满足首期全部验收门槛。
2. 后续新增/调整 Core 能力时，先更新 `docs/design/` 规格并按测试验证；Today 私有字体/图标不进入共享 UI Kit。
3. Custom、Nomi APP、AI 的功能/UI 设计在各自阶段开始，不在本阶段提前冻结。
