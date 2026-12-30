# MellowLang v3.11.0 — Runtime Security, Exact Decimal Money & Streaming Hardening

MellowLang **v3.11.0** hardens the standalone native C runtime across FFI permissions, financial decimal precision, incremental data streaming, SQLite read-only safety, double-entry ledger overflow checks, and HTTP server/network boundaries — keeping zero Python dependency and every `.c`/`.inc` module under 300 lines.

## Highlights

- **Default-Deny Dynamic FFI (`--allow-ffi` / `MELLOW_ALLOW_FFI=1`)**:
  - `ffi.load` / `ffi.bind` are now denied by default unless `--allow-ffi` (or `MELLOW_ALLOW_FFI=1`) is explicitly granted.
- **Exact 128-Bit Decimal Money Arithmetic (`mellowrt_money_u128.inc`, `mellowrt_money_dec.inc`, `mellowrt_money.c`)**:
  - Portable unsigned 128-bit intermediate multiplication and division eliminate binary `double` drift across `money`, `money_add`, `money_sub`, `money_mul`, `money_div`, and scale-preserving `money_quantize` (`0..8` decimal places) with `int64_t` overflow rejection.
- **16 KiB Incremental JSONL/CSV Streaming & SQLite Mutating `PRAGMA` Guard (`mellowrt_data_part1..3,6.inc`, `mellowrt_data_csv.inc`)**:
  - Streams JSONL and RFC4180 CSV incrementally from `FILE*` without loading entire files into RAM, enforces strict path sandbox checks (no NUL bytes or `..` segments), and blocks mutating SQLite `PRAGMA` calls in `data_sqlite_query`.
- **Overflow-Checked Ledger & Hardened Native HTTP Server (`mellowrt_ledger_part2..4.inc`, `mellowrt_server.c`, `mellowrt_net.inc`)**:
  - Checked 64-bit integer accumulation in ledger postings, strict HTTP allowlist origin/path boundary matching, and bounded `Content-Length` / header CR-LF sanitization / recv timeouts in `mellow server`.
