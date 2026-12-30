# Changelog

## 3.11.0 - 2026-12-29

### Added
- **Default-Deny Dynamic FFI (`--allow-ffi` / `MELLOW_ALLOW_FFI=1`)**:
  - Dynamic shared-library loading (`ffi.load`/`ffi.bind`) now requires explicit `--allow-ffi` or `MELLOW_ALLOW_FFI=1`.
- **Exact 128-Bit Integer Decimal Money (`mellowrt_money_u128.inc`, `mellowrt_money_dec.inc`, `mellowrt_money.c`)**:
  - Replaced floating-point intermediates with portable 128-bit exact decimal arithmetic, overflow checks, and scale-preserving `money_quantize` (`0..8` decimal places).
- **Incremental 16 KiB Data Streaming & SQLite `PRAGMA` Guard (`mellowrt_data_part1..3,6.inc`, `mellowrt_data_csv.inc`)**:
  - Incremental `FILE*` streaming for JSONL and RFC4180 CSV, NUL/`..` path-segment sandbox checks, and mutating `PRAGMA` rejection in `data_sqlite_query`.
- **Ledger, Network & Native Server Hardening (`mellowrt_ledger_part2..4.inc`, `mellowrt_net.inc`, `mellowrt_server.c`, `mellowrt_server_json.inc`)**:
  - Overflow-checked ledger balance math, strict HTTP allowlist origin/path boundary matching, socket recv timeouts, bounded `Content-Length` parsing, and CR/LF response header sanitization.
- **Tests**:
  - Added `tests/native/test_native_builtin_hardening.py` and updated FFI/adversarial suites.

## 3.10.0 - 2026-12-29

### Added
- **Functional List Methods (`native/standalone/src/mellowc_hof.inc`, `mellowrt_std_list_sum.inc`)**:
  - Added `xs.map(fn)`, `xs.filter(fn)`, `xs.fold(init, fn)` / `xs.reduce(init, fn)`, and `xs.sum([start])` (plus `list.map`, `list.filter`, `list.fold`, `list.reduce`, `list.sum`), supporting named functions, inline lambdas, lexical closures, global receivers inside functions, and fluent chaining across `.mellow` and `.mai`.
- **`mellow lsp` Tier 2 & VS Code `.mai` Grammar (`native/standalone/src/mellow_lsp_nav.inc`, `vscode-extension/syntaxes/mellowlang.tmLanguage.json`)**:
  - Added `textDocument/hover` and `textDocument/definition` across both `.mellow` and `.mai` documents.
  - Added `@mai1` directive, `=>`, compact statement prefixes, compact type hints, and method highlighting rules in `mellowlang.tmLanguage.json`.
- **Column-Accurate & Import-Aware `.mai` Source Maps (`mellow_ai_decode.inc`, `mellowc_imports.inc`, `mellowc_diag.inc`)**:
  - Added `mellow_decode_ai_source_mapped_ex()` tracking 1-based statement columns (`cmap`) and token-refined error columns on packed `;`-separated `.mai` lines across compile, canonical, LSP, and runtime `MSourceSpan` diagnostics.
  - Preserved `.mai` line/column source maps even when `expand_package_imports_with_offset()` prepends imported package code.
- **Tests**:
  - Added `tests/native/test_v310_tier1.py` covering functional list methods, LSP hover/definition on `.mellow` & `.mai`, column/import `.mai` source maps, and TextMate grammar scopes.

## 3.9.1 - 2026-12-29

### Added
- **AI Compact Mode (`.mai` / `@mai1`) Shorthands (`native/standalone/src/mellow_ai_shorthands.inc`)**:
  - `import`/`use`/`need ... as ...` → `I <mod> as <alias>`.
  - Single-expression functions (`F f(x:i)->i=>x*2`, `EF ...=>...`) with `smap` expansion and `=>{k:v}` protection.
  - Inline lambda shorthand `(params)=>body`.
  - Inline `# comment` preservation on the same line (including inside multi-line brackets).
- **Dynamic Buffers & Exact Source Maps (`cb45a98d`)**:
  - Replaced fixed `1,024`-byte buffers with dynamic `FmtBuf` in `mellow_ai_helpers.inc` / `mellow_ai_encode.inc` / `mellow_ai_decode.inc`.
  - Added `mellow_decode_ai_source_mapped()` mapping `decoded_line -> ai_line` across `check --json`, `lsp`, and runtime `MSourceSpan`.
- **BPE Token-Aware Whitespace Compaction**:
  - Added `ai_compact_spaces_fb` (preserving `@mai1` backward compatibility), saving `-85` additional Qwen2.5-Coder BPE tokens across the 10-file `.mellow` corpus (`-15.3%` tokens, `-26.7%` bytes vs `.mellow`).
- **Tests**:
  - Added `tests/native/test_v38_ai_shorthands.py` (11 tests) and extended `tests/native/test_v38_dual_syntax.py`.

### Fixed
- Fixed `is_cont` after `}` via `ai_is_cont_after_close()` so identifiers like `Key()` / `Zero()` never swallow `end`.

## 3.9.0 - 2026-12-28

### Added
- **Native Language Server (`mellow lsp`, `native/standalone/src/mellow_lsp.inc`)**:
  - JSON-RPC 2.0 over stdio (`Content-Length` framing) connecting directly to the VS Code extension (`vscode-extension`).
  - Provides live compile + canonical `publishDiagnostics`, full-document formatting (`textDocument/formatting`), and Clean `end` keyword/builtin/method completion (`textDocument/completion`).
- **Zero-Python Built-in Test Runner (`mellow test [--json] [path...]`, `native/standalone/src/mellow_test.inc`)**:
  - Discovers `test_*.mellow`, `*_test.mellow`, `test_*.mai`, and `*_test.mai` recursively (cross-platform POSIX/Win32).
  - Executes top-level `test_*()` functions independently (or whole files) with PASS/FAIL timing and optional `--json` output.
- **Structured JSON Diagnostics (`mellow check --json [--strict] <file>`, `native/standalone/src/mellow_check_json.inc`)**:
  - Emits machine-readable `{ok, file, instructions, mode, diagnostics}` JSON for editors, CI, and AI agents.
- **Tests**:
  - Added `tests/native/test_v39_tooling.py` covering `check --json`, stdio `mellow lsp`, and `mellow test`.

### Fixed
- Includes the AI Compact Mode lambda-colon fix (`2dbb7e2b`) and moves `ai_is_lambda_colon` into `mellow_fmt_helpers.inc` so all `.inc` modules stay cleanly under 300 lines.

## 3.8.0 - 2026-12-28

### Added
- **Dual Syntax: Human Clean `end` ↔ AI Compact Mode (`@mai1` / `.mai`)**:
  - Added `native/standalone/src/mellow_ai_encode.inc` and `native/standalone/src/mellow_ai_decode.inc` for lossless, indentation-free, token-minimal AI Compact Mode sharing the exact same compiler, VM, and Cranelift JIT/AOT backend.
  - Added `mellow fmt --to-ai` (`--ai`) and `mellow fmt --to-human` (`--human`) CLI conversion flags.
  - Compiler (`mellow_compile_source`) and `mellow check --strict` automatically decode `.mai` files and `@mai1`-prefixed sources.
  - Added `.mai` extension to `vscode-extension/package.json`.
  - Added `docs/AI_SYNTAX.md` (grammar, examples, CLI workflow, and ready-to-paste system prompt) and `tests/native/test_v38_dual_syntax.py`.

### Changed
- **`function` Canonical + `fn` Shorthand Alias**:
  - `function` / `export function` are now the full canonical forms (updated `examples/quickstart.mellow`, `mellowc_canonical.inc`, and `mellow_fmt_helpers.inc` so `def`/`skill` → `function` and `export def` → `export function`).
  - `fn` / `export fn` and inline `fn(x):` remain sanctioned shorthand aliases passing `mellow check --strict`.

## 3.7.0 - 2026-12-21

### Added
- **Top-Level `const` Folding & Global `let` Access (`native/standalone/src/mellowc_globals.inc`)**:
  - Pre-scans and evaluates top-level `const` expressions (`1 << 0`, bitwise/arithmetic masks, enums, literals) so functions read them at zero runtime cost in both VM and Cranelift.
  - Added `MOP_LOAD_GLOBAL` (`47`) and `MOP_STORE_GLOBAL` (`48`) so functions can read and update top-level `let` variables cleanly with global slot reservation.
- **Lexical Closure Capture & Chained Calls (`native/standalone/src/mellowc_lambda.inc`, `mellowc_chain.inc`)**:
  - Added `MOP_BUILD_CLOSURE` (`49`) with GC-tracked `MHEAP_CLOSURE_CAPTURES` so closures capture free variables by value (`make_adder(5)(10) == 15`, nested `make_linear(3)(7)(4) == 19`).
  - Added postfix chained call `(...)` handling in `mellowc_chain.inc`.
- **Formatter & Builtins**:
  - Split `mellow_fmt.inc` into `mellow_fmt_helpers.inc` + `mellow_fmt.inc` (both under 300 lines) and added bracket-depth tracking for multi-line `[...]`, `{...}`, and `(...)` literals.
  - Added `int(...)` and `float(...)` builtin aliases mapping to `type.to_int` / `type.to_float`.
- **Tests**:
  - Added `tests/native/test_v37_systems.py`.

