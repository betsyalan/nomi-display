# Nomi Display — repository guidance for agents

Read [docs/CONTEXT_HANDOFF.md](docs/CONTEXT_HANDOFF.md) and the linked design documents before making changes.

## Current phase

- **Design/planning only.** Do not start firmware, management-center, or other product code until the user explicitly says to implement.
- Next intended work after approval: framework first, then the native **Today** APP to validate it. Custom, Dotii, and AI are later.

## Non-negotiable project decisions

- APPs are native C modules compiled into firmware. Do not reintroduce Lua, `.dapp`, runtime APP upload/install, app stores, or per-APP rollback.
- Low coupling comes from separate modules, private headers, the App SDK/Core API, and build dependencies; do not add cross-APP private includes or APP-specific branches in Core.
- The old `dotii-display` codebase is reference only. Do not copy old implementation code or add legacy adapters. New work starts from scratch.
- The management center only handles configuration, actions, state, and firmware flashing. It is not a runtime dependency and does not execute APP code.
- APP configuration is edited in the management center. Devices read/apply saved config; they do not provide a generic APP settings page.
- Do not break the user's privacy: the repository is public. Never commit private keys, tokens, passwords, `.env` files, local credentials, or historical conversation logs. `.local-context/` is local-only and must stay uncommitted.
- Every validated code or documentation change should be committed and pushed to `main`.
- Keep user-facing documentation in Chinese unless a file explicitly calls for another language.
- Do not claim an implementation is done until it has been built/tested and the result is verified.
