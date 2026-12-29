# Nomi Display

New project repository for **Nomi Display** — a from-scratch ESP32-S3 firmware and optional management tool for a 466×466 AMOLED display and AI assistant.

> **Status: design/planning phase.** No firmware or management-center code has been implemented yet. Do not start implementation until the user explicitly approves it.
>
> The old `dotii-display` codebase is kept locally as a behavioral reference only. It is not part of this repository, and there is no legacy adapter or compatibility layer.

## Start here

1. [docs/CONTEXT_HANDOFF.md](docs/CONTEXT_HANDOFF.md) — current state, decisions, and next steps.
2. [docs/APP平台需求与架构设计.md](docs/APP平台需求与架构设计.md) — v0.8 architecture and requirements.
3. [docs/框架设计与首期实施计划.md](docs/框架设计与首期实施计划.md) — framework first, Today first.
4. [docs/待实现APP与功能清单.md](docs/待实现APP与功能清单.md) — remaining apps, features, and design tasks.
5. [docs/天气原生APP示例与执行流程.md](docs/天气原生APP示例与执行流程.md) — native module example.

Some documents retain the former working name **Dotii**; the repository name is `nomi-display`, and the original Voice APP is now **AI APP**.

## Current direction

- Native C APP modules compiled into firmware; no Lua, `.dapp`, runtime app installer, or app store.
- Stable App Shell + App Descriptor/SDK + shared Core Services.
- Priority native apps: **Today**, **Custom**, **Dotii**, **AI**. Framework first; Today first for framework validation.
- Management center handles configuration, actions, status, and firmware flashing; it does not run an APP backend.
- Device runtime is independent of the management center; APP configuration is still edited in the center.
- DeepSeek is called directly from the device for the AI APP, with the key held by the core services; wake is always-on while enabled and suspends automatic deep sleep.
- Bambu is out of scope.

## Repository rules

- Never commit private keys, tokens, passwords, `.env` files, credentials, local configs, or build artifacts. See `.gitignore`.
- Only design/planning documentation is present now. No old implementation code has been copied.
- Every validated code or documentation change should be committed and pushed to `main`.
- Full historical conversation/decision logs and legacy hardware notes are local-only and excluded from this public repository.

## License

GPL-3.0. See [LICENSE](LICENSE).