### Fixed
- Re-fetched `frame` pointer after `ensure_frames` reallocation in `MOP_CALL` / `MOP_CALL_VAL` to eliminate a heap-use-after-free on deep call stacks (caught by ASan).

## 3.6.0 - 2026-12-20

### Added
- **Built-in Formatter (`mellow fmt`)**:
  - Added `native/standalone/src/mellow_fmt.inc` with `mellow fmt [--write|-w|--check] <file>` (and `format` alias).
  - Normalizes legacy aliases (`local`/`var`/`keep` → `let`, `def`/`function`/`skill` → `fn`, `export def` → `export fn`, `check` → `if`, `also`/`elseif` → `elif`, `throw` → `raise`, `show` → `print(...)`, `--`/`//` → `#`, `~=` → `!=`, `nil`/`null` → `none`), strips `then`/`do`/trailing `:` on block headers, inserts missing `end` on Python-style indented blocks, and strictly re-indents every block with 4 spaces.
- **Rust-Style Caret Syntax Diagnostics**:
  - Added `native/standalone/src/mellowc_diag.inc` displaying the offending source line and column caret (`^`) while keeping the `file:line:col: syntax error: ...` first line intact for editors and scripts.
- **Ergonomic `list`, `str`, and `map` Method Syntax**:
  - Added `native/standalone/src/mellowc_methods.inc` supporting chained calls (`xs.len()`, `s.trim().upper()`, `"  hi  ".trim().upper()`, `[5, 2, 8].sorted().reversed()`, `s.contains(...)`, `xs.contains(...)`, etc.) and `const`-safe statement mutation (`xs.push(x)`, `xs.insert(...)`, `xs.remove(...)`, `xs.sort()`, `xs.reverse()`, `xs.set(...)`) over existing stdlib syscalls for VM + Cranelift parity.
- **VS Code Extension Grammar**:
  - Updated `vscode-extension/syntaxes/mellowlang.tmLanguage.json` for Clean `end` Edition (`let`, `const`, `fn`, `export`, `struct`, `enum`, `match`, `case`, `end`, `raise`, `..=?`, `->`, `int`, `float`, `str`, `bool`, `any`, `i64`, `f64`).
- **Tests**:
  - Added `tests/native/test_v36_dx.py` covering `mellow fmt`, caret diagnostics, method syntax, and `const` list mutation rejection.

### Fixed
- **Cross-Platform CI Release Pipeline**:
  - Switched retired `macos-13` runner to `macos-15-intel` with `timeout-minutes: 20` in `.github/workflows/release.yml`.
  - Upgraded `native/standalone/src/mellowrt_syscalls.c` from `_POSIX_C_SOURCE 199309L` to `200809L` + `_DARWIN_C_SOURCE 1` on `__APPLE__` to resolve `snprintf`, `vsnprintf`, and `_SC_NPROCESSORS_ONLN` errors on macOS ARM64/x64.
  - Regenerated `vscode-extension/package-lock.json` cleanly so `balanced-match` resolves to `1.0.2` instead of the non-existent `1.0.3` (404).

## 3.5.0 - 2026-12-20

### Added
- **Permanent Clean `end` Canonical Syntax (`docs/CANONICAL_SYNTAX.md`)**:
  - Updated `mellowc_lua_blocks.inc` + `mellowc_lua_helpers.inc` (`lb_has_top_colon`) so bare block headers (`if cond`, `elif cond`, `else`, `for i in 0..=n`, `while cond`, `fn f(x)`, `struct S`, `enum E`, `match x`, `case p`, `try`, `catch e`, `finally`) close cleanly with `end` — no `:`, no `then`, no `do`, and safe even when copy-pasted with zero indentation.
  - Updated `mellowc_canonical.inc` (`mellow check --strict`) to enforce the Clean `end` standard (flagging trailing `:`, `then`, `do`, and legacy aliases with exact replacement hints while keeping `mellow run` 100% backward compatible).
  - Updated `examples/quickstart.mellow`, added `docs/CANONICAL_SYNTAX.md`, `spec/mellow-3.5.0-stability.json`, and updated `README.md`, `SPEC.md`, `docs/CORE_DOCS.md`, `docs/STABLE_CORE.md`, `docs/SYNTAX_REFERENCE.md`, `docs/INSTALL.md`, and `tests/native/test_canonical_syntax.py` (including zero-indentation copy-paste test + `then`/`do`/`:` rejection tests).

## 3.4.0 - 2026-12-20

### Added
- **Single-Level Canonical Syntax (`mellow check --strict`)**:
  - Locked one uniform canonical style around `let`: `let` / `const`, `fn` / `fn(x):` / `export fn`, `struct`, `enum`, `if` / `elif` / `else`, `match` / `case`, `while`, `for i in 0..n:` / `0..=n:`, `break`, `continue`, `try` / `catch` / `finally` / `raise`, `none`, `true`, `false`, `!=`, `#` comments, `:` + 4-space indentation, `print(...)`, and `list.push(xs, val)`.
  - Added `native/standalone/src/mellowc_canonical.inc` (139 lines) and `mellow check --strict <file>`, rejecting legacy aliases (`local`, `var`, `keep`, `def`, `export def`, `function`, `skill`, `lambda`, `check`, `also`, `elseif`, `show`, `put ... into`, `throw`, `nil`, `null`, `~=`, `--`, `//`, `then`, `do`, `end`, `repeat`/`until`, `loop`, Lua numeric `for`) with exact line numbers and canonical replacement hints.
  - Legacy aliases continue to execute unchanged under `mellow run` for backward compatibility.
- Added canonical showcase `examples/quickstart.mellow` and regression suite `tests/native/test_canonical_syntax.py` (22 tests covering strict pass, string safety, and 20 legacy alias checks + run compatibility).
- Added `spec/mellow-3.4.0-stability.json` and aligned `SPEC.md`, `README.md`, `docs/SYNTAX_REFERENCE.md`, `docs/STABLE_CORE.md`, `docs/CORE_DOCS.md`, `docs/PROJECT_STRUCTURE.md`, and `docs/INSTALL.md`.

## 3.3.0 - 2026-12-20

### Added
- **Canonical Lua + Python Hybrid Syntax** (standardizing `let`/`const` + `fn` as primary):
  - `let` (mutable) and `const` (compile-time immutable) locked as the primary variable standard; `local`, `var`, and `keep` remain exact compatibility aliases.
  - Explicit Lua-style blocks (`then`, `do`, `elseif`, `else`, `end`, `repeat ... until`, bare `struct`/`enum`/`fn`/`match`/`try`/`catch`/`finally`) plus single-line forms (`if x > 0 then y = 1 else y = 2 end`, `fn sq(x: int) -> int return x * x end`) alongside Python 4-space indentation (`:`) in `native/standalone/src/mellowc_lua_blocks.inc` and `mellowc_lua_helpers.inc`.
  - Lua `--` comments (alongside `#` and `//`), `nil` alias of `none`, `~=` alias of `!=`, and `export fn`.
  - Ranges & Lua numeric loops: `for i in 0..n`, `for i in 0..=n`, and `for i = start, stop[, step] do ... end` with fast `step == 1` codegen in `native/standalone/src/mellowc_loops.inc`.
- **Expressions, Chaining, and Safety**:
  - Bitwise operators (`&`, `|`, `^`, `~`, `<<`, `>>`) in both C VM (`MOP_BIT_AND..MOP_SHR`) and Cranelift native JIT/AOT with matching shift-bounds semantics.
  - Python ternary expression (`a if cond else b`) and membership operator (`in` / `not in`, syscall `335` in `native/standalone/src/mellowrt_std_contains.inc`).
  - Compound indexed assignment (`arr[i] += v`, `arr[i] |= v`, `arr[i] <<= v`, etc.) in `native/standalone/src/mellowc_assign.inc`.
  - Chained field and method access (`a.add(b).len_sq()`, `make_vec(5.0, 9.0).y`, `r.origin.x`) in `native/standalone/src/mellowc_chain.inc`.
  - Compile-time `const` immutability enforcement and lightweight static type checking for annotated declarations and return values in `native/standalone/src/mellowc_typecheck.inc`.
- **Built-in Self-Updater**:
  - `mellow update` / `self-update` / `upgrade` (`--check`, `--version`, `--force`, `--rollback`, `--repo`, `--url`, `--target`) with SHA-256 verification and atomic binary swap (`native/standalone/src/mellow_update*.inc`).
- **Cranelift Native Optimizations** (`native/cranelift/src/codegen/`):
  - `fast_math.rs`: Hacker's Delight magic-multiplier constant modulo (`mod_chain` improved from 450.4 ms / 1.43× to **365.8 ms / 1.06×** Rust `-O`) and power-of-two bitmask lowering.
  - `tco.rs`: Accumulator tail-call elimination with leaf base-case inlining (`fib40` improved from 477.2 ms / 1.95× to **298.5 ms / 1.27×** Rust `-O`) plus `preserve_frame_pointers = false`.
- **Canonical Example & Build Standardization**:
  - Added `examples/quickstart_v33.mellow`.
  - Updated `scripts/build-native.sh` to include `mellow_update.c` and `mellow_cl_rt.c` for plain-cc parity with CMake and Cranelift builds.
  - Updated `docs/PROJECT_STRUCTURE.md`, `docs/SYNTAX_REFERENCE.md`, `docs/STABLE_CORE.md`, `docs/CORE_DOCS.md`, `docs/INSTALL.md`, `SPEC.md`, and `spec/mellow-3.3.0-stability.json`.

