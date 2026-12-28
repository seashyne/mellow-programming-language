# MellowLang v3.9.0 — Native Tooling Suite (`lsp`, `test`, `check --json`)

MellowLang **v3.9.0** closes the core native developer-tooling gap — zero Python required — and includes the AI codec lambda-colon fix (`2dbb7e2b`).

## Highlights

- **Native Language Server (`mellow lsp`)**
  - JSON-RPC 2.0 over stdio (`Content-Length` framing) powering the VS Code extension directly.
  - Live `publishDiagnostics` (compile errors + canonical warnings), full-document formatting (`textDocument/formatting`, preserving Clean `end` or AI mode), and keyword/builtin/method completion (`textDocument/completion`).
- **Built-in Test Runner (`mellow test [--json] [path...]`)**
  - Recursively discovers `test_*.mellow`, `*_test.mellow`, `test_*.mai`, and `*_test.mai` files.
  - Runs each top-level `test_*()` function independently (or the whole script when none exist), reporting PASS/FAIL, elapsed ms, exit code, and optional `--json` summary.
- **Structured JSON Diagnostics (`mellow check --json [--strict] <file>`)**
  - Emits `{ok, file, instructions, mode, diagnostics:[{line, col, severity, source, message}]}` for CI, editors, and AI agents.
- **AI Codec Fix Included**
  - Skips type-hint rewriting on lambda body colons (`fn(x): a * x`, `lambda s: s`).

## Install or Self-Update

```bash
mellow update
```
