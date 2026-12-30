<p align="center">
  <img src="docs/assets/mellow-logo.png" alt="Mellow logo" width="96">
</p>

# Mellow Programming Language 3.11.0

Mellow Programming Language (MellowLang) uses one permanent, copy-paste-safe **Canonical Syntax (Clean `end` Edition)** built around `let`, `const`, `fn`, clean `end` blocks (no `:`, no `then`, no `do`, no `{}` or `;`), and `#` comments — compiled by a **zero-Python native C runtime + Cranelift JIT/AOT backend** into **~16.7 KB** standalone executables running near Rust `-O` speed.

Full canonical language guide: [`docs/CANONICAL_SYNTAX.md`](docs/CANONICAL_SYNTAX.md) · AI Compact Mode (`@mai1` / `.mai`): [`docs/AI_SYNTAX.md`](docs/AI_SYNTAX.md) · Aliases: [`docs/ALIASES.md`](docs/ALIASES.md)

Canonical standard (**Clean `end` Edition — `let`/`const`/`function`, shorthand `fn`**) with **3.8.0** Dual Syntax:

- **Variables & Constants**: `let` (mutable), `const` (compile-time immutable) — optional type annotations (`: int`, `: float`, `: str`, `: bool`, structs)
- **Functions & Lambdas**: `function name(a) -> ret ... end` (`export function ... end`), sanctioned shorthand `fn` and inline `fn(x): x * 2`
- **Dual Syntax — AI Compact Mode (3.8.0)**: lossless `@mai1` / `.mai` brace dialect (`mellow fmt --to-ai` ↔ `--to-human`), directly runnable with `mellow run` / `check --strict` / `build --aot-strict`
- **Clean Blocks & Comments**: bare headers closed with `end` (copy-paste safe even if indentation shifts!), `#` comments
- **Control Flow**: `if` / `elif` / `else` / `match` / `case` / `while` / `for i in 0..n` / `0..=n` / `break` / `continue` ... `end`
- **Types & Errors**: `struct ... end`, `enum ... end`, `try` / `catch` / `finally` / `raise` ... `end`
- **Values & Operators**: `none`, `true`, `false`, `!=`, `and` / `or` / `not` / `in` / `not in`, bitwise (`&`, `|`, `^`, `~`, `<<`, `>>`), ternary (`a if cond else b`), chaining (`a.add(b).len_sq()`)
- **I/O & Collections**: `print(...)`, `xs.push(val)` / `xs.len()` / `xs.filter(fn(x): ...).map(fn(x): ...).sum()` / `xs.fold(init, fn)` / `s.trim().upper()`, list comprehensions, string slicing, parallel assign/swap
- **Systems & Closures (3.7.0)**: top-level `const` folding and global `let` access inside `fn`, lexical closure capture (`make_adder(5)(10)`), chained calls `f(a)(b)`, `int()`/`float()` aliases
- **Diagnostics & Formatting**: `mellow fmt [-w|--check]` auto-formatter to Clean `end` (multi-line bracket-aware), Rust-style source snippet + `^` caret syntax errors
- **Native Tooling (3.9.0–3.11.0)**: built-in `mellow lsp` (diagnostics, formatting, completions, `hover`, `go-to-definition`), zero-Python `mellow test [--json]`, and `mellow check --json [--strict]`
- **AI Compact Mode Upgrades (3.11.0–3.11.0)**: dynamic buffers, line+column & package-import `.mai` source maps, safe `K`/`Z` continuations, `I ... as ...`, `F/EF ...=>...`, `(x)=>body`, inline `#` comments, and BPE token-aware compaction
- **CLI**: `mellow run [--jit]`, `mellow build [--aot-strict]`, `mellow export`, `mellow check [--strict|--json]`, `mellow fmt [--to-ai|--to-human]`, `mellow test [--json]`, `mellow lsp`, `mellow update`, `mellow pkg`, `mellow sm`, `mellow server`, `mellow doctor`

Legacy syntax (`:` blocks, `then`/`do`, `local`, `var`, `keep`, `def`, `function`, `skill`, `lambda`, `--`, `//`, `~=`, `nil`, `null`, `elseif`, `show`, `put ... into`, `throw`, `repeat`/`until`, `loop`) remains runnable via `mellow run` for backward compatibility, and is flagged with exact replacement hints by `mellow check --strict`.