### Fixed
- Word-boundary parsing for `stop`, `break`, `continue`, and `return` so identifiers like `stop_flag`, `break_count`, `continue_flag`, and `return_val` parse as normal names.
- `list_literal_has_spread` no longer misclassifies multiplication inside list literals (`[2 * 3, 4 * 5]`) as spread `*`.
- `find_assignment` now accepts `<<=` / `>>=` and excludes `~=`.
- Static type checker treats unannotated functions (internal `"void"`) as dynamic instead of `"none"`.

### Verification
- `tests/native`: **264 passed, 59 skipped, 0 failed** (VM + `--jit-strict` + `--aot-strict`), including new `tests/native/test_lua_python_syntax.py` and `tests/native/test_native_self_update.py`.
- `cargo test --manifest-path native/cranelift/Cargo.toml`: `magic_s64_matches_signed_div` passed.
- Plain-cc build (`scripts/build-native.sh`) without Cranelift verified clean.

## 3.2.0 - 2026-12-06

### Added
- **Structs, Enums, and Pattern Matching** (C VM + Cranelift JIT & AOT):
  - `struct Name:` declarations with typed/untyped fields, constructors, methods (`self`),
    field access (`p.x`), and field mutation (`p.x = v`, `p.x += v`) in `native/standalone/src/mellowc_structs.inc`.
  - `enum Name:` declarations (multiline and inline) with auto-increment and explicit `= N` values.
  - `match <expr>:` / `case <p1> | <p2>:` / `case _:` pattern matching in `native/standalone/src/mellowc_match.inc`.
- **Python Ergonomics** (C VM + Cranelift JIT & AOT):
  - Parallel assignment (`let a, b = 10, 20`), atomic swap (`a, b = b, a`), sequence unpacking (`let x, y = pair`),
    and destructured loops (`for i, v in enumerate(xs):`, `for a, b in pairs:`) in `native/standalone/src/mellowc_destructure.inc`.
  - List comprehensions (`[x * x for x in range(1, 6)]`, `[v for v in xs if v % 2 == 0]`) in `native/standalone/src/mellowc_comp.inc`.
  - String slicing (`s[0:6]`, `s[:4]`, `s[-4:]`) in `native/standalone/src/mellowrt_std_str_slice.inc`.
- **First-Class Functions, Inline Lambdas, and `raise`**:
  - First-class function calls (`f_var(21)`, higher-order `apply(fn, val)`) and inline lambdas
    (`lambda x: x * 2`, `fn(a, b): a + b`, `skill(x): x * 3`) across C VM, Cranelift JIT, and Cranelift AOT
    (`native/standalone/src/mellowc_lambda.inc` + `native/cranelift/src/`).
  - `raise` / `throw` statement (syscall `334`, `native/standalone/src/mellowrt_std_raise.inc`) caught cleanly by `try` / `catch` / `finally`.
- Regression tests across VM, `--jit-strict`, and `--aot-strict`:
  `tests/native/test_native_structs_match.py`, `tests/native/test_native_phase2_ergonomics.py`,
  and `tests/native/test_native_phase3_functional_errors.py`.

## 3.1.0 - 2026-12-03

### Added
- Modular **Cranelift (`0.138`) Native Machine-Code Backend** under `native/cranelift/`
  (`ffi.rs`, `types.rs`, `decode.rs`, `infer.rs`, `codegen/{mod,runtime,ops,lists,syscalls}.rs`, `lib.rs`):
  - **In-memory native JIT** (`mellow run --jit <file>`, `mellow jit <file>`, `--jit-strict`)
    that compiles Mellow bytecode directly to native x86_64 machine code with seamless VM fallback.
  - **Zero-C-compiler Native AOT** (`mellow build <file> -o <out>`, `--aot-strict`, `--vm`)
    that emits native ELF object files directly from Cranelift and links via `/usr/bin/ld` + `mellow_cl_rt.o`
    into ~17 KB standalone Linux executables.
  - **Whole-program fixed-point static type inference** (`i64`, `f64`, `bool`, `str`, unboxed `I64List`/`F64List`)
    with `CallConv::Fast` native function calls and inline bounds-checked list indexing/mutation.
- Optional Python/Rust-style type annotations (`let x: int = 0`, `def fib(n: int) -> int:`)
  and indexed list mutation (`arr[i] = val` / `list.set` syscall `227`) in both the C VM and Cranelift backend.
- One-command Linux Cranelift build & install script: `scripts/build-cranelift-linux.sh`.
- Head-to-head benchmark suite vs `rustc --edition 2021 -O` under `benchmarks/cranelift_vs_rust/`
  (1M prime sieve: 9.8 ms vs Rust 9.9 ms [0.98x], Mandelbrot 800x800: 34.1 ms vs 28.1 ms [1.21x],
  100M serialized modulo chain: 445.2 ms vs 336.0 ms [1.32x], 16.7 KB AOT ELF vs 4,388 KB Rust binary).
- Native Cranelift parity and fallback regression tests in `tests/native/test_cranelift_native.py`.

### Removed
- **The Python reference engine (`src/mellowlang`, 304 files) is gone.** `bin/mellow`
  is the only runtime; it never shells out to Python. Deleted with it: the pip
  package (`pyproject.toml` now only configures pytest), `main.py`, `setup.py`,
  the PyInstaller deb/pkg/Inno-Setup packaging, and the Python-only CLI surface
  (`lsp`, `debug`, `record`/`replay`, `fmt`, `test`, `web`, `bench`, `agents`,
  `playground`, `marketplace`, `control-plane`, metrics/queues/jobs, MMG video/GPU,
  registry server). See `docs/LSP.md` for what editor support remains.
- Python-only tests (`tests/core`, `tests/language`, `tests/test_v*.py`) and the
  Python-vs-native parity suites. `tests/native` and `tests/e2e` now drive the
  compiled binary and compare against recorded expectations
  (`tests/native/golden/`, `tests/native/_golden.py`).

### Changed
- `install.sh` installs the native binary only: no Python, no pip, no CMake.
  `scripts/build-native.sh` builds the CLI with a single `cc` invocation.
- CI builds and tests the native binary; the Python jobs that exercised the
  deleted package are gone.

### Fixed
- `mellow build` on Linux/POSIX now resolves native ELF runner stubs (`stub_x86_64`, `mellow-stub-runner`, `stub_runner`)
  and omits the `.exe` default output suffix instead of bundling Windows PE stubs.

## 3.0.0 - 2026-11-15

### Added
- Mellow v3.0.0 is the first Language Stability Release. `docs/LANGUAGE_SPEC_3_0.md`
  is now the normative specification and classifies every surface as `core`,
  `extended`, or `experimental`; `docs/RUNTIME_PARITY_3_0.md` publishes an honest
  Python VM vs Native C VM parity matrix; and `SPEC.md` points to the v3 contract
  while the frozen 2.9 baseline stays available for historical conformance.
- The native compiler and the Python parser accept compound assignment `+=`,
  `-=`, `*=`, `/=`, and `%=`, desugaring `x op= expr` to `x = x op (expr)`.
- `mellow run --allow-input` (alias `--allow-ask`) permits stdin input reading,
  matching the Python VM's input gate; the standalone native runtime accepts the
  same flag.
- The standalone runtime implements `net_http_get` and `net_http_post` in C
  through the same HTTP(S) transport the package client uses. The calls keep the
  Python VM's contract: net is deny-by-default, the URL must match a
  comma-separated `net_http_allow` prefix list, a third argument becomes a
  `Bearer` token, the response must be a JSON object, and responses larger than
  `net_max_bytes` fail with `NET_QUOTA_BYTES`. HTTP 4xx/5xx statuses report
  `NET_HTTP_STATUS: <code>`, invalid JSON reports `NET_HTTP_BAD_JSON`, and
  malformed calls report the same argument errors as the reference. Configure a
  run with `--allow-net`, `--net-http-allow=<prefixes>`, `--net-max-bytes=N`,
  `--net-timeout=S`, or the `MELLOW_ALLOW_NET` / `MELLOW_NET_HTTP_ALLOW` /
  `MELLOW_NET_MAX_BYTES` / `MELLOW_NET_TIMEOUT` environment variables; AOT
  binaries read the environment form. `net_ws_connect`, `net_ws_send`,
  `net_ws_recv`, `net_ws_close`, and `net_ws_state` run a native RFC 6455 client
  for `ws://` URLs: masked client frames, ping/pong, fragmented-message
  reassembly, a 16-connection cap, and text-or-base64 receive results. On
  Windows, `wss://` uses the WinHTTP WebSocket transport with normal certificate
  validation; `MELLOW_WS_INSECURE=1` disables validation only for loopback hosts
  so a local self-signed test server can run. POSIX builds report
  `NET_WS_TLS_UNAVAILABLE` until a libcurl WebSocket transport is enabled. Both
  checked-in stubs are regenerated with the new builtin table.
