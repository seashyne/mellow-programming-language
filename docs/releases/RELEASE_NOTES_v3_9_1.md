# MellowLang v3.9.1 — AI Compact Mode (`.mai`) Upgrade

MellowLang **v3.9.1** upgrades AI Compact Mode (`@mai1` / `.mai`) while keeping full `@mai1` backward compatibility, zero Python runtime dependency, and every `.inc`/`.c` module under 300 lines.

## Highlights

- **Dynamic Buffers**: Replaces fixed `1,024`-byte buffers in `mellow_ai_encode.inc` / `mellow_ai_decode.inc` with `FmtBuf` (via `mellow_ai_helpers.inc`), eliminating silent truncation on large maps, lists, and single-line statements.
- **Exact `.mai` Source Maps**: `mellow_decode_ai_source_mapped()` maps `decoded_line -> ai_line` across `mellow check [--json]`, `mellow lsp`, and runtime errors (`MSourceSpan.start_line` / `end_line`).
- **Safe `K`/`Z` Continuations**: `ai_is_cont_after_close()` ensures `Key()` / `Zero()` immediately following `}` never swallow `end`.
- **Four New `@mai1` Shorthands** (`mellow_ai_shorthands.inc`):
  - `import ... as ...` → `I <mod> as <alias>`
  - Single-expression functions → `F f(x:i)->i=>x*2` and `EF f(x:i)->i=>x*2`
  - Inline lambdas → `(params)=>body`
  - Inline `# comment` preserved on the same line (including inside multi-line brackets)
- **BPE Token-Aware Compaction**: `ai_compact_spaces_fb` removes unambiguous spaces around operators/delimiters (measured with Qwen2.5-Coder 151k BPE tokenizer: `-26.7%` bytes / `-15.3%` tokens on the 10-file `.mellow` corpus, up to `-23.1%` on `quickstart.mellow` and `mandelbrot.mellow`).
- **Architecture Note**: Keeps the decode-first pipeline (`mellow_decode_ai_source_mapped` → `mellowc`), ensuring `.mai` automatically works across the VM, Cranelift JIT/AOT, `mellow export`, `mellow test`, `mellow check --json`, and `mellow lsp` without duplicating a second compiler frontend.