Larger systems such as agents, MMG, desktop bundles, package registries, and MELV video tools are available, but are documented as **experimental** under [`docs/experimental/README.md`](docs/experimental/README.md). Since 3.1.0 the standalone `mellow` executable requires no Python runtime at all.

## Quick Start

Fresh Windows install from Git:

```powershell
git clone https://github.com/seashyne/mellow-programming-language.git
cd mellow-programming-language
.\scripts\install-native.ps1
mellow doctor
mellow run examples\hello.mellow
mellow check examples\hello.mellow
```

Fresh Linux/macOS install from Git:

```bash
git clone https://github.com/seashyne/mellow-programming-language.git
cd mellow-programming-language
sh scripts/install-native.sh --add-path
export PATH="$HOME/.local/bin:$PATH"
mellow doctor
mellow run examples/hello.mellow
mellow check examples/hello.mellow
```

From an existing source checkout, install the native C CLI first:

```powershell
.\scripts\install-native.ps1
mellow doctor
mellow run examples\hello.mellow
mellow check examples\hello.mellow
```

On Linux/macOS:

```bash
sh scripts/install-native.sh --add-path
mellow doctor
mellow run examples/hello.mellow
mellow check examples/hello.mellow
```

If you prefer npm after cloning the repository:

```bash
npm install -g ./packages/npm/mellowlang
mellow doctor
```

The native C binary is the only execution engine. It runs without Python and
reports `Python: not required` in `mellow doctor`. Runtime work lands in
`native/standalone`.

The native runtime is also starting to expose an experimental embeddable C API.
For now, standalone C remains the main supported path; `mellow_runtime.h` is a
provisional wrapper for trying host embedding before the runtime ABI is marked
stable.

Build the standalone native runtime with a single C compiler — no Python and
no CMake required:

```bash
scripts/build-native.sh --release --out build/native/mellow
build/native/mellow run examples/hello.mellow
```

Or run `./install.sh`, which copies the prebuilt `bin/mellow` when present and
otherwise builds it, then installs it to `<prefix>/bin/mellow`.

Full install guide: [`docs/INSTALL.md`](docs/INSTALL.md)

คู่มือการใช้งานภาษา Mellow (User Guide): [docs/USER_GUIDE.md](docs/USER_GUIDE.md)

คู่มือ Native Toolchain (mellow build, export, FFI): [`docs/NATIVE_TOOLCHAIN.md`](docs/NATIVE_TOOLCHAIN.md)

คู่มือ syntax ฉบับเต็ม: [`docs/SYNTAX_REFERENCE.md`](docs/SYNTAX_REFERENCE.md)

คู่มือ Mellow SDK (Python vs Mellow): [`docs/MELLOW_SDK.md`](docs/MELLOW_SDK.md)

ข้อกำหนดภาษา 2.9 ที่ล็อกแล้ว: [`docs/LANGUAGE_SPEC_2_9.md`](docs/LANGUAGE_SPEC_2_9.md)

คู่มือ editor integration (syntax highlighting + `mellow check`): [`docs/LSP.md`](docs/LSP.md)

ตัวอย่างรวมที่รันได้:

```powershell
mellow run tests\fixtures\full_native_core.mellow
```

## Example (Canonical v3.5.0 — Clean `end` Edition)

```mellow
# Clean `end` blocks — no ':', no 'then', no 'do', copy-paste safe
struct Vec2
    x: float
    y: float

    fn add(self, other: Vec2) -> Vec2
        return Vec2(self.x + other.x, self.y + other.y)
    end

    fn len_sq(self) -> float
        return self.x * self.x + self.y * self.y
    end
end

enum Mode
    Fast
    Safe
end

fn mode_code(mode: int) -> int
    match mode
        case Mode.Fast
            return 1
        case Mode.Safe
            return 2
        case _
            return 0
    end
end

fn sum_even_squares(limit: int) -> int
    let total: int = 0
    for i in 0..=limit
        if (i & 1) == 0
            total += i * i
        end
    end
    return total
end

const SCALE: float = 2.0
let a: Vec2 = Vec2(3.0, 4.0)
let b: Vec2 = Vec2(1.0, 2.0)
let energy: float = a.add(b).len_sq() * SCALE
let label: int = 1 if energy >= 100.0 else 0
print(energy, label, sum_even_squares(10), mode_code(Mode.Fast))  # 104 1 220 1
```

