# Mellow v3.0.0 Stability Plan

Status: released

Goal: make Mellow a credible language platform by freezing the stable surface,
removing ambiguity from docs, and requiring tests for every stable behavior.

## Definition Of Done

Mellow v3.0.0 is ready when these gates are green:

- `SPEC.md` points to the current normative language contract.
- `docs/LANGUAGE_SPEC_2_9.md` remains the frozen 2.9 baseline for historical
  conformance.
- `docs/LANGUAGE_SPEC_3_0.md` defines the normative v3 classification model.
- `docs/RUNTIME_PARITY_3_0.md` records the parity work done while two engines
  existed; since 3.1.0 the native runtime is the only implementation.
- `spec/mellow-3.0-stability.json` lists the v3 gate and release criteria.
- `tests/native` passes.
- package/registry smoke tests pass.
- every remaining gap is documented as `unsupported` with a precise parity
  matrix.
- `mellow doctor` reports actionable status.
- README, docs, and `pyproject.toml` agree on the released version.

## Known Language Gaps To Close

- Additional loop forms beyond `while` and `for ... in range(...)` need a single
  normative iteration rule in `LANGUAGE_SPEC_3_0.md` and parity tests before
  promotion. The 2.9.x native runtime now implements `range(start, stop, step)`
  (including a negative step), list/string iteration, `**`, escapes, and tab
  indentation; the rule is written in `LANGUAGE_SPEC_3_0.md` and pinned by
  `tests/native/test_native_loops_standalone.py`. The 2.9 spec stays frozen, so
  these forms remain v3 candidates until that spec is promoted.
- Native C behavior must not silently diverge from Python VM behavior for stable
  core programs.

## Workstreams

### 1. Language Specification

- Keep `SPEC.md` as the top-level contract.
- Keep machine-readable manifests under `spec/`.
- Treat user guides as secondary to the normative spec.
- Require a test for every syntax or semantic rule marked stable.

### 2. Runtime

- `bin/mellow` (native C) is the only runtime; the Python VM was removed in 3.1.0.
- Any feature that the native runtime does not implement must be documented as
  `unsupported` rather than silently degraded.
- Stable-core programs must match the recorded golden outputs under
  `tests/native/golden/`.

### 3. Tests

- `tests/native`: the release gate — CLI surface, stdlib, packages, and golden
  language behaviour, all driven against the compiled binary.
- Extended regression tests may remain, but must not define the v3 release contract unless
  they are migrated into the gate above.
- The `tests/e2e` suite is an extended regression, not a v3 gate. Its PE-execution,
  Windows-DLL FFI, and ctypes host tiers build and run Windows images, so they are
  skipped on POSIX via `requires_windows()`; POSIX FFI coverage lives in
  `tests/native/test_native_ffi_posix.py`.
- Golden expectations are recorded with `MELLOW_RECORD_GOLDEN=1` and read back as
  plain files; there is no second engine to compare against at test time.

### 4. Tooling

- CLI commands must have help text and stable exit codes.
- `mellow check` must be safe for CI.
- LSP diagnostics, hover, completion, and formatting should be tracked as
  tooling maturity items.

### 5. Ecosystem

- Package commands must support search, info, install, add, update, publish,
  lockfiles, and checksums.
- Official starter packages must compile and publish cleanly.
- Registry behavior must be documented and covered by smoke tests.

### 6. Interop

- Interop is stable only through explicit allowlists.
- External runtimes communicate with Mellow through JSON stdin/stdout.
- Direct shell execution is not part of the stable contract.

### 7. Real Demos

The repository keeps small v3-oriented demos under `examples/`:

- `v3_cli_automation.mellow`
- `v3_package_core_usage.mellow`
- `v3_finance_ledger.mellow`
- `v3_interop_node.mellow`
- `v3_game_script.mellow`

## Release Rule

No syntax, runtime, package, or CLI feature should be advertised as stable until
it appears in all three places:

1. specification or stability plan,
2. automated test,
3. user-facing documentation.
