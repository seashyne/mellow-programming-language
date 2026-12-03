<p align="center">
  <img src="docs/assets/mellow-logo.png" alt="Mellow logo" width="96">
</p>

# Mellow Programming Language 3.1.0

Mellow Programming Language, also known as MellowLang, is a sandbox scripting language focused on games, tools, and AI behavior experiments.

This release treats the language core as the stable surface:

- `let` / assignment
- `def` functions
- `if`, `while`, and `for`
- `range(...)`
- list and map literals
- string/math/list/map/json/money/data/ledger helpers
- `mellow run`, `mellow build`, `mellow export`, `mellow check`, `mellow fmt`, `mellow modules`, and `mellow doctor`

Larger systems such as agents, MMG, desktop bundles, package registries, and MELV video tools are available, but are documented as **experimental** under [`docs/experimental/README.md`](docs/experimental/README.md). In v3.0.0 the standalone `mellow` executable includes a C lexer, compiler, bytecode runtime, native terminal/system built-ins, builtin module aliases, real cooperative green-thread task switching, channel yield semantics, and stronger GC ownership stats. Debugger, events, record/replay, package tooling, LSP, and extended services remain optional Python tooling.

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

Native C is the default execution engine. The native `mellow` executable runs
without Python and reports `Python: not required` in `mellow doctor`. New runtime
work should land in `native/standalone` first.

The native runtime is also starting to expose an experimental embeddable C API.
For now, standalone C remains the main supported path; `mellow_runtime.h` is a
provisional wrapper for trying host embedding before the runtime ABI is marked
stable.

Without installing the Python package, build and run the standalone native
runtime from the same output layout used by CI:

```powershell
cmake -S native\standalone -B build\standalone-release -DCMAKE_BUILD_TYPE=Release
cmake --build build\standalone-release --config Release
build\standalone-release\Release\mellow.exe run examples\hello.mellow
```

Full install guide: [`docs/INSTALL.md`](docs/INSTALL.md)

Python module entry points remain available for development tooling:

```powershell
$env:PYTHONPATH = "src"
python -m mellowlang --version
python -m mellowlang run examples\hello.mellow
```

คู่มือการใช้งานภาษา Mellow (User Guide): [docs/USER_GUIDE.md](docs/USER_GUIDE.md)

คู่มือ Native Toolchain (mellow build, export, FFI): [`docs/NATIVE_TOOLCHAIN.md`](docs/NATIVE_TOOLCHAIN.md)

คู่มือ syntax ฉบับเต็ม: [`docs/SYNTAX_REFERENCE.md`](docs/SYNTAX_REFERENCE.md)

คู่มือ Mellow SDK (Python vs Mellow): [`docs/MELLOW_SDK.md`](docs/MELLOW_SDK.md)

ข้อกำหนดภาษา 2.9 ที่ล็อกแล้ว: [`docs/LANGUAGE_SPEC_2_9.md`](docs/LANGUAGE_SPEC_2_9.md)

คู่มือติดตั้ง editor และ LSP: [`docs/LSP.md`](docs/LSP.md)

ตัวอย่างรวมที่รันได้:

```powershell
mellow run tests\fixtures\full_native_core.mellow
```

## Example

```mellow
let score = 0

def add(a, b):
    return a + b

for i in range(0, 6):
    score = add(score, i)

print(score)
```

Run it:

```powershell
mellow run my_script.mellow
```

Compile to standalone native executable (zero dependencies):

```powershell
mellow build my_script.mellow -o my_script.exe
.\my_script.exe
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
mellow check <file-or-dir>
mellow doctor
mellow status
mellow --runtime-info
mellow --version
```

Direct script invocation has been removed. Use explicit commands such as
`mellow run <file>` and `mellow check <file-or-dir>`.

Commands such as formatting, package/module registry helpers, LSP, media
bridges, and agent tooling still live in the optional Python tooling layer while
the native C CLI is being expanded. Keep new language/runtime behavior in the
native path first, then expose tooling around it.

## Optional Features

The default install keeps core Mellow lightweight. Python is optional tooling,
not the primary runtime. Install Python extras only when you need them:

```powershell
python -m pip install -e .[lsp]       # language server
python -m pip install -e .[net]       # websocket/network helpers
python -m pip install -e .[security]  # signing and secure-save helpers
python -m pip install -e .[video]     # optional MELV common-video bridge
python -m pip install -e .[all]       # all optional features
```

Native MELV2 pack/inspect/validate/extract is dependency-free. The `video` extra
is only for bridge commands that import/export common video files.

`mellow doctor` reports which optional features are available in the current Python environment.

## Performance

Numbers here are dated measurements on one host, not guarantees. Each linked
report names its machine and the command to reproduce it. Measured on Windows 11
(Intel64, Python 3.14.3) with the 2.9.10 native runtime - the standalone binary for
startup, money, and interpreter numbers, the C extension for data transforms:

- Startup: 6.4 ms median for a script that does no work (`mellow --version` is
  6.3 ms); the same host measured Node 24 at 43.75 ms and CPython at 55.65 ms.
- In-memory data transforms: 8.2-8.9 million rows/second and 3.2-3.4x the
  Python VM on the same where+project+sum workload.
- Business arithmetic: 9,000 `money_add` calls take 58 ms; the heap fix removed
  the quadratic free path (17,130 ms before).
- General interpreter throughput remains modest: about 2x CPython, about 4.7x
  slower than Lua 5.4 and about 11x slower than `gcc -O3` on a loop-carried
  chain. The five loop shapes in the cross-language suite are compiler fast
  paths, not general speed.

Raw data, probes, and the startup-floor caveats:
[`RESULTS_2026-11-02_CROSS-LANGUAGE-HONEST.md`](benchmarks/native_vs_zig/RESULTS_2026-11-02_CROSS-LANGUAGE-HONEST.md)
and [`RESULTS_2026-11-05_HEAP-INDEX.md`](benchmarks/native_vs_zig/RESULTS_2026-11-05_HEAP-INDEX.md).

## Testing

Core language gate:

```powershell
$env:PYTHONPATH = "src"
$env:PYTHONDONTWRITEBYTECODE = "1"
python -m pytest -q tests\core -p no:cacheprovider
python -m pytest -q tests\native -p no:cacheprovider
```

Native core parity gate:

```powershell
cmake -S native\standalone -B build\standalone-release -DCMAKE_BUILD_TYPE=Release
cmake --build build\standalone-release --config Release
python -m pytest -q tests\core\test_core_language.py -p no:cacheprovider
```

Full suite:

```powershell
python -m pytest -q tests
```

The full suite includes extended and experimental coverage. Use `tests/core`
plus `tests/native` as the release gate for stable language core and native C
parity.

For C-first release confidence, always include the standalone native binary gate
or the native pytest gate in native-only mode.

## Release Process

Mellow 3.1.0 uses a native-first release pipeline. Pushing a tag named `v*`
starts `.github/workflows/release.yml`, builds standalone C CLI artifacts for
Windows, Linux, and macOS, and packages the editor/npm delivery artifacts.

```bash
git tag v3.1.0
git push origin v3.1.0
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
- 3.1.0 stability manifest: `spec/mellow-3.1.0-stability.json`
- 3.0.0 stability manifest: `spec/mellow-3.0.0-stability.json`
- 2.9.x stability gates: `scripts/test-v294-stability.ps1`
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
