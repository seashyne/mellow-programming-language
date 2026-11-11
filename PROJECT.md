# Project: Mellow Native Toolchain & Runtime

## Architecture

Mellow Native is a production-grade, self-contained language toolchain and runtime capable of compiling and running `.mellow` source code standalone without requiring external Python or C compilers installed on the user's target machine. The architecture supports both x86_64 and ARM64 (AArch64) architectures, with Windows as the primary target.

```
+-----------------------------------------------------------------------------------+
|                             User / CLI Entry Points                               |
|                     (bin/mellow.exe, mellow.cmd, mellow.ps1)                      |
+-----------------------------------------------------------------------------------+
           |                                  |                                 |
           v                                  v                                 v
   [mellow run / exec]                [mellow build]                    [mellow export]
           |                                  |                                 |
           v                                  v                                 v
+---------------------+            +---------------------+            +---------------------+
| In-Memory Compiler  |            | Native AOT Pipeline |            | C ABI DLL Export    |
| & Bytecode VM (MVM) |            | (x86_64 & ARM64)    |            | Pipeline            |
|                     |            |                     |            |                     |
| - Pure C99 parser   |            | - Stub-embedding    |            | - Header gen (.h)   |
| - Value semantics   |            |   (stub_x86_64.exe, |            | - C export wrapper  |
| - 160+ stdlib calls |            |    stub_arm64.exe)  |            | - Bundled Zig cc    |
+---------------------+            | - Zero external dep |            |   cross-compiler    |
           |                       +---------------------+            +---------------------+
           v                                  |                                 |
+---------------------+                       v                                 v
| Universal C ABI FFI |            Standalone Native PE               Shared Library (.dll)
| Dynamic Importer    |            Executable (.exe)                  + C Header (.h)
|                     |            (Machine 0x8664 / 0xAA64)          (Machine 0x8664 / 0xAA64)
| - LoadLibrary/dlopen|
| - x64 & AAPCS64     |
|   calling thunks    |
| - Safe diagnostics  |
+---------------------+
```

### Core Architecture Pillars

1. **Self-Contained Execution Core & Dual Architecture Runtime (R1)**:
   - Standalone C99 compiler and virtual machine (`native/standalone/`).
   - Runs directly on host OS without any runtime dependency on Python or external compilers.
   - Platform abstraction (`mellowrt_platform.c`) detects architecture (`x86_64`, `arm64`), endianness, and feature sets (NEON).
   - Bundled cross-compilation toolchain at `tools/zig/zig-x86_64-windows-0.16.0/zig.exe` provides zero-dependency C/C++ compilation for both x86_64 (`0x8664`) and ARM64 (`0xAA64`).
   - Minimal precompiled runtime runner stubs (`share/mellow/stubs/stub_x86_64.exe` and `share/mellow/stubs/stub_arm64.exe`).

2. **Universal Dynamic C ABI FFI Import (R2.1)**:
   - Dynamic library loader (`LoadLibraryExW` on Windows / `dlopen` on POSIX).
   - Dual-architecture calling convention dispatcher:
     - Windows x86_64: Microsoft x64 calling convention (RCX, RDX, R8, R9, XMM0-XMM3, 32-byte shadow stack).
     - ARM64: AAPCS64 calling convention (X0-X7, V0-V7, 16-byte stack alignment).
   - Marshaling for primitive types (int8..int64, uint8..uint64, float, double, bool) and pointer types (string/cstring, void*, raw buffer).
   - Safe diagnostic error reporting for bad paths, missing symbols, and type mismatches without crashes.
   - Builtin surface: `ffi.load(path)` and `ffi.bind(handle, symbol_name, return_type, arg_types)`.

3. **Dual-Architecture C ABI Shared Library Export (R2.2)**:
   - CLI command: `mellow export <source.mellow> -o <output.dll> [--header <output.h>] [--target x86_64|arm64]`.
   - Generates standard C header (`.h`) declaring clean C function signatures.
   - Generates C wrapper thunk embedding the compiled Mellow module bytecode and invoking `mvm` execution per function call.
   - Leverages bundled `tools/zig` cross-compiler to emit PE DLLs (`0x8664` or `0xAA64`) without requiring external MSVC/GCC.
   - Verified callable by external host runtimes (C/C++, Rust, Python `ctypes`, game engines).

4. **Standalone Native AOT Compilation (`mellow build`) (R3)**:
   - CLI command: `mellow build <source.mellow> [-o <output.exe>] [--target x86_64|arm64]`.
   - Instantaneous stub-embedding architecture: compiles source to bytecode in-memory, selects target stub (`stub_x86_64.exe` or `stub_arm64.exe`), appends/injects bytecode payload with signed footer, and outputs independent `.exe`.
   - Output binaries execute standalone with zero external dependencies.

---

## Feature Inventory

Every required feature from the survey and specifications is enumerated here with its assigned milestone:

| # | Feature | Description | Milestone | Source |
|---|---------|-------------|-----------|--------|
| 1 | Standalone Runtime & Architecture Detection | Clean environment execution without Python or external C compilers on PATH; detection of x86_64 and ARM64 | M1 | ORIGINAL_REQUEST R1 |
| 2 | Dual-Arch Precompiled Stubs | Generation and packaging of minimal runner stubs (`stub_x86_64.exe` and `stub_arm64.exe`) | M1 | ORIGINAL_REQUEST R1, R3 |
| 3 | Bundled Toolchain Integration | Verification and wiring of `tools/zig` for zero-dependency cross-compilation across x86_64 and ARM64 | M1 | ORIGINAL_REQUEST R1 |
| 4 | Dynamic Library Loading (`ffi.load`) | In-process dynamic loading of `.dll` / `.so` libraries with clean error reporting on failure | M2 | ORIGINAL_REQUEST R2.1 |
| 5 | C ABI Symbol Binding (`ffi.bind`) | Resolving and caching function pointers from loaded libraries by symbol name | M2 | ORIGINAL_REQUEST R2.1 |
| 6 | x86_64 Calling Convention Thunk | Marshalling primitives, floats, and pointers using MS x64 ABI (RCX, RDX, R8, R9, shadow stack) | M2 | ORIGINAL_REQUEST R2.1 |
| 7 | ARM64 Calling Convention Thunk | Marshalling primitives, floats, and pointers using AAPCS64 (X0-X7, V0-V7, 16-byte stack) | M2 | ORIGINAL_REQUEST R2.1 |
| 8 | FFI Error Diagnostics | Safe diagnostic error reporting for bad paths, missing symbols, and type mismatches (no crashes) | M2 | ORIGINAL_REQUEST R2.1 |
| 9 | C Header Generator (`.h`) | Extracting exported Mellow functions and emitting valid C declarations and type headers | M3 | ORIGINAL_REQUEST R2.2 |
| 10| C ABI Export Wrapper Stub | Generating C wrapper thunks that bridge external C callers to the embedded Mellow runtime | M3 | ORIGINAL_REQUEST R2.2 |
| 11| Bundled Toolchain DLL Compilation | Compiling exported wrapper to `.dll` targeting x86_64 and ARM64 using bundled `tools/zig` | M3 | ORIGINAL_REQUEST R2.2 |
| 12| `mellow export` CLI Command | Native CLI subcommand compiling Mellow modules to C ABI shared libraries and headers | M3 | ORIGINAL_REQUEST R2.2 |
| 13| External Host Consumability | Verifying that C test programs and Python `ctypes` can load and call exported Mellow DLLs | M3 | ORIGINAL_REQUEST R2.2 |
| 14| Payload Packager & Embedder | Packaging compiled bytecode payload + entrypoint metadata into standalone PE executables | M4 | ORIGINAL_REQUEST R3 |
| 15| `mellow build` CLI Command | Native CLI subcommand compiling `.mellow` source directly to standalone native `.exe` | M4 | ORIGINAL_REQUEST R3 |
| 16| Dual-Target Executable Generation | Target selection (`--target x86_64` and `--target arm64`) emitting PE binaries with 0x8664 / 0xAA64 headers | M4 | ORIGINAL_REQUEST R1, R3 |
| 17| Standalone Execution Independence | Verification that generated `.exe` runs independently without Python or external compilers | M4 | ORIGINAL_REQUEST R1, R3 |
| 18| Unified CLI & Script Wrappers | Harmonizing `mellow.exe`, `mellow.cmd`, and `mellow.ps1` to route `run`, `build`, and `export` | M4 | ORIGINAL_REQUEST R1 |
| 19| Native Toolchain Documentation | Dedicated `docs/NATIVE_TOOLCHAIN.md` user and architecture guide | M4 | Dispatch Notice |
| 20| E2E Test Suite (Tiers 1-4) | Systematic opaque-box test suite covering feature, boundary, pairwise, and application workloads | M5 | Project Pattern Track |
| 21| Adversarial Hardening (Tier 5) | White-box stress testing and gap audit with challenger-driven verification | M5 | Project Pattern Track |

---

## Milestones

| # | Name | Scope | Dependencies | Status |
|---|------|-------|-------------|--------|
| M1 | Self-Contained Toolchain & Dual-Arch Runtime Stubs | Architecture probing, bundled Zig toolchain integration, precompiled standalone runner stubs for x86_64 (`0x8664`) and ARM64 (`0xAA64`), clean environment execution verification. | none | COMPLETE |
| M2 | Universal C ABI FFI Dynamic Loading | Dynamic library loading (`ffi.load`), symbol resolution (`ffi.bind`), dual-arch calling convention thunks (MS x64 and AAPCS64), safe error diagnostics. | none | COMPLETE |
| M3 | Dual-Architecture C ABI Shared Library Export | `mellow export` CLI command, C header (`.h`) generator, C export wrapper thunk, bundled Zig compiler invocation emitting x86_64 and ARM64 `.dll` files, host verification via C and Python `ctypes`. | M1 | COMPLETE |
| M4 | Native AOT Build Pipeline (`mellow build`) & Unification | `mellow build` CLI command, payload embedding into precompiled stubs, standalone `.exe` emission for x86_64 & ARM64, CLI wrappers (`mellow.cmd`, `mellow.ps1`), documentation in `docs/NATIVE_TOOLCHAIN.md`. | M1, M2 | COMPLETE |
| M5 | E2E Testing Pass (Tiers 1-4) & Adversarial Hardening (Tier 5) | Phase 1: 100% pass of E2E test suite published in `TEST_READY.md`. Phase 2: Adversarial coverage hardening (Tier 5) with Challenger -> Worker -> Reviewer loop. | M1, M2, M3, M4, TEST_READY | COMPLETE |