- `tests/native/test_native_net_standalone.py` runs a local HTTP server, a local
  WebSocket echo server, and a self-signed TLS WebSocket server, then compares
  GET, POST, bearer headers, sandbox denial, allowlist rejection, 404, byte
  quota, environment configuration, WS echo, WS JSON payloads, WS state/close,
  wss echo, and the untrusted-certificate rejection against the Python VM (wss
  is checked natively because the Python client also rejects the test cert).
- The standalone runtime implements the secure save envelope in native C:
  `save_init`, `save_set`, `save_get`, `save_commit`, `save_load`, `save_list`,
  `save_delete`, and `save_clear` (syscalls 390-397) run without Python. The
  `.msav` writer emits the same `MSAV` v1 layout as `mellowlang.save_core`
  (HKDF-SHA256 key derivation, ChaCha20-Poly1305 ciphertext, 16-byte tag),
  writes atomically through a `.tmp` sibling, enforces the 10-slot and 1 MiB
  defaults (overridable with `MELLOW_SAVE_SLOTS_MAX` / `MELLOW_SAVE_BYTES_MAX`),
  and rejects modified files with `SAVE_TAMPERED`. Version 2 files that carry a
  detached signature still load and expose `$signature`; server-signed commits
  remain Python tooling. `tests/native/test_native_save_standalone.py` checks
  round-trips, cross-engine reads in both directions, tamper rejection, and the
  slot/byte quotas against the Python VM.
- The native compiler accepts `for ... in range(start, stop, step)` with a
  negative step, rejects a zero step with `range: step cannot be 0`, iterates
  lists and strings, evaluates `**` right-associatively, decodes string escapes
  (`\n`, `\r`, `\t`, `\\`, `\"`, `\'`, `\uXXXX`), treats a tab as four columns
  of indentation, and keeps identifiers up to 128 characters. The loop body
  moved to `native/standalone/src/mellowc_loops.inc`.
- `tests/native/test_native_loops_standalone.py` pins the loop, operator,
  escape, and indentation behaviour against the Python reference CLI.
- `tests/native/test_native_ffi_posix.py` covers the standalone FFI surface on
  Linux/macOS: it compiles a C shared library on the fly and checks `ffi.load`,
  `ffi.bind`, integer/float/string argument marshalling, list expansion,
  missing-library and missing-symbol errors, and call-after-close. The
  Windows-only PE FFI suites now carry platform skip guards with a pointer to
  this file, and `tests/e2e/common/env.py` falls back to a `zig` on PATH when
  the bundled compiler is absent.

### Fixed
- `sv_hmac_sha256` allocated `64 + msg_len` bytes but wrote the 32-byte inner
  digest at offset 64, so every save commit with a short message corrupted the
  heap and exited with `STATUS_HEAP_CORRUPTION` (`0xC0000374`) at the first
  `fopen`. The buffer now reserves at least 96 bytes.
- `mellow export` failed to link generated DLLs with `undefined symbol:
  mellowrt_save_syscall` because the Zig compile command did not include
  `native/standalone/src/mellowrt_save.c`. The same source is now in the stub
  rebuild script and every native test build list, so clean Linux/CI builds and
  regenerated `share/mellow/stubs` link as well.
- The E2E `run_command` timeout path called `.decode()` on an already-decoded
  string, turning a slow test into `AttributeError` instead of a timeout result.
- The B21 indentation test expected a tab plus four spaces to be rejected; a
  tab is four columns, so the case now uses a tab plus two spaces.
- Native `type.to_int` and `type.to_float` freed the input string before
  reading the `strtod` end pointer, a use-after-free that produced random
  results under `-O2`, and accepted formats the Python reference rejects
  (hex floats) while rejecting ones it accepts. String conversion now uses a
  dedicated parser that mirrors CPython `float()` for ASCII text: surrounding
  whitespace, digit separators, `inf`/`infinity`/`nan`, exponents with required
  digits, and no hex literals; `to_int` maps non-finite results to the
  reference's `0` fallback. `tests/native/test_native_std_standalone.py` pins
  the edge cases against the Python VM.
- `mellow export` and `mellow build` on Linux/macOS resolved the bundled Zig
  compiler and runtime root from Windows-only paths and mishandled exit codes
  from `system()`. Path resolution now uses the executable's own directory
  (`/proc/self/exe`, `_NSGetExecutablePath`), normalizes separators, and
  reports child exit statuses correctly.

## 2.9.10 - 2026-11-06

### Added
- The standalone `mellow` executable now implements the data standard library
  in native C: `std.string` (UTF-8 `len`/`chr`/`ord`, padding, `format`),
  `std.list`, `std.map`, `std.type`, `std.json` encode/decode, `std.math`
  (including vectors, `distance`, `angle_between`, and `sum`), `std.time`,
  `std.assert`, and `std.event`. No Python process is involved. Async and
  callback helpers remain Python-only: `list.map/filter/reduce/map_fn/filter_fn`
  must call a Mellow function. Native lists and maps are value types, so `list.push`,
  `list.insert`, `list.remove`, `list.pop`, `list.sort`, and `map.set` return
  new collections instead of mutating the receiver; the Python VM still mutates.
  `tests/native/test_native_std_standalone.py` diffs native stdout against the
  Python VM for every family and pins the value-semantics difference;
  `docs/STDLIB_REFERENCE.md` records the coverage table.
- The same standalone runtime now implements `std.game` in native C: all eleven
  easing curves, `tween.step`, bounds-aware `grid.neighbors4`/`neighbors8`,
  `path.astar` (Manhattan or Chebyshev heuristic, `1.41421356237` diagonal cost,
  Python heap tie-breaking), `scene.create`, `entity.create`, `entity.move`,
  `physics.collide_aabb`, and `anim.frame`. The `ai.*` behaviour helpers also run
  natively: `steering.seek/flee/arrive/wander/patrol` and
  `perception.in_range/in_sight/nearest/filter_range`, including Python's
  `float()`/`int()` coercions and non-negative modulo. A 120-grid A* fuzz run
  and `tests/native/test_native_game_standalone.py` confirm byte-identical
  output against the Python VM; only function-callback helpers remain
  Python-only.
- The same runtime implements `ai.utility_choose`, `ai.bt_tick`, and
  `ai.fsm_tick` in native C. `bt_tick` and `fsm_tick` resolve the syscall named
  by their node or state map through the compiler's builtin table and re-enter
  the default dispatcher, so selector/sequence ordering, `success`/`fail`/
  `running` passthrough, `None`-context zero-arg calls, and the Python VM's
  `[value]` vs list-expansion argument rules all match. Unknown syscall names
  fail with the same `SANDBOX: syscall not allowed` message, and the parity
  cases live in `tests/native/test_native_game_standalone.py`.
- The standalone runtime implements the `std.data` read side in native C:
  `open_jsonl`, `open_csv`, `next`, `info`, `close`, `cancel`, `project`,
  `where`, and `sum`. CSV parsing follows `csv.DictReader` for quoting,
  embedded newlines, blank lines, duplicate headers, missing columns, and extra
  values (under the `null` key). Limits match the Python defaults (batch 1-1000,
  eight open streams, 1 MiB records), paths obey the `fs` sandbox, and the
  Python reader's auto-close on `StopIteration` is preserved.
  `tests/native/test_native_data_standalone.py` diffs the output against the
  Python VM.
- `data_sqlite_open`, `data_sqlite_close`, `data_sqlite_query`, and
  `data_sqlite_execute` run in the standalone C runtime through the vendored
  SQLite 3.54.1 amalgamation (`native/standalone/vendor/sqlite/`). Statement
  classification, parameter binding, row limits, read-only opens, and
  `--data-write` gating match `DataCoreError` behavior in the Python VM.
- `mellow run --engine c --data-write` now stays on the standalone runtime: the
  probe no longer sends write-enabled runs to the Python VM, and `--data-write`
  plus `--data-max-rows` are forwarded to the binary.
- `std.ai.api_complete` can talk to any OpenAI-compatible endpoint instead of
  only returning the offline stub. Configure a provider with `base_url`,
  `model`, and `api_key` or `api_key_env`; the call POSTs to
  `{base_url}/chat/completions` and returns `response`, `model`, and `usage`.
  Keys are never echoed: `api_providers()` and returned configs redact them.
  The client reuses the `net_http_*` sandbox rules (`allow_net` plus
  `net_http_allow`), the 0.1-120 s timeout clamp and `net_max_bytes`, and leaves
  offline providers byte-identical. `tests/core/test_ai_provider.py` covers the
  request shape, environment-variable keys, redaction, and both sandbox
  refusals; `docs/STDLIB_REFERENCE.md` documents the configuration.
- The standalone `mellow` executable now runs the whole `std.ai` surface in
  native C: neural models (`model_create`, `train`, `predict`, `model_save`,
  `model_load`, `loss_history`, `model_info`), tiny causal LLMs (`llm_create`,
  `llm_train`, `llm_eval`, `llm_generate`, `llm_complete`, `llm_chat`,
  `llm_dataset`, `llm_tokenize`, `llm_save`, `llm_load`), embeddings, vector
  search, RAG answers, prompt templates, sessions, runtime/provider reports, and
  the tensor kernels, reported under the `mellow-native-c` backend. No Python
  process is involved. Randomness matches CPython MT19937: `random()`,
  `random(n)`, `random(a, b)` and model training reproduce the Python VM for the
  same seed. `--seed N` and `--seed=N` are accepted anywhere on the command line
  and stripped before dispatch, so scripts never see the flag. `ai.decide`,
  `prompt_template` and errors render containers with Python's `str()`/`repr()`
  spelling, and `.mmodel`/`.mllm` checkpoints load across engines. The only gap
  on the native surface is `api_complete`'s OpenAI network transport, which runs
  on the Python host; offline and `local-rag` providers behave identically.
  `tests/native/test_native_ai_standalone.py` diffs native stdout against the
  Python VM for every call family.

