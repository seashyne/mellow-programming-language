# MellowLang v3.8.0 — Dual Syntax (`function` + `fn` & AI Compact Mode `@mai1`)

MellowLang **v3.8.0** promotes **`function`** as the full canonical declaration while keeping **`fn`** as its sanctioned shorthand alias, and introduces a **lossless dual-syntax system** so humans and AI agents share the exact same language, compiler, VM, and Cranelift JIT/AOT backend.

## Highlights

- **`function` Canonical + `fn` Shorthand Alias**
  - Both `function name(...) ... end` (recommended full form) and `fn name(...) ... end` (shorthand + inline `fn(x):`) pass `mellow check --strict`.
  - `mellow fmt --write` upgrades legacy `def`/`skill` → `function` and `export def` → `export function`.
- **AI Compact Mode (`@mai1` / `.mai`)**
  - Added modular `mellow_ai_encode.inc` and `mellow_ai_decode.inc` supporting 1-to-1 reversible conversion between Human Clean `end` and indentation-free, token-minimal `@mai1` compact brace syntax.
  - Works directly with `mellow run`, `mellow check --strict`, `mellow run --jit-strict`, and `mellow build --aot-strict` on `.mai` files.
  - Convert anytime via `mellow fmt --to-ai <file>` and `mellow fmt --to-human <file>`.
- **VS Code & Documentation**
  - Added `.mai` file association in `vscode-extension/package.json`.
  - Added complete guide [`docs/AI_SYNTAX.md`](../../docs/AI_SYNTAX.md) (including ready-to-paste AI agent prompt) and updated `CANONICAL_SYNTAX.md`, `ALIASES.md`, `README.md`, `SPEC.md`, `CORE_DOCS.md`, `STABLE_CORE.md`, `PROJECT_STRUCTURE.md`, and `INSTALL.md`.

## Install or Self-Update

```bash
mellow update
```
