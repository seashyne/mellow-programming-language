# Installing MellowLang 3.10.0

Mellow 3.10.0 ships one zero-Python runtime: the standalone native `mellow`
executable (with optional Cranelift JIT/AOT native machine-code backend on
Linux via `scripts/build-cranelift-linux.sh`, and built-in `mellow update`).
A fresh clone or a `git archive` export builds the core C binary with a single
C compiler — no CMake, no Python, no package manager.

Everything below is verified from a clean export of the repository:

```bash
git archive HEAD | tar -x -C mellow-src
cd mellow-src
scripts/build-native.sh --release --out bin/mellow
./bin/mellow doctor
./bin/mellow run examples/hello.mellow
```

## Requirements

| Requirement | Needed for |
| --- | --- |
| `cc`, `gcc` or `clang` (MSVC on Windows, or MinGW-w64) | building the CLI |
| `git` | cloning, or `git archive` |
| CMake 3.16+ | **optional** — only for the CMake build and the sanitizer/fuzzer targets |
| Python 3.10+ | **optional** — only to run the pytest test harness |
| libcurl headers | **optional** — HTTPS registry access on Linux/macOS |

The compiler is the only hard requirement. `scripts/build-native.sh` compiles
the same source list as `native/standalone/CMakeLists.txt`, so a machine with
`gcc` and nothing else can produce a working `mellow`.

Without libcurl the binary still builds and runs; only `mellow pkg install`
against a remote HTTPS registry fails, with
`https is unavailable in this build`. Both build paths enable it automatically
when `curl-config` or `pkg-config libcurl` is present (Windows uses WinHTTP and
needs nothing extra).

## Build from a clean checkout or archive

### Linux / macOS / Windows with a POSIX shell

```bash
scripts/build-native.sh --release --out bin/mellow
```

Options:

```text
--out PATH     output path (default build/native/mellow; .exe is added on Windows)
--release      -O2 (default)
--debug        -g -O0
--sanitize     AddressSanitizer + UndefinedBehaviorSanitizer
```

On Windows run this from Git Bash (MinGW-w64 `gcc` on `PATH`). The script adds
`-lws2_32` and names the output `mellow.exe` for you.

### Windows with MSVC and CMake

```powershell
cmake -S native\standalone -B build\standalone-release -DCMAKE_BUILD_TYPE=Release
cmake --build build\standalone-release --config Release
New-Item -ItemType Directory -Force -Path bin | Out-Null
Copy-Item build\standalone-release\Release\mellow.exe bin\mellow.exe -Force
```

## Install the binary on PATH

### One command (Linux / macOS)

`install.sh` copies `bin/mellow` when it exists and otherwise builds it, then
installs to `<prefix>/bin/mellow` (default `~/.local/bin`):

```bash
./install.sh              # use bin/mellow, or build it
./install.sh --build      # always build from source first
./install.sh --prefix /opt/mellow
./install.sh --uninstall
```

It only writes `<prefix>/bin/mellow` and, if you agree, one PATH line in your
shell rc file.

### Windows

```powershell
.\scripts\install-native.ps1
```

This builds with CMake, installs to `%LOCALAPPDATA%\MellowLang\bin\mellow.exe`,
and puts that directory at the front of your user PATH. Use `-Prefix` for a
custom directory, `-NoBuild` to install an existing build, `-Uninstall` to
remove it.