### Performance
- The standalone runtime heap now finds a tracked pointer in constant time.
  `heap_find` used to scan the global block list, and every value release and GC
  mark calls it, so loops that churn containers paid O(heap) per free and became
  quadratic. The list stays for sweep iteration; a pointer-keyed bucket index
  (`mellowrt_heap.inc`) answers the lookup, grows at a 3/4 load factor and drops
  entries during the sweep. Measured on the Release standalone binary: money
  1,000 steps 188.4 ms -> 9.5 ms, 4,000 steps 3,438.4 ms -> 21.1 ms; ledger 80
  posts 15,128.4 ms -> 29.9 ms, and 160 posts, which did not finish before,
  now takes 129.9 ms. The remainder of the ledger curve is the per-post clone of
  the whole book, not the heap.

### Docs
- The README now publishes measured performance instead of leaving speed
  unstated: 6.4 ms startup floor, 8.2-8.9 million rows/second and 3.2-3.4x the
  Python VM for in-memory data transforms, 58 ms for 9,000 `money_add` calls,
  and the honest interpreter position (about 2x CPython, about 4.7x slower than
  Lua 5.4). `benchmarks/native_vs_zig/RESULTS_2026-11-05_HEAP-INDEX.md` records
  the post-heap-fix re-measurement, the 2026-11-02 cross-language report gains a
  dated addendum, and `docs/DATA_PROCESSING_CORE.md` replaces its v2.7.1
  figures with the current measured range.
- `docs/STDLIB_REFERENCE.md` documents the standalone `std.ai` surface, the
  `--seed` flag with three-engine random parity, and the offline limit on
  OpenAI transport instead of calling `random(...)` a compile error.

### Structure
- Split the two benchmark entry points into concern packages behind unchanged
  command lines. `benchmarks/run_all.py` (423 lines) now holds only argument
  parsing, `main`, and the two JSON helpers and delegates to `bench_suite/`:
  `config.py` (paths, `Profile`, `PROFILES`), `environment.py` (tool versions,
  git commit, environment block), `suite.py` (section runners and `run_suite`)
  and `report.py` (`SUMMARY_METRICS` and the Markdown renderer).
  `benchmarks/native_vs_zig/run_compare.py` (399 lines) keeps only `main` and
  delegates to `native_compare/`: `workloads.py`, `process.py`, `builders.py`,
  `runners.py` and `compare.py`. Every moved definition is source-identical, both
  scripts keep their `--help` and `ROOT`-relative defaults, and a quick-profile
  run with `--skip-cross-language` still produces all four measured sections plus
  the skipped cross-language marker. `tests/language/test_benchmark_layout.py`
  pins the facades and the module sets.
- Split the Cloudflare public-registry Worker (`apps/deploy/cloudflare-public-registry/
  src/index.ts`, 409 lines) into one module per concern behind the same wrangler
  entry: `types.ts` (the `Env` bindings and `MAX_ARCHIVE_BYTES`), `http.ts` (security
  headers, JSON response, body reader), `auth.ts` (SHA-256, token lookup, publish
  scope, requester), `manifest.ts` (visibility/authors/creator/badges/row
  derivation), `pages.ts` (HTML escaping, page shell, registry and package-detail
  pages) and `validation.ts` (package name, version, namespace owner). `index.ts`
  keeps only the fetch route table and is 236 lines; `main` in `wrangler.toml` is
  unchanged. Every moved declaration is byte-identical to HEAD and so is the fetch
  body, and the package type-checks under `strict` with the global TypeScript
  compiler against a minimal `D1Database`/`R2Bucket` shim because the app has no
  installed `node_modules`.
- The playground UI script (`src/mellowlang/playground/assets/app.js`, 483 lines) is
  not split yet: the browser fetches exactly `/app.js`, and the only place that could
  serve further modules is `playground/server.py`, which still carries uncommitted
  work.
- Split the 15 native C sources over 300 lines into fragment parents. C cannot split
  one translation unit across import seams, so each parent keeps everything before
  the first seam and `#include`s contiguous `*_partN.inc` slices in order; the
  fragments are never compiled separately, so no CMake or `setup.py` source entry
  changed. Seams are top-level function starts, `/* ── ` section banners, and - for
  the giant dispatch loops - `case` labels inside the switch. Seam detection tracks
  brace, preprocessor, comment and paren depth so a multi-line signature is never
  cut, and every split proves byte-identical reconstruction from parent plus parts.
  - `native/standalone/src/`: `mellowc.c` 11 + 3 parts (150/280/191),
    `mellowc_fastloops.inc` 13 + 3 (274/259/51), `mellowrt_core.c` 31 + 4
    (289/255/252/103), `mellowrt_ledger.c` 17 + 4 (285/253/168/223),
    `mellowrt_storage.c` 41 + 4 (290/250/283/111), `mellowrt_syscalls.c` 56 + 4
    (285/282/290/24) and `mellowrt_main.c` 38 + 2 (194/94).
  - `native/mellowvm/src/`: `mellowvm_module.c` 139 + 2 (266/234), `mellowvm_exec.inc`
    17 + 3 (287/261/127), `mellowvm_storage.inc` 16 + 3 (227/261/281) and
    `mellowvm_syscalls.inc` 12 + 4 (39/255/275/189). The parent keeps the struct,
    opcode table and forward declarations; the second part carries the includes of
    the three subject fragments, which are each parents of their own parts.
  - `native/sm/src/sm_native.c` 20 + 2 (276/106), `native/melv/src/melv_native.c`
    9 + 3 (223/210/199), `native/mmg_gpu/src/renderer_gl.c` 21 + 2 (229/66) and
    `native/mellowllm/src/mellowllm_module.c` 8 + 2 (191/113).
- Every native `.c`/`.h`/`.inc` file is now at most 300 lines. The eight obsolete
  native ceilings are gone from `LINE_CEILINGS`, and
  `tests/language/test_source_structure.py` gained a fragment-manifest test: part
  numbering is contiguous, each parent includes exactly its parts in order, and
  parent and parts both stay at or below 300 lines. `test_native_vm_dispatch...`
  and `test_standalone_compiler...` now read the translation unit through its
  parts instead of the former monolith.
- Verified: the standalone CMake Release build of `mellow` succeeded and CTest
  passed 5/5; all four Python extensions rebuilt in place; `tests/native` passed
  91/91. `native/mmg_gpu` could not be configured on this machine (no pkg-config /
  SDL2), so its split rests on the byte-identical reconstruction rather than a
  compile.
- Split eight more over-long modules along their documented seams, each behind an
  imports-only facade that keeps the old import path and surface:
  - `src/mellowlang/web.py` (510) over `web_groups/`: records, lexing, value helpers,
    parsing, TSX emission, dev-app scaffold and dev server. 115 oracle checks, a
    64-step battery (47 results, 17 refusals) and complete group coverage.
  - `src/mellowlang/desktop_host.py` (471) over `desktop_host_groups/`: parsing, window
    files, Tk actions, runtime/launcher, portable bundle and status. 66 checks, 49 steps.
    `bundle.py` re-anchors `__file__` to the facade - the split's one authored line.
  - `src/mellowlang/mmg_runtime.py` (464) over `mmg_groups/`: parsing, render graph,
    spec entry points, status and the window loop. 57 checks, 31 steps, no exemptions.
  - `src/mellowlang/registry/server.py` (446) over `registry/server_groups/`: manifest
    helpers, `RegistryStore`, `Handler` and the launcher. 68 checks; the 79-step battery
    drives a real `ThreadingHTTPServer` on `127.0.0.1:0`, 16 refusals included.
  - `src/mellowlang/lint.py` (350) over `lint_groups/`: issues/scope chain, visitor and
    API. 69 checks, 138 steps, no refusals or exemptions.
  - `src/mellowlang/ast.py` (332) over `ast_nodes/`: containers, statements and
    expressions, the two node families never importing each other. 260 checks, full
    executable-line coverage of all three modules, and the facade still re-exports the
    `dataclass`/`field`/typing names the historical star-import surface handed out.
  - `src/mellowlang/vm/debugger.py` (366) over `debugger_groups/`: one peer mixin per
    subject, assembled by a `DebuggerMixin` whose body is only the four bases. 105 checks.
  - `src/mellowlang/vm/cbridge.py` (363) over `cbridge_groups/`: the native vocabulary
    and loader, the host adapter and the storage guards. 54 checks and a 105-step battery
    (71 results, 34 refusals). The capability reporters and both runners deliberately
    stay in the facade because callers and tests patch `_load_ext` there; the loader's
    `from ... import _mellowvm` is the split's one authored token, pinned by
    `test_cbridge_structure.py`.
- Each split carries its own `tests/language/test_<name>_structure.py` - member homes,
  module sizes, one-way layering, exported surface and no outside importers - because
  `test_source_structure.py` sits at its declared 1,100-line ceiling. The language,
  native-parity, workspace-boundary and quality gates pass; the only failure is the
  pre-existing `package_manager.py` ceiling owned by uncommitted work.
