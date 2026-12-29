# MellowLang v3.10.0 — Functional List Pipelines, LSP Hover/Definition & Column `.mai` Source Maps

MellowLang **v3.10.0** delivers functional list pipelines across `.mellow` and `.mai`, Tier-2 Language Server navigation (`hover` + `definition`) with VS Code `@mai1` syntax highlighting, and column-accurate + package-import-aware `.mai` source maps. Every new and edited `.inc`/`.c` module remains under 300 lines with zero Python runtime dependency.

## Highlights

- **Functional List Methods (`mellowc_hof.inc`, `mellowrt_std_list_sum.inc`)**:
  - `xs.map(fn)`, `xs.filter(fn)`, `xs.fold(init, fn)` (alias `xs.reduce(init, fn)`), and `xs.sum([start])` — plus module forms `list.map`, `list.filter`, `list.fold`, `list.reduce`, and `list.sum`.
  - Lowered directly to VM bytecode (`MOP_CALL_VAL`, `MOP_GETITEM`, `MOP_LEN`) so named functions, inline lambdas (`fn(x): ...` / `(x)=>...`), lexical closures, and fluent method chains (`prices.filter((x)=>x>100).map((x)=>x*1.07).sum()`) work identically in `.mellow` and `.mai`.
- **`mellow lsp` Tier 2 + VS Code `.mai` Highlighting (`mellow_lsp_nav.inc`, `mellowlang.tmLanguage.json`)**:
  - Added `textDocument/hover` (user function/struct/enum/const/let signatures + built-in method docs) and `textDocument/definition` (F12 jump-to-definition) across both `.mellow` and `.mai` files.
  - Added `@mai1`, `=>`, compact statement prefixes, compact type hints (`i`, `f`, `s`, `b`, `n`, `a`, `ls`, `mp`), and method scopes to `vscode-extension/syntaxes/mellowlang.tmLanguage.json`.
- **Column-Accurate & Import-Aware `.mai` Source Maps (`mellow_ai_decode.inc`, `mellowc_imports.inc`, `mellowc_diag.inc`)**:
  - `mellow_decode_ai_source_mapped_ex()` tracks exact 1-based statement columns (`cmap`) alongside line numbers (`smap`), refining token column offsets on packed `;`-separated `.mai` lines for `check [--json]`, `lsp`, and runtime `MSourceSpan` errors.
  - `expand_package_imports_with_offset()` preserves `.mai` line/column mapping even when `.mai` files expand installed package `import`s.
