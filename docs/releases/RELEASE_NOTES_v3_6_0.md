# MellowLang v3.6.0 — Developer Experience & Cross-Platform CI Release

MellowLang **v3.6.0** builds on the permanent **Clean `end` Edition (v3.5.0)** syntax with three major developer-experience upgrades and full cross-platform CI reliability.

## Highlights

- **Built-in Auto-Formatter (`mellow fmt`)**
  - Run `mellow fmt <file>`, `mellow fmt --write <file>`, or `mellow fmt --check <file>`.
  - Automatically converts legacy aliases (`local`/`var`/`keep` → `let`, `def`/`function`/`skill` → `fn`, `export def` → `export fn`, `check` → `if`, `also`/`elseif` → `elif`, `throw` → `raise`, `show` → `print(...)`, `--`/`//` → `#`, `~=` → `!=`, `nil`/`null` → `none`), strips `then`/`do`/trailing `:` on block headers, inserts missing `end` on Python-style indented blocks, and re-indents every block with 4 spaces.
- **Rust-Style Caret Syntax Diagnostics**
  - Syntax errors now render the offending source line and a column caret (`^`) while keeping the `file:line:col: syntax error: ...` header intact for editors and scripts.
- **Ergonomic `list`, `str`, and `map` Method Syntax**
  - Supports chained calls (`xs.len()`, `s.trim().upper()`, `"  hi  ".trim().upper()`, `[5, 2, 8].sorted().reversed()`, `s.contains(...)`, `xs.contains(...)`) and `const`-safe mutating statements (`xs.push(x)`, `xs.insert(...)`, `xs.remove(...)`, `xs.sort()`, `xs.reverse()`, `xs.set(...)`).
- **Updated VS Code Extension Grammar**
  - Updated `vscode-extension/syntaxes/mellowlang.tmLanguage.json` for Clean `end` Edition (`let`, `const`, `fn`, `export`, `struct`, `enum`, `match`, `case`, `end`, `raise`, `..=?`, `->`, `int`, `float`, `str`, `bool`, `any`, `i64`, `f64`).
  - Regenerated `vscode-extension/package-lock.json` fixing the `balanced-match@1.0.3` 404 issue (`1.0.2`).
- **macOS CI Fixes**
  - Migrated retired `macos-13` runner to `macos-15-intel` with `timeout-minutes: 20`.
  - Updated `mellowrt_syscalls.c` to `_POSIX_C_SOURCE 200809L` + `_DARWIN_C_SOURCE 1` on Apple targets.

## Install or Self-Update

If you already have MellowLang installed:

```bash
mellow update
```

See `docs/CANONICAL_SYNTAX.md` and `docs/INSTALL.md` for full guides.