- Split `src/mellowlang/agents/control_plane.py` (536 lines) into
  `src/mellowlang/agents/control_plane_groups/`, behind a 38-line imports-only facade
  that keeps the `mellowlang.agents.control_plane` path `agents/__init__.py`, the CLI
  and the tests use. `state.py` owns the state-file path and its JSON read/write pair
  plus the timestamp/slug helpers, `transport.py` the remote test, URL builder and JSON
  HTTP call, `traffic.py` traffic-split normalisation and revision labelling,
  `metrics.py` metric coercion and autoscaling signals, and `alerts.py` alert-rule
  evaluation. `deploy.py` registers deployments and revisions, `inspection.py` lists
  deployments, status, revisions and health, `rollout.py` promotes, rebalances and rolls
  back, and `observability.py` records metrics and manages alert rules. Imports point
  only downwards - `state`/`transport` (0), `traffic`/`metrics` (1),
  `deploy`/`inspection`/`rollout`/`alerts` (2), `observability` (3) - and the facade
  re-exports exactly the 15 public names; the 18 helpers stay package-internal.
- Also proven against `HEAD`: all 33 declarations are byte-identical with equal code
  signatures. A 151-step battery - local registration, revision history, health,
  rollouts with and without a canary, traffic splits including the 0/0 and negative
  normalisations, rollbacks by default and explicitly, metrics history trimming,
  autoscaling in and out, every alert operator, malformed and non-dict state files, and
  a canned remote control plane that answers success, empty body, HTTP JSON error, HTTP
  text error, bad JSON and a network failure - runs against both the monolith and the
  split package in fresh temp trees and agrees step for step, 18 refusals included. The
  battery executes every executable line of all 9 modules; the single exemption is the
  `None` guard in `_upsert_local_deployment`, which `_ensure_revision` always fills
  first. `test_control_plane_structure.py` carries the contract - member homes, module
  sizes, one-way layering, the exported surface and its excluded helpers - in its own
  file because `test_source_structure.py` sits at its declared 1,100-line ceiling.
- Deleted the orphaned `src/mellowlang/core.py` (411 lines): nothing imported its
  `MellowLangEngine`, an early `frinds/core.py` leftover referenced only inside its own
  file, so it was removed rather than split.
- Split `src/mellowlang/agents/registry.py` (544 lines) into
  `src/mellowlang/agents/registry_groups/`, behind a 65-line imports-only facade that
  keeps the `mellowlang.agents.registry` path `agents/__init__.py` and the registry
  tests use. `layout.py` owns the on-disk constants and name normalisation,
  `integrity.py` the hashes, canonical JSON, manifest reader and signature pair,
  `auth.py` the registry URL and read/private tokens, `catalog.py` the manifest reader,
  local version listing and search, `archive.py` the reproducible archive and local
  publish, `graph.py` the dependency graph, `lock.py` `agent.lock`, `install.py`
  extraction and install-from-lock, and `remote.py` the only HTTP client. Imports point
  only downwards - `layout`/`integrity` (0), `auth`/`catalog` (1),
  `archive`/`graph`/`lock` (2), `install` (3), `remote` (4) - and the facade re-exports
  exactly the 31 public names; the 11 helpers stay package-internal rather than
  widening the old surface.
- Also proven against `HEAD`: all 42 declarations are byte-identical and keep their AST;
  every function keeps its code signature (with set constants normalised, since a
  `frozenset`'s `repr` follows hash order). A 92-step battery - sign/verify, reproducible
  archives with ignored files, publish twice, local and dir graphs, cycles, unsatisfied
  dependencies, locks with and without manifests, installs from archive and copy, unsafe
  and corrupt archives, frozen-lock drift in all three forms, auth through env and
  config, and a canned HTTP registry with cache reuse, a checksum mismatch, a private
  scope and a network failure - runs against both the monolith and the split package in
  fresh temp trees and agrees step for step, 18 refusals and 2 raises included. The
  battery executes every executable line of all 9 modules; the single exemption is the
  second archive-path guard in `install.py`, which a zip member with no `..` component
  cannot reach. `test_agent_registry_structure.py` carries the contract - member homes,
  module sizes, one-way layering, the exported surface and its excluded helpers - in its
  own file because `test_source_structure.py` sits at its declared 1,100-line ceiling.
- Split `src/mellowlang/compiler/ir_lowering.py` (597 lines) into
  `src/mellowlang/compiler/lowering/`, behind a 13-line imports-only facade that keeps
  the `mellowlang.compiler.ir_lowering` path `compiler.py` uses. `tables.py` holds the
  vocabulary (`STDLIB_CALLS` with 141 entries, `SYSCALL_ARGUMENTS` with 15), `errors.py`
  `UnsupportedLoweringError`, and `syscalls.py` the module-call resolver and the
  named-argument binder. `driver.py` owns the machine - `_LoopCtx`, the instruction
  list, the label and temp counters, the loop stack and `lower()` - as
  `LoweringDriverMixin`; `statements.py` and `expressions.py` hold one dispatch chain
  each (`_stmt`, `_expr`); `lowerer.py` is a class header assembling the three, and
  defines nothing else. Imports only point downwards - `tables`/`errors`/`driver` (0),
  `syscalls` (1), `statements`/`expressions` (2), `lowerer` (3) - and no module outside
  the facade may import the package. The unused `Optional` import was dropped rather
  than re-exported.
- Also proven against `HEAD`: the 10 functions and 2 classes are byte-identical with
  equal code signatures (masking `CO_METHOD`, which a module-level re-compile of a
  method cannot carry), both tables compare equal, and the assembled `IRLowerer` gets
  every method from its declared mixin. 39 hand-built ASTs - the error paths no
  maintained program reaches, from `TryStmt` and `foreach` unpacking to unknown
  operators, anonymous f-string parts and allowlist misses - and 120 real `.mellow`
  files (101 producing an `IRProgram`, 37 distinct opcodes) lower identically to the
  monolith, down to every instruction's opcode, argument, line and column. The battery
  executes every executable line of all 7 modules, needing no unreachable exemption,
  and stubbing each of the 55 runtime imports, or patching a provider such as
  `dataclasses.dataclass`, changes that battery; the other 9 are annotation-only because
  `from __future__ import annotations` keeps them unevaluated.
  `test_ir_lowering_structure.py` carries the contract - each member's home, the
  assembler's empty body and bases, each module at 300 lines or fewer, the one-way
  layering, the exported surface, and that no other module imports the package - in its
  own file because `test_source_structure.py` sits at its declared 1,100-line ceiling.
- Split `src/mellowlang/cli/commands/runtime.py` (661 lines) into
  `src/mellowlang/cli/commands/runtime_groups/`, behind a 12-line imports-only
  facade that keeps the import path `cli/main.py` already uses. `deps.py` holds the
  lazy `pkg_auto_fetch_for_run` alias, `standalone.py` the standalone-binary lookup
  and the guard that picks it, `run_config.py` `RunSettings` and
  `build_run_config`, `run.py` `_cmd_run`, `suite.py` the per-script runner,
  discovery and golden output, and `golden.py` record/replay/diff, the only module
  that calls back into `run`. Imports only point downwards - `deps` (0),
  `standalone`/`run_config`/`suite` (1), `run` (2), `golden` (3) - and no module
  outside the facade may import the package. The 180-line `RunConfig` assembly
  inside `_cmd_run` became the body of `build_run_config(s: RunSettings)`, opened by
  one `name = s.name` line per field and closed by `return cfg`, so the assembly
  text is byte-identical and the handler now calls it once with every field by
  keyword. `_project_root` was dropped rather than moved: nothing in `src/` or
  `tests/` referenced it.
- Also proven against `HEAD`: the 9 moved definitions are byte-identical with equal
  code signatures, and exactly one copied handler line differs - the lazy
  `from ...fast_compiler` import, which sits a level deeper
  (`from ....fast_compiler`). 97 differential cases agree on both sides (exit code,
  stdout, stderr, escaping error, and `repr` of every constructed config), covering
  34 distinct `RunConfig`s, 5 exit codes, 34 distinct outputs, 94 returned exit
  codes, 3 escaping errors and 79 runs that reached the VM. Statement coverage
  executed every line of all 7 modules; 4 lines are declared unreachable with
  executable proofs - the native guard refuses `json_out`, so its own json branch
  cannot run, and `FastRunner.run` swallows `SystemExit`, so the handler's `except`
  is dead - and stubbing each of the 28 runtime imports, or patching the provider of
  `dataclass`, changes that battery (4 more are annotation-only). Because
  `test_source_structure.py` sits at its declared 1,100-line ceiling,
  `tests/language/test_cli_runtime_structure.py` carries this unit's contract: each
  member's home, the prologue/field/keyword agreement, every module at 300 lines or
  fewer, the one-way layering, the exported surface, and that no other module
  imports the package.
- Split `src/mellowlang/fast_compiler.py` (662 lines) into `src/mellowlang/fastlang/`,
  one module per concern of the compile-to-Python fast path: `builtins.py` holds
  `_MELLOW_BUILTINS_SRC`, the Python prelude every transpiled program starts with,
  `names.py` the `_py_name` mangler, `writer.py` `WriterMixin` (`_w`, `_w_raw`,
  `_new_tmp`), `statements.py` `StatementMixin` (`_stmt`, `_skill_def`, `_import_stmt`),
  `expressions.py` `ExpressionMixin` (`_expr`, `_call_expr`), `transpiler.py` assembling
  the three mixins into `PyTranspiler` with only `__init__` and `transpile()`, and
  `runner.py` `FastRunner` - behind a 17-line imports-only facade that keeps the
  `mellowlang.fast_compiler` import path the CLI commands and tests already use. The
  monolith's methods already sat at class indentation, so each move is verbatim: the
  only text this split authors is a docstring, a future import, a mixin header and the
  import block per module, and `symtable` free-name analysis resolves every name a
  module reads from outside itself instead of a hand-written scope walk. Imports point
  only at a lower layer - leaves, then the two emitters, then the assembled class, then
  the runner - so an emitter cannot reach a peer, and only the facade imports `fastlang`.
- Also proven against `HEAD`: all 4 module-level members and all 10 methods of the two
  classes are the monolith's own code objects (same instruction stream, names, consts,
  docstrings and signatures), `PyTranspiler` assembles
  `WriterMixin/StatementMixin/ExpressionMixin`, and the instance state matches. 98 real
  `.mellow` programs transpile to byte-identical Python (78 produced source, 20 raised
  the same `ParseError`), 54 runnable ones produce identical output, and 86 hand-built
  AST nodes - fed straight to `_stmt`/`_expr`, since the chains hold branches no
  maintained program reaches - render identically including the writer's counters. The
  facade keeps all 5 caller-visible names; the 58 that left are the monolith's own
  import bindings and no file under `src/` or `tests/` imports any of them from
  `fast_compiler`. Statement coverage executed all 320 statement lines of the 7 modules
  (one `except Exception: pass` around a `sys.stdout` restore is declared unreachable,
  docstring statements cannot be traced), and stubbing any of the 49 runtime imports in
  the module that drew it changes that battery; 2 are annotation-only (`Expr`, `Stmt`)
  and 3 are consumed once by a class header (`*Mixin`), which the MRO check covers.
  `test_fast_compiler_is_split_by_concern()` now locks the module set, each member's and
  method's home, the mixin assembly and driver shape, the one-way layering, the exported
  surface, and that no other module imports `fastlang`; that gate file is now declared
  in `LINE_CEILINGS` at 1,100, because each split adds its tables there and the next
  overflow moves the split contracts to their own module rather than raising it again.
