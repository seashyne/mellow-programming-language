# Stable Core

This document defines the stable implementation surface for Mellow Programming Language releases.
The normative grammar and semantics for the 2.9 release line are frozen in
[`LANGUAGE_SPEC_2_9.md`](LANGUAGE_SPEC_2_9.md).
The top-level specification entry point is [`../SPEC.md`](../SPEC.md), and the
v3 stability track is defined in [`V3_STABILITY_PLAN.md`](V3_STABILITY_PLAN.md).

Core documentation index: [`CORE_DOCS.md`](CORE_DOCS.md)

Experimental surfaces are indexed separately in
[`experimental/README.md`](experimental/README.md).

`tests/core` plus `tests/language` are the language release gate. Starting in
v2.4.0, `tests/native` is also required for releases that claim native C parity
for the stable core.

## Stable Language Features (Canonical v3.5.0 — Clean `end` Edition)

Every construct follows one copy-paste-safe style documented in [`CANONICAL_SYNTAX.md`](CANONICAL_SYNTAX.md) and enforced by `mellow check --strict` (legacy aliases remain runnable via `mellow run`):

- `let` (mutable) and `const` (compile-time immutable) — optional type hints (`: int`, `: float`, `: str`, `: bool`, structs)
- `function` functions (`export function` for C ABI), sanctioned shorthand `fn`, and `fn(x): ...` inline lambdas
- AI Compact Mode (`@mai1` / `.mai`) lossless dual syntax via `mellow fmt --to-ai` / `--to-human` (see [`AI_SYNTAX.md`](AI_SYNTAX.md))
- Clean `end` blocks everywhere (no `:`, no `then`, no `do`) and `#` comments
- `if` / `elif` / `else`, `match` / `case`, `while`, `for i in 0..n` / `0..=n`, `for x in xs`, `break`, `continue` ... `end`
- `struct` and `enum`
- `try` / `catch` / `finally` / `raise`
- `none`, `true`, `false`, `!=`, `and`, `or`, `not`, `in`, `not in`
- Bitwise ops (`&`, `|`, `^`, `~`, `<<`, `>>`), ternary (`a if cond else b`), list comprehensions, string slicing, parallel assign/swap, and method/field chaining
- `print(...)`, `xs.push(val)` / `xs.len()` / `s.trim().upper()`, `list.push(xs, val)`, and built-in math/string/list/map/json/money/data/ledger helpers
- `mellow-sdk` OpenAI-compatible provider package (extended host; see `MELLOW_SDK.md`)

## Stable CLI

- `mellow --version`
- `mellow run [--jit|--jit-strict] <file>`
- `mellow jit <file>`
- `mellow check [--strict|--json] <file>`
- `mellow fmt [--write|-w|--check] [--to-ai|--to-human] <file>`
- `mellow test [--json] [path...]`
- `mellow lsp`
- `mellow build [--aot-strict|--vm] <file> -o <out>`
- `mellow export <file>`
- `mellow update [--check|--version <ver>|--rollback]`
- `mellow pkg <init|install|list|search|info|update|remove|publish|login|whoami>`
- `mellow sm <pack|inspect|unpack>`
- `mellow server serve <file>`
- `mellow doctor`
- `mellow --runtime-info`

`bin/mellow` is the only engine; there is no Python fallback in 3.1.0.

## Optional But Supported

These features are allowed to be missing from a default install and should be reported by `mellow doctor`:

- `net`: websocket/network helpers; HTTPS registry access needs libcurl on POSIX
- `cranelift`: native JIT/AOT machine-code backend (built via `scripts/build-cranelift-linux.sh` on Linux or `-DMELLOW_ENABLE_CRANELIFT=ON` in CMake)
- `video`: MELV2 native container pack/inspect/validate/extract; common-video
  encode/decode remains an optional bridge
- `frameworks.mellow_ui`: Python UI framework with an in-memory renderer (tests only)

## Experimental And Extended

These surfaces may be present in the repository but must not block a stable
release unless they are explicitly added to a release gate:

- extended regression suite (`tests/test_v*` outside the 2.9.4 smoke list)
- agent runtime and hosted platform → [`experimental/README.md`](experimental/README.md)
- MMG and video runtime → [`experimental/README.md`](experimental/README.md)
- desktop runtimes → [`experimental/README.md`](experimental/README.md)

## Release Rule

A release is considered stable when:

```bash
scripts/build-native.sh --out bin/mellow
python3 -m pytest -q tests/native
```

That covers:

- CLI surface, stdlib, packages, and the golden language expectations
- `tests/fixtures/full_native_core.mellow`, which must produce the frozen
  conformance output

Additional requirements:

- `mellow doctor` reports the build as usable
- the version string in `native/standalone/src/mellowrt_main_part1.inc` matches
  `README.md`
- `CHANGELOG.md` has an entry for the release

For the v3 stability track, see [`V3_STABILITY_PLAN.md`](V3_STABILITY_PLAN.md).
