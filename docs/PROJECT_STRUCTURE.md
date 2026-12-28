# Mellow Project Map

Mellow is one C program plus its spec, packages and tests. There is no Python
runtime: `src/mellowlang/` and the pip package were removed in 3.1.0.

You do not need to understand every directory before working on Mellow. Pick the
area that matches the task and stay inside it.

## Start Here

| Task | Directory |
| --- | --- |
| Change the compiler (lexer, parser, codegen) | `native/standalone/src/mellowc*.c` |
| Change the bytecode VM or a built-in | `native/standalone/src/mellowrt_*.c` |
| Change the `mellow` CLI | `native/standalone/src/mellowrt_main*.inc` |
| Change the Cranelift JIT/AOT backend | `native/cranelift/` |
| Change the language contract | `spec/`, `SPEC.md` |
| Add built-in library behavior | `stdlib/` |
| Add or update tests | `tests/native/`, `tests/e2e/` |
| Measure performance | `benchmarks/` |
| Work on packages or frameworks | `starter_packages/`, `mellow_packages/`, `frameworks/` |
| Work on integrations | `sdk/`, `plugin_sdk/`, `vscode-extension/` |
| Build, install, or release | `scripts/`, `install.sh`, `.github/workflows/` |
| Learn the language or add examples | `docs/`, `examples/` |

## Directory Groups

### Language

- `native/standalone/` — the primary compiler, VM, self-updater, and CLI that produce `mellow`.
  - `src/mellowc.c`, `src/mellowc_lexer.c`, `src/mellowc_parser.c`,
    `src/mellowc_modules.c` are the front end; modular `.inc` units cover
    Lua+Python blocks (`mellowc_lua_blocks.inc`, `mellowc_lua_helpers.inc`),
    structs/enums (`mellowc_structs.inc`), pattern matching (`mellowc_match.inc`),
    chaining (`mellowc_chain.inc`), destructuring (`mellowc_destructure.inc`),
    comprehensions (`mellowc_comp.inc`), lambdas (`mellowc_lambda.inc`),
    loops/ranges (`mellowc_loops.inc`), assignments (`mellowc_assign.inc`),
    static type/const checks (`mellowc_typecheck.inc`), top-level globals &
    constant folding (`mellowc_globals.inc`), lexical closures
    (`mellowc_lambda.inc`), canonical v3.5.0 strict validation
    (`mellowc_canonical.inc`), auto-formatter (`mellow_fmt.inc`,
    `mellow_fmt_helpers.inc`), AI Compact Mode codec (`mellow_ai_encode.inc`,
    `mellow_ai_decode.inc`), Rust-style caret diagnostics
    (`mellowc_diag.inc`), ergonomic `list`/`str` method syntax
    (`mellowc_methods.inc`), JSON diagnostics (`mellow_check_json.inc`),
    native stdio LSP (`mellow_lsp.inc`), and built-in test runner
    (`mellow_test.inc`).
  - `src/mellow_update.c` + `src/mellow_update_{cli,net,install,sha}.inc`
    implement the built-in self-updater (`mellow update`).
  - `src/mellowrt_core*.c` and `src/mellowrt_core_part*.inc` hold the bytecode
    loop, exception handler stack, bitwise ops, and value semantics.
  - `src/mellowrt_syscalls*.c` plus `mellowrt_std*.inc` (including
    `mellowrt_std_contains.inc`, `mellowrt_std_raise.inc`,
    `mellowrt_std_str_slice.inc`) and `mellowrt_*_part*.inc` hold the built-ins.
  - `include/mellowrt.h` is the opcode and syscall contract; a new opcode needs
    an entry there, a handler in `mellowrt_core_part3.inc`, and lowering in
    both the compiler and `native/cranelift/`.
- `native/cranelift/` — Rust Cranelift (`0.138`) native machine-code backend
  (`--jit`, `mellow build`): `ffi.rs`, `types.rs`, `decode.rs`, `infer.rs`, and
  `codegen/{mod,runtime,ops,lists,syscalls,fast_math,tco}.rs`.
- `native/sm/`, `native/melv/`, `native/mmg_gpu/`, `native/mellowllm/` — asset
  codec and optional accelerator libraries.
- `spec/` — machine-readable syntax locks and conformance material.
- `stdlib/` — built-in standard-library modules.

### Quality

- `tests/native/` — pytest modules that drive the compiled binary. Cases that
  used to compare against the Python engine now compare against recorded output
  in `tests/native/golden/` (see `tests/native/_golden.py`).
- `tests/e2e/` — four tiers of black-box CLI tests; they run with Python and
  compilers stripped from `PATH`.
- `tests/fixtures/` — `.mellow` programs and their `.expected` output.
- `benchmarks/` — benchmark programs, runners and reports.

### Distribution

- `scripts/build-native.sh` — build with one `cc` call (no CMake).
- `install.sh` — install `mellow` into `<prefix>/bin`.
- `scripts/package-native-release.sh` — stage the release archive.
- `.github/workflows/tests.yml` — plain-cc build, CMake x64/arm64, ASan/UBSan.
- `.github/workflows/release.yml` — cross-platform release archives.

## Removed in 3.1.0

`src/mellowlang/` (the Python compiler/VM, CLI, LSP, debugger, replay, agents,
playground, marketplace, control plane, metrics/queues, and video/GPU bridges)
was deleted, along with `main.py`, `setup.py`, the PyInstaller packaging and the
Python-only test suites. `git log --all -- src/mellowlang` still has the history
if a piece needs to be ported.

Two documents that only described the removed Python extension were deleted with
it: `docs/C_HYBRID.md` (the optional C-accelerated VM and its fallback) and
`docs/NATIVE_VM.md` (`mellow native status|build`). The four
`docs/experimental/PLAYGROUND_*.md` pages went with the playground server.