If you built with `scripts/build-native.sh` in Git Bash instead, the binary is
already at `bin/mellow.exe` — add `bin\` to PATH yourself, or run it directly.

### Portable use without PATH

```bash
./bin/mellow doctor
./bin/mellow run examples/hello.mellow
```

The root wrappers `mellow.cmd` and `mellow.ps1` forward to `bin\mellow.exe`
when it exists.

### System-wide (Linux / macOS)

```bash
sudo install -m 0755 bin/mellow /usr/local/bin/mellow
```

## Verify

```bash
mellow --version
mellow doctor
mellow run examples/hello.mellow
```

`mellow doctor` must report:

```text
Runtime       : mellow-c standalone
Python        : not required
[OK] python_free: this command did not require Python
```

## What the CLI does

```text
mellow run <file>              run a .mellow script
mellow build <file>            compile to a standalone executable
mellow export <file>           export a C ABI shared library (needs zig)
mellow check <file>            syntax/compile check without running
mellow doctor | status         runtime status
mellow pkg <cmd>               package manager (init/publish/install/list/...)
mellow install <name>          install a package from the local registry
mellow server serve <file>     run a native HTTP server from Mellow source
mellow sm pack|inspect|unpack  SM3 asset tooling
mellow --runtime-info          machine-readable runtime description
mellow --version
mellow help
```

There is no `--engine` flag: `bin/mellow` is the only engine. The Python CLI
subcommands (`lsp`, `debug`, `record`/`replay`, `fmt`, `test`, `web`, `bench`,
`agents`, `playground`, `marketplace`, …) were removed in 3.1.0 — see
[`LSP.md`](LSP.md) and the 3.1.0 `Removed` section in `CHANGELOG.md`.

## Use from another program

The stable surface is the process:

```bash
mellow run path/to/script.mellow
```

For in-process embedding, `native/standalone/include/mellow_runtime.h` is still
experimental — keep the `mellow` process path for production.

## Use in CI

```bash
scripts/build-native.sh --release --out bin/mellow
bin/mellow doctor
bin/mellow check tests/fixtures/full_native_core.mellow
bin/mellow run tests/fixtures/full_native_core.mellow | diff - tests/fixtures/full_native_core.expected
```

No Python is involved in any of these steps.

## Tests (optional)

The harness is pytest, but it only drives the compiled binary as a subprocess:

```bash
python -m pip install pytest
scripts/build-native.sh --release --out bin/mellow
python -m pytest -q tests/native
python -m pytest -q tests/e2e          # needs zig for the FFI/stub tiers
```

`tests/native/golden/` holds recorded expectations; see
`tests/native/_golden.py` for how they were produced.

## npm wrapper (optional)

```bash
npm install -g mellowlang
```

The npm package ships a prebuilt Windows x64 binary in `vendor/` and otherwise
builds the runtime with CMake during `postinstall`, so CMake and a C compiler
must be available. Point it at an existing binary if you already have one:

```bash
MELLOW_NATIVE_EXE=/path/to/mellow mellow doctor
```

## VS Code extension (optional)

```powershell
.\packaging\windows\build_vsix.bat
code --install-extension dist\mellowlang-3.1.0.vsix --force
```

Set `MellowLang: Executable Path` to `bin\mellow.exe` if auto-detection fails.
The extension provides syntax highlighting only; the language server was
removed with the Python tooling (see [`LSP.md`](LSP.md)).

## Troubleshooting

### `scripts/build-native.sh: Permission denied`

```bash
chmod +x scripts/build-native.sh install.sh
```

### `error: no C compiler found`

Install one and re-run:

```bash
# Debian/Ubuntu
sudo apt install -y build-essential
# Fedora
sudo dnf install -y gcc
# macOS
xcode-select --install
```

### `mellow` still resolves to an old pip install

A Python launcher left over from a pre-3.1.0 install can shadow the native
binary:

```bash
which -a mellow            # Linux/macOS
where mellow               # Windows
python -m pip uninstall mellowlang -y
```

Then put the native install directory first on PATH and open a new terminal.

### Link errors about `dlopen`, `pthread` or `ws2_32`

Use `scripts/build-native.sh` (it links `-ldl -lpthread` on Linux/macOS and
`-lws2_32` on MinGW) rather than calling `cc` by hand.

### `mellow export` fails with `sh: zig: not found`

`mellow build` needs no external toolchain: a same-architecture build on Linux
links with `/usr/bin/ld` and produces a ~17 KB ELF. `mellow export` (C ABI
shared library) and cross-target builds do call `zig`; install Zig and put it on
`PATH`, or keep to `build`/`run`.
