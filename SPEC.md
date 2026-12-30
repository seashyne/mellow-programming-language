# Mellow Programming Language Specification

This is the top-level specification entry point for Mellow.

## Current Normative Baseline

The current normative language contract is the Mellow v3.0.0 Language Stability
Release:

- Language line: `3.0`
- Profile: `core`
- Normative document: `docs/LANGUAGE_SPEC_3_0.md`
- Machine-readable manifest: `spec/mellow-3.0-stability.json`
- Stability plan: `docs/V3_STABILITY_PLAN.md`
- Runtime parity matrix: `docs/RUNTIME_PARITY_3_0.md`
- Release manifest: `spec/mellow-3.0.0-stability.json`

When user-facing guides and the normative specification disagree, the
normative specification wins.

### Frozen 2.9 Baseline

The frozen v2.9 core baseline is retained for historical conformance:

- Language line: `2.9`
- Profile: `core`
- Normative document: `docs/LANGUAGE_SPEC_2_9.md`
- Machine-readable manifest: `spec/mellow-2.9-core.json`
- Conformance fixture: `tests/fixtures/full_native_core.mellow`

## v3 Stability Track

Mellow v3.0.0 is released as the first Language Stability Release. Its purpose
is not to add as many features as possible; it is to make the language
credible, testable, and safe to build on.

The v3 track is governed by:

- `docs/V3_STABILITY_PLAN.md`
- `docs/LANGUAGE_SPEC_3_0.md`
- `docs/RUNTIME_PARITY_3_0.md`
- `spec/mellow-3.0-stability.json`
- `tests/native/`
- `docs/COMPILER_V3.md`

## Compatibility Rules

- Patch releases must not change the meaning of valid Core Profile programs.
- Minor releases may add syntax only when the spec, manifest, tests, and docs
  are updated together.
- Major releases may remove or change previously stable syntax, but must
  document migration steps.
- Experimental and host-specific features must be labeled as such.
- A feature is not stable until it has a spec entry and an automated test.

## Implementation Targets

Mellow ships one runtime; the language contract is shared:

- Native C runtime (`bin/mellow`): the only implementation. The Python VM was
  removed in 3.1.0.
- Host modules: capability-gated standard and integration APIs.
- Package ecosystem: versioned packages with registry, lockfile, checksum, and
  install/update workflows.

## Release Gate

The release gate is:

```bash
python3 -m pytest -q tests/native
```

The suite drives the compiled binary, so build it first
(`scripts/build-native.sh --out bin/mellow`). `tests/e2e` is extended coverage,
not part of the gate.

## Current Release 3.11.0

- Release manifest: `spec/mellow-3.11.0-stability.json`
- Previous stability manifest: `spec/mellow-3.10.0-stability.json`
- Canonical Syntax Guide: `docs/CANONICAL_SYNTAX.md` (Clean `end` Edition: `let`, `const`, `function`, shorthand `fn`)
- AI Compact Mode Guide: `docs/AI_SYNTAX.md` (`@mai1` / `.mai` lossless dual syntax)
- Alias Reference Guide: `docs/ALIASES.md`
- Runtime Security, Exact Decimal Money & Streaming Hardening (v3.11.0): `--allow-ffi` default-deny FFI, portable 128-bit exact decimal money, 16 KiB streaming JSONL/CSV, SQLite mutating `PRAGMA` guard, overflow-checked ledger, and HTTP server/network hardening
- Core docs index: `docs/CORE_DOCS.md`
- Experimental docs index: `docs/experimental/README.md`

## Historical Patch Release 2.9.4

- Manifest: `spec/mellow-2.9.4-stability.json`
- Canonical runtime modules: `compiler/compiler.py`, `compiler/ir_lowering.py`,
  `compiler/bytecode_backend.py`, `host/runtime.py`, and `vm/python_vm.py`