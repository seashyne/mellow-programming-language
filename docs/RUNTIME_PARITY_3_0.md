# Mellow Runtime Parity Matrix 3.0

Status: released

> The `Python VM` column records the engine that was removed in 3.1.0. The table
> is kept as the 3.0 parity record; `bin/mellow` is now the only runtime, and
> rows marked `fallback` are no longer reachable.

Native C has complete parity for the frozen Mellow 2.9 Core Profile. This does
not promote host or tooling surfaces to Core and does not imply debugger,
record/replay, or event parity.

Legend:

- `pass`: expected to work in the runtime.
- `fallback`: routed through the Python VM (removed in 3.1.0).
- `partial`: implemented but not complete enough to claim stable parity.
- `unsupported`: not available in that runtime.

| Surface | Python VM | Native C VM | v3 Status | Notes |
| --- | --- | --- | --- | --- |
| Core arithmetic | pass | pass | core | Covered by `tests/core` and native parity tests. |
| Variables and assignment | pass | pass | core | Stable core behavior. |
| `def` and calls | pass | pass | core | Native parity must stay covered. |
| `if` / `else` | pass | pass | core | Stable core behavior. |
| `while` | pass | pass | core | Stable core behavior. |
| `for ... in range(...)` | pass | pass | core | Stable core behavior. |
| Lists and maps | pass | pass | core | Literal/indexing parity required. |
| Strings | pass | pass | core | UTF-8 source is required. |
| Undefined-name diagnostics | pass | pass | core | Both runtimes raise a runtime error. |
| Invalid indexing diagnostics | pass | pass | core | Missing keys, invalid targets, and out-of-range indexes raise. |
| Source locations in runtime diagnostics | pass | pass | core | Native errors carry instruction spans and render `file:line:column`. |
| Money core | pass | pass | core-host | Decimal semantics are host-backed. |
| Data processing | pass | pass | core-host | Bounded data helpers are stable when enabled. |
| Ledger core | pass | pass | core | Hash-chain behavior is deterministic; the standalone runtime computes entry hashes in C and is tested against `mellowlang.ledger_core`. |
| Package imports | pass | fallback | extended | Runtime resolution is still host/tooling assisted. |
| `interop` module | pass | fallback | extended | External process execution stays host-backed and allowlisted. |
| `ffi` module | unsupported | pass | extended | Native-only dynamic C ABI loading (`ffi.load`/`ffi.bind`/`ffi.call`). Windows PE coverage runs in the Windows-gated `tests/native` FFI suites; POSIX coverage builds `.so` fixtures in `tests/native/test_native_ffi_posix.py`. |
| Network helpers | pass | partial | extended | `net_http_get` / `net_http_post`, `ws://`, and Windows `wss://` run natively with the same allowlists, bearer token, JSON-object rule, and byte quota; POSIX `wss://` still routes through the Python VM. |
| Secure save | pass | pass | extended | The standalone runtime writes and reads the same `MSAV` envelope in C (syscalls 390-397); only server-signed commits still need the Python signing service. |
| LSP | pass | unsupported | tooling | Editor tooling, not runtime execution. |
| Debugger | pass | partial | tooling | Native debugger parity is not yet complete. |
| Record/replay | pass | fallback | tooling | Python VM remains canonical replay path. |
| Events | pass | fallback | extended | Native event parity is not complete. |
| Agents | pass | unsupported | experimental | Platform feature, not v3 core. |
| Desktop/MMG/video | pass | unsupported | experimental | Host/runtime-specific surfaces. |

## Release Rule

v3 may claim "native core parity" only when:

```powershell
py -3.11 -m pytest -q tests/native -p no:cacheprovider
```

passes in CI or the release notes clearly mark native parity as partial.

Native C release candidates must also pass the `native-safety` CI job, which
runs ASan, UBSan, LeakSanitizer, and a bounded libFuzzer corpus over the
standalone compiler and runtime.

This claim covers the language Core Profile only. Debugger, record/replay,
events, package imports, and host-specific surfaces retain their explicit
`partial`, `fallback`, or `unsupported` status above.