All five milestones are implemented and verified by the E2E suite. The current
gate is `python tests/e2e/run_all.py`: 238 discovered, 238 executed, 0 skipped,
0 failed (2026-11-11).

---

## Interface Contracts

### 1. FFI Import Interface (`mellowrt_ffi`)
- **Mellow Source Surface**:
  ```mellow
  let lib = ffi.load("path/to/library.dll")
  let add = ffi.bind(lib, "add_numbers", "i64", ["i64", "i64"])
  let result = add(10, 20)
  ```
- **Supported Type Descriptors**:
  - Primitives: `"void"`, `"bool"`, `"i8"`, `"i16"`, `"i32"`, `"i64"`, `"u8"`, `"u16"`, `"u32"`, `"u64"`, `"f32"`, `"f64"`.
  - Pointers: `"string"` / `"str"` (null-terminated `const char*`), `"ptr"` (`void*`).
- **C Signatures**:
  ```c
  typedef struct MFfiLib MFfiLib;
  typedef struct MFfiFunc MFfiFunc;

  MFfiLib* mffi_load(const char* path, char* err_buf, size_t err_cap);
  MFfiFunc* mffi_bind(MFfiLib* lib, const char* symbol, const char* ret_type, const char** arg_types, size_t arg_count, char* err_buf, size_t err_cap);
  bool mffi_call(MFfiFunc* func, const MValue* args, size_t arg_count, MValue* out_result, char* err_buf, size_t err_cap);
  void mffi_free_lib(MFfiLib* lib);
  ```

### 2. AOT Compiler Interface (`mellow build`)
- **CLI Invocations**:
  ```bash
  mellow build <source.mellow> [-o <out.exe>] [--target <x86_64|arm64>]
  ```
- **Binary Header Requirements**:
  - x86_64 target: PE COFF Header Machine = `0x8664` (`IMAGE_FILE_MACHINE_AMD64`).
  - ARM64 target: PE COFF Header Machine = `0xAA64` (`IMAGE_FILE_MACHINE_ARM64`).
- **Payload Format**:
  - Appended or embedded payload with magic header `MELLOW_AOT_V1\0`, 8-byte payload length, serialized MLVI bytecode, and 4-byte CRC32 trailer.

### 3. C ABI Export Interface (`mellow export`)
- **CLI Invocations**:
  ```bash
  mellow export <source.mellow> [-o <out.dll>] [--header <out.h>] [--target <x86_64|arm64>]
  ```
- **Generated Header (`.h`) Format**:
  ```c
  #ifndef MELLOW_EXPORT_<NAME>_H
  #define MELLOW_EXPORT_<NAME>_H
  #include <stdint.h>
  #include <stdbool.h>

  #ifdef _WIN32
    #define MELLOW_API __declspec(dllexport)
  #else
    #define MELLOW_API __attribute__((visibility("default")))
  #endif

  #ifdef __cplusplus
  extern "C" {
  #endif

  MELLOW_API int64_t add_numbers(int64_t a, int64_t b);

  #ifdef __cplusplus
  }
  #endif
  #endif
  ```

---

## Code Layout

- `native/standalone/src/`:
  - `mellowrt_ffi.c` / `mellowrt_ffi.h`: FFI dynamic loader and architecture-specific calling convention dispatchers.
  - `mellow_aot.c` / `mellow_aot.h`: PE payload packaging, stub extraction, and standalone binary emission.
  - `mellow_export.c` / `mellow_export.h`: C header generator and C ABI wrapper thunk generator.
  - `mellowrt_main_part1.inc` / `mellowrt_main_part2.inc`: CLI dispatch updates for `build` and `export`.
  - `mellowc_modules.c`: Built-in function bindings for `ffi` module.
- `native/standalone/stubs/`:
  - `stub_runner.c`: Minimal standalone runner stub source.
- `share/mellow/stubs/`:
  - `stub_x86_64.exe`: Precompiled standalone PE stub for x86_64 (Machine 0x8664).
  - `stub_arm64.exe`: Precompiled standalone PE stub for ARM64 (Machine 0xAA64).
- `bin/`:
  - `mellow.exe`: Standalone toolchain executable.
- `tools/zig/`:
  - Bundled zero-dependency multi-target cross-compiler toolchain.
- `docs/`:
  - `NATIVE_TOOLCHAIN.md`: Dedicated documentation for Mellow Native toolchain and C ABI interoperability.
- `tests/e2e/`:
  - Comprehensive opaque-box test suite created by E2E Testing Track.