- Split `src/mellowlang/standalone_image.py` (668 lines) into
  `src/mellowlang/mvi/`, one module per concern of the `.mvi` file: `ops.py` holds
  the three lookup tables, `format.py` the header, the four entry records and
  `to_bytes`, `binary.py` the project-root anchor and the standalone-executable
  paths, `consts.py` the constant-pool and span helpers, `state.py` the `Lowering`
  accumulators with `slot_for`/`enter_scope`, `scopes.py` the `func_table` rebuild
  and the per-function slot scan, `emit.py` the opcode chain, `entries.py` the
  function entries, core-module seed and the address/jump/module fix-ups,
  `lowering.py` the driver, and `compile.py` the compile-source, compile-file and
  run entry points - behind a 23-line imports-only facade that keeps the
  `mellowlang.standalone_image` import path. The 391-line
  `lower_compiled_to_standalone_image` became that driver plus nine named steps,
  with every enclosing local the blocks shared turned into a `Lowering` field, so
  the cut is a rename and not a rewrite. Imports point only at a lower module in
  that order, and only the facade reaches into the package.
- Also proven against `HEAD`: the 19 module-level members are identical to the
  monolith (instruction stream, names, consts, dataclass fields and values) with
  exactly two declared edits - `_project_root` re-anchored from `parents[2]` to
  `parents[3]`, and `compile_source_to_standalone_image`'s lazy `from .compiler`
  deepened to `from ..compiler`; the 391 lines are accounted for, every non-blank
  line claimed by exactly one emitted block, and each rewritten body's AST is
  equal to the original's after the same rename. 121 differential cases produce
  byte-for-byte identical images or the same error type and message (106
  lowerings, 58 of them from real `.mellow` source, plus the compile/run surface
  and the byte writer), and those images are 61 distinct files from 135 to 9,051
  bytes. Statement coverage executed 336 of the 337 moved statement lines, the one
  gap being unreachable in `HEAD` too, and stubbing any of the 26 runtime imports
  drawn between the modules changes that battery; the other 6 are annotation-only
  because `from __future__ import annotations` keeps them unevaluated.
  `test_standalone_image_format_is_split_by_concern()` now locks each member's and
  step's home, the 19 `Lowering` fields, the one-way layering, the exported surface
  against the package, and that no other module imports `mvi`; the
  `compiler.bytecode` absence check now spans the package rather than the facade.
- Split `src/mellowlang/cli/commands/agents.py` (1,137 lines) into
  `cli/commands/agent_groups/`: `deps.py` keeps the 81 lazy `_lazy_attr` aliases,
  `support.py` the helpers shared across groups, and one module per subject of
  `mellow agent ...` - `runtime.py`, `lifecycle.py`, `inspection.py`, `serve.py`,
  `control_plane.py`, `automation.py` - behind a 52-line imports-only facade. A
  group imports `deps` and `support`, never a sibling group.
- Proven against `HEAD`, not reviewed: 43 definitions moved verbatim, the same
  124-name surface with equal signatures, 127 command invocations with identical
  scrubbed output, and stubbing each of the 107 borrowed bindings changes that
  battery. `LINE_CEILINGS` lost the `agents.py` entry in the same commit, and
  `test_cli_agent_commands_are_split_by_group()` now checks every handler's
  subject module plus that each lazy alias still names an export its target
  package provides.
- Split `src/mellowlang/agents/scheduler.py` (789 lines) into
  `src/mellowlang/agents/scheduling/`: `paths.py` owns `SCHEDULER_HOME`, the
  state-file paths and the time and JSON primitives, `state.py` every paired
  `_load_*`/`_save_*` reader of those files, `cron.py` and `backoff.py` stay pure,
  and `jobs.py`, `webhooks.py`, `queue.py`, `drain.py`, `runner.py`, `http_api.py`
  hold one subject each - behind a 93-line imports-only facade. Imports may only
  point at a lower layer, so no subject can reach into the driver that calls it.
- Also proven against `HEAD`: the 66 functions are byte-identical to the monolith
  (code, names, consts, line spans, source text, signature) with only `__module__`
  and each def's own line changed, the facade still hands out all 67 names the
  monolith owned, 156 scheduler calls match on both sides with the 21 files left in
  the state dir identical byte for byte, 64 of the 66 defs are named by a case and
  the last two reached through one that is, and stubbing each of the 57 sibling
  imports changes that battery. Proving it needed a frozen clock per module and a
  stub `ThreadingHTTPServer` that captures the nested handler and pins
  `date_time_string()`, because the HTTP surface otherwise reads the real wall
  clock. `test_agents_scheduler_is_split_by_subject()` now locks each function's
  home, the whole re-exported surface against `agents/__init__.py` and the tests,
  and the one-way layering.

### Removed
- `src/mellowlang/fast_vm.py` (847 lines, the v1.4.9 compile-to-Python engine).
  Nothing in the repository imported it - no source, test, script, doc, or
  dynamic import string referenced `FastVM` or `mellowlang.fast_vm` - and its
  `FastVM.run()` could not have worked: it catches `_MellowStop`, a class that
  only exists in the source string the generator emits, so a program using
  `stop` raised `NameError` in the host. No other module changed, so the engines
  the project does ship are untouched.

## 2.9.9 - 2026-11-03

### Structure
- Split `src/mellowlang/host/runtime.py` (1,470 lines) into `host/base.py`,
  fourteen `host/families/<name>.py` registration modules, and a 66-line
  assembler that keeps the original registration order. `families/support.py`
  now holds the argument-shape predicates that were duplicated inline.
- Split `native/standalone/src/mellowc.c` (1,210 lines) so the while-loop shape
  recognizers and their fused emitters live in `mellowc_fastloops.inc`, included
  by that one translation unit; CMake is unchanged.
- Both splits are verbatim and proven by before/after equivalence: identical
  204-syscall registry (names, order, costs, bounds) and 7,020 differential host
  calls per side with identical results and errors.

### Gates
- `tests/language/test_source_structure.py` carries `LINE_CEILINGS`: any file
  over 1,000 lines must be declared, and a declared file may not exceed its
  ceiling. Ceilings only move down.
- Added structure tests for the host family seam and the compiler fragment seam.
- The workspace boundary gate now treats `native/standalone/**/*.inc` as C-only
  surface.
- `docs/PROJECT_STRUCTURE.md` documents module boundaries; the project skill
  records the split seams and the rule that `native` requires an explicit
  `cmake --build` before CTest.

### Measured
- Reran the cross-language comparison on optimizer-proof workloads and wrote
  `benchmarks/native_vs_zig/RESULTS_2026-11-02_CROSS-LANGUAGE-HONEST.md`:
  45.9 ns/iter for Mellow against 2.8 for gcc `-O3` on a serialized chain, plus
  the startup floors and the shape cliff the previous table hid.
- Root-caused the native money/ledger throughput defect to the linear
  `heap_find()` scan and the absent GC trigger (553 microseconds per `money_add`
  at 3,000 live blocks against 56 ns on the Python Decimal path).

