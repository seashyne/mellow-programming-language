# MellowLang v3.7.0 — Systems Control, Globals & Lexical Closures

MellowLang **v3.7.0** resolves the real-world systems-scripting gaps discovered while stress-testing complex Lua-style controllers, while keeping the canonical **Clean `end` Edition (`let` / `const` / `fn`)** standard intact.

## Highlights

- **Top-Level `const` & Global `let` Inside `fn`**
  - Added `native/standalone/src/mellowc_globals.inc` to fold top-level `const` expressions (`1 << 0`, `(FLAG_A | FLAG_B)`, enums, literals) at compile time for zero-overhead VM + Cranelift access.
  - Added `MOP_LOAD_GLOBAL` / `MOP_STORE_GLOBAL` (`47`/`48`) so functions can cleanly read and mutate top-level `let` variables without slot collisions or false `cannot redeclare existing variable as const` errors.
- **Lexical Closure Capture & Chained Calls**
  - Added `MOP_BUILD_CLOSURE` (`49`) with GC-tracked `MHEAP_CLOSURE_CAPTURES` so closures capture enclosing parameters and locals by value (`make_adder(5)(10) == 15`, nested `make_linear(3)(7)(4) == 19`).
  - Added chained invocation `(...)` support in `mellowc_chain.inc`.
- **Multi-Line Bracket Formatting & Modular Split**
  - Split `mellow_fmt.inc` into `mellow_fmt_helpers.inc` + `mellow_fmt.inc` (both under 300 lines) and added bracket-depth tracking so multi-line `[...]`, `{...}`, and `(...)` literals stay cleanly indented.
- **Built-in Cast Aliases & VM Hardening**
  - Added `int(...)` and `float(...)` builtin aliases (`type.to_int` / `type.to_float`).
  - Fixed a dangling `frame` pointer after `ensure_frames` reallocation in `MOP_CALL` / `MOP_CALL_VAL` (caught by ASan).

## Install or Self-Update

```bash
mellow update
```