Validate strictly, run (VM or Cranelift JIT), or build native binary:

```bash
mellow check --strict examples/quickstart.mellow
mellow run examples/quickstart.mellow
mellow run --jit-strict examples/quickstart.mellow
mellow build --aot-strict examples/quickstart.mellow -o quickstart
./quickstart
```

Money-safe rules:

```mellow
let subtotal = money("0.10", "THB")
let fee = money("0.20", "THB")
let total = money_add(subtotal, fee)
print(money_format(total))  # THB 0.30
```

Run finance-style scripts with a tighter sandbox:

```powershell
mellow run rules.mellow --sandbox=finance
```

Process JSONL/CSV in bounded batches:

```mellow
let stream = data_open_jsonl("records.jsonl", 1000)
let batch = data_next(stream)
while len(batch) > 0:
    let sales = data_where(batch, "kind", "==", "sale")
    print(data_sum(sales, "amount"))
    batch = data_next(stream)
```

Use `--sandbox=data` for read-oriented data jobs. Add `--data-write` only when parameterized SQLite writes are required.

Finance and data sandbox profiles, plus Ledger Core, run on the default C engine
in v3.0.0. `ledger_create`, `ledger_post`, `ledger_verify`, `ledger_balance`, and
`ledger_entries` are native C built-ins in the standalone runtime, and the
standalone tests compare their entry hashes against `mellowlang.ledger_core`.

Native runtime foundation APIs:

```mellow
gc_collect()
let stats = gc_stats()

def worker():
    return 1

let task = spawn(worker)
yield()

let ch = channel()
send(ch, "hello")
print(recv(ch))
```

These APIs are native C built-ins in v3.0.0. They provide real cooperative task
creation, round-robin `yield()` switching, FIFO channels, implicit channel-yield
on empty `recv(ch)`, and GC accounting for VM heap plus native handles. Full
preemptive or OS-backed M:N scheduling remains future runtime-engine work.

Build an immutable, balanced ledger:

```mellow
let book = ledger_create("THB")
let rows = [{"account": "cash", "amount": "100.00"}, {"account": "revenue", "amount": "-100.00"}]
let sold = ledger_post(book, "sale-001", rows, "cash sale")
let status = ledger_verify(sold)
print(money_format(ledger_balance(sold, "cash")))
print(status["ok"])
```

Ledger Core is intended for deterministic business rules and audit-friendly prototypes. Durable storage, identity, authorization, signatures, and compliance controls belong in the host application.

## Stable CLI

```bash
mellow help
mellow run <file>
mellow check [--strict] <file>
mellow update [--check|--version <ver>|--rollback]
mellow doctor
mellow status
mellow --runtime-info
mellow --version
```

A script path on its own (`mellow examples/hello.mellow`) is the same as
`mellow run`.

The CLI is the native C binary. The Python reference engine (`src/mellowlang`)
was removed in 3.1.0; `bin/mellow` is the only runtime and it never shells out
to Python.

## Optional Features

Native MELV2 pack/inspect/validate/extract is dependency-free, and the package
manager, registry client, HTTP/WebSocket helpers, FFI, save, ledger, data and
AI built-ins all ship inside the binary. `mellow doctor` reports what the
current build supports.

## Performance (Cranelift Native vs `rustc -O`, Linux x86_64)

Measured on 2026-12-20 with `python3 benchmarks/cranelift_vs_rust/run_bench.py` (5-run median, identical output verified against `rustc --edition 2021 -O`):

| Workload | Rust `-O` | Mellow AOT | Mellow JIT | AOT / Rust | AOT Binary | Rust Binary |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `mod_chain` (100M) | 345.1 ms | 365.8 ms | 356.8 ms | **1.06×** | 16.7 KB | 4,388 KB |
| `fib40` | 234.8 ms | 298.5 ms | 316.3 ms | **1.27×** | 16.7 KB | 4,388 KB |
| `mandelbrot` | 26.3 ms | 31.0 ms | 34.0 ms | **1.18×** | 16.7 KB | 4,388 KB |
| `sieve` (1M) | 9.2 ms | 11.0 ms | 14.0 ms | **1.19×** | 16.7 KB | 4,388 KB |