## 2.9.8 - 2026-11-02

### Native Runtime Services
- Storage, save, fs, and file APIs now lower to `std.*` syscalls and run in C on
  the CPython extension and the standalone executable, so the save-path sandbox
  applies to native programs too.
- Ledger, money, server, and the SM CLI share the native syscall id table.
- The Python VM re-enters its legacy builtins from the syscall instruction on a
  VM-private bytecode copy, keeping the shared compile cache intact.

### Parity Coverage
- Added `tests/fixtures/storage_core.mellow` and the ledger core fixture as the
  shared native/Python parity source.
- Added `examples/native_server.mellow` as the maintained native HTTP example.

### Workspace
- The boundary gate rejects root build artifacts and undocumented `native/`
  surfaces, and generated agent-package output is now ignored.

## 2.9.4 - 2026-06-21

### Runtime Structure
- Split CLI commands, package services, and Python VM debugger/storage into
  focused modules with architecture guard tests.

### ARM64 Portability
- Add standalone C runtime platform metadata and `--runtime-info`.
- Add ARM64 CMake detection and a cross-build/QEMU CI gate.
- Report `generic-c` until optimized architecture kernels exist.

## 2.9.3 - 2026-06-18

### Stability and Documentation
- Add `spec/mellow-2.9.3-stability.json` and `scripts/test-v293-stability.ps1`.
- Extend `mellow release-gate` to run `tests/core`, `tests/language`, and registry smoke tests.
- Add `docs/CORE_DOCS.md`, `docs/LEGACY_BOUNDARIES.md`, and `docs/experimental/README.md`.
- Move agents, MMG, playground, desktop, and hosted-ecosystem docs under `docs/experimental/`.
- Add `tests/language/test_v293_release_contract.py`.

### mellow-sdk
- Add `mellow-sdk` starter package with Python OpenAI SDK-shaped API.
- Add `src/mellowlang/sdk_core.py` host bridge and optional `sdk` Python extra.
- Add `docs/MELLOW_SDK.md`.

## 2.9.2 - 2026-06-16

### Security and Performance Gates
- Add `mellow bench`, `mellow security audit`, and `mellow release-gate`.
- Add release-gate checks for benchmark smoke tests, sandbox enforcement, and official package integrity.
- Make AI agent tool policy default-deny while preserving explicit `--tool` allow behavior.
- Add the Mellow AI security and performance policy document.

### Native Runtime
- Add native LLM tensor batch dispatch plumbing and Python fallback batching.
- Block native storage path traversal before entering the C VM and align native storage source with sandboxed storage paths.

## 2.9.1 - 2026-06-14

### Core LLM
- Add the official `core-llm` package with dataset, training, evaluation,
  generation, completion, chat, checkpoint, backend, and device-planning APIs.
- Add the Mellow-owned native tensor backend foundation with matmul, softmax,
  GELU, and layer-normalization kernels plus a Python reference fallback.
- Add x64 and ARM64 selection to the Windows native build helper.

### Performance
- Add a bounded in-process compiler cache for repeated source compilation.
- Add a fast CLI version path, reducing measured cold version startup from
  roughly 216 ms to roughly 64 ms on the development machine.
- Add batched tensor host calls and separate cold/warm compile benchmarks.

### Native-First Default
- Make the native C VM the default engine for `RunConfig()` and `mellow run`.
- Keep Python fallback enabled for unavailable native builds and runtime features
  without native parity, including debugger, events, and record/replay.
- Preserve `--engine=auto` as a compatibility mode and `--engine=py` as an
  explicit Python override.

## 2.8.0 - 2026-06-13

### Ledger Core
- Add immutable double-entry ledger primitives through `std.ledger`.
- Require every transaction to contain at least two postings whose Decimal amounts sum to zero.
- Add deterministic SHA-256 hash chaining, duplicate transaction protection, balance queries, entry snapshots, and tamper verification.
- Keep ledger creation and posting free of implicit timestamps so replayed inputs produce identical hashes.
- Add strict Python/native parity through the per-run native host bridge.

### Boundaries
- Ledger Core is an in-memory business-rule primitive, not a bank-grade database or payment processor.
- Persistence, authentication, authorization, signatures, external audit storage, and regulatory compliance remain host-application responsibilities.

## 2.7.1 - 2026-06-13

### Native Data Acceleration
- Implement `std.data.where`, `std.data.project`, and `std.data.sum` directly in the C VM.
- Preserve Python VM behavior for comparison operators, `contains`, missing fields, mixed integer/float sums, and non-map rows.
- Align native `None` output with the Python VM while extending strict output parity coverage.
- Add native transform edge-case parity coverage with Python fallback disabled.
- Add `benchmarks/native_data_transform_benchmark.py` for repeatable Python/C engine comparisons.
- Improve the representative where+project+sum workload from about 1.33x native speedup before this patch to about 3.2-4.1x, reaching roughly 8.3-10.8 million rows/second on the development machine.

### Boundaries
- JSONL/CSV parsing, stream handles, SQLite, sandbox path checks, deadlines, and cleanup remain managed by the host bridge.

## 2.7.0 - 2026-06-13

### Native Stdlib Parity
- Add a per-run native host bridge so the C VM can call stateful and optional stdlib services without falling back to the Python VM.
- Add strict native parity for Decimal-backed `std.money`.
- Add strict native parity for bounded JSONL/CSV streams and parameterized SQLite in `std.data`.
- Preserve data batch, record, stream, query, write, path, and time limits in native execution.
- Close native data streams and SQLite handles at the end of every run.
- Enforce storage denial inside the C VM for the finance sandbox profile.
- Stop forcing finance and data sandbox profiles to the Python VM.
- Add native money, JSONL, and SQLite lifecycle tests with fallback disabled.

### Deferred
- Native debugger, event dispatch, and deterministic record/replay parity.
- Native implementations for external database adapters and distributed data execution.

## 2.6.0 - 2026-06-13

### Data Processing Core
- Add bounded streaming readers for JSONL and CSV.
- Add batch projection, filtering, field summation, stream inspection, cancellation, and close operations.
- Add parameterized SQLite query/execute APIs with row limits and read-only query enforcement.
- Add persistent SQLite handles, including in-memory databases for transactional rule workflows.
- Add `--sandbox=data` and CLI controls for batch size, record size, open streams, query rows, and explicit data-write permission.
- Route data-core programs through the Python VM until native data parity is implemented.
- Add fixtures, core tests, an example program, and a 10K/100K/1M-capable benchmark.

### Safety
- Batch size and query results are bounded to provide backpressure.
- Runtime time limits are checked during stream reads and database operations.
- SQL values are bound through placeholders rather than string interpolation.

### Deferred
- Native C VM parity for `std.data`.
- External PostgreSQL/ClickHouse adapters.
- Parallel workers and distributed execution.

## 2.5.0 - 2026-06-13

### Production Scripting Core
- Add Decimal-backed `std.money` helpers for exact money-style rules.
- Add top-level money aliases such as `money(...)`, `money_add(...)`, and `money_format(...)`.
- Add `--sandbox=finance` for stricter rule-script execution: no ask/wait/storage/save/network and Python VM routing until native sandbox parity is complete.
- Teach the IR compiler path to lower money stdlib calls without treating them as user skills.
- Add core tests for money precision and finance sandbox enforcement.

### Deferred
- Native C VM parity for `std.money`.
- A full language-level `decimal` literal/type syntax.
- Audit-log and immutable ledger primitives.

## 2.4.0 - 2026-06-13

### Native Core Parity
- Add `tests/native` as the strict Python VM vs native C VM parity gate for the stable language core.
- Fix the Python-to-C VM bridge so current native extensions can run without accidental `host=` keyword failures.
- Add native C support for compiled `range(...)` calls used by stable `for` loops.
- Report native parity as `stable-core` while keeping debugger, event, and record/replay fallback status explicit.
- Build the native extension in CI before running native parity tests.

### Stable
- Bump package and runtime version to `2.4.0`.
- Keep `frameworks.mellow_ui` in the release verification set.

### Deferred
- Native debugger pause/inspect parity.
- Native event handler execution parity.
- Native record/replay parity.

## 2.3.5 - 2026-06-13

### Release Polish
- Treat `tests/core` as the stable release gate.
- Limit GitHub Actions to stable core tests while legacy and experimental suites are being triaged.
- Add stable-core documentation and a release checklist.
- Add a Windows native build helper script for the optional C extension.
- Make `frameworks.mellow_ui` installable and runnable as a Python framework package.
- Add JSON rendering support for Mellow UI framework previews/tools.

### Deferred
- Full legacy and experimental test suite cleanup.
- Broader native VM parity beyond core execution.
- Packaging binary artifacts for release downloads.

## 2.3.4 - 2026-06-04

### Stable
- Added `tests/core` as the stable language gate.
- Improved `mellow doctor` output and optional feature reporting.
- Split optional dependencies out of the default install.
- Fixed core language regressions around functions, `range(...)`, and indexed values.
- Fixed Windows native VM build issues in source.

### Experimental
- Native VM can run core examples through `--engine=c`, but the Python VM remains needed for record/replay, event handlers, and debugger parity.
- Agent, MMG, desktop, registry, and full legacy test surfaces are not release gates yet.