Build with Cranelift JIT + AOT on Linux:

```bash
bash scripts/build-cranelift-linux.sh
```

Historical Windows 2.9.10 measurements (startup, data transforms, money rules):
[`RESULTS_2026-11-02_CROSS-LANGUAGE-HONEST.md`](benchmarks/native_vs_zig/RESULTS_2026-11-02_CROSS-LANGUAGE-HONEST.md)
and [`RESULTS_2026-11-05_HEAP-INDEX.md`](benchmarks/native_vs_zig/RESULTS_2026-11-05_HEAP-INDEX.md).

## Testing

Build the binary, then run the native gate:

```bash
scripts/build-native.sh --out bin/mellow
python3 -m pytest -q tests/native
```

With CMake, the same suite runs as CTest:

```powershell
cmake -S native\standalone -B build\standalone-release -DCMAKE_BUILD_TYPE=Release
cmake --build build\standalone-release --config Release
ctest --test-dir build\standalone-release -C Release --output-on-failure
```

Full suite:

```powershell
python -m pytest -q tests
```

`tests/native` is the release gate: it drives the compiled binary for CLI
surface, stdlib, packages, and the golden language expectations. `tests/e2e`
is extended coverage and is not part of the gate.

`scripts/verify-changed.ps1` picks the jobs that match your diff.

## Release Process

Mellow 3.5.0 uses a native-first release pipeline. Pushing a tag named `v*`
starts `.github/workflows/release.yml`, builds standalone C CLI artifacts for
Windows, Linux, and macOS, and packages the editor/npm delivery artifacts.

```bash
git tag v3.5.0
git push origin v3.5.0
```

Expected release assets:

- `mellow-<version>-windows-x64.zip`
- `mellow-<version>-linux-x64.tar.gz`
- `mellow-<version>-macos-x64.tar.gz`
- `mellow-<version>-macos-arm64.tar.gz`
- `mellowlang-<version>.vsix`
- `mellowlang-<version>.tgz`

- Stable core definition: `docs/STABLE_CORE.md`
- Core docs index: `docs/CORE_DOCS.md`
- Experimental docs: `docs/experimental/README.md`
- 3.5.0 stability manifest: `spec/mellow-3.5.0-stability.json`
- 3.4.0 stability manifest: `spec/mellow-3.4.0-stability.json`
- 3.3.0 stability manifest: `spec/mellow-3.3.0-stability.json`
- 3.2.0 stability manifest: `spec/mellow-3.2.0-stability.json`
- 3.1.0 stability manifest: `spec/mellow-3.1.0-stability.json`
- 3.0.0 stability manifest: `spec/mellow-3.0.0-stability.json`
- 2.9.x stability manifests: `spec/mellow-2.9.*-stability.json`
- Release checklist: `docs/RELEASE_CHECKLIST.md`
- Changelog: `CHANGELOG.md`
- Native install guide: `docs/INSTALL.md`

## Frameworks

`frameworks.mellow_ui` is the first usable framework package. It provides a small React-like virtual UI tree and an in-memory renderer:

```powershell
python -m frameworks.mellow_ui
```

Direct Mellow-script imports such as `import("mellow.ui")` are planned, but the stable v1 framework surface is the Python package.

## Project Layout

Start with [`docs/PROJECT_STRUCTURE.md`](docs/PROJECT_STRUCTURE.md) when you need
to find or add code. The short version is:

- Language: `src`, `native`, `spec`, `stdlib`
- Verification: `tests`, `benchmarks`
- Packages and SDKs: `starter_packages`, `mellow_packages`, `sdk`, `plugin_sdk`, `frameworks`
- Tools: `vscode-extension`, `project_template`, `scripts`
- Delivery: `.github`, `packaging`, `deploy`
- Learning: `docs`, `examples`

Generated build files, runtime metadata, local package installs, and temporary
benchmark workspaces are ignored. Preview or remove them with
`scripts/clean-worktree.ps1`.

## License

MellowLang is released under the MIT License.

- Full legal text: [`LICENSE`](LICENSE)
- Plain-language usage and redistribution notes: [`NOTICE.md`](NOTICE.md)
