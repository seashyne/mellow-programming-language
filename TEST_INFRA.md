# Mellow Native E2E Test Infrastructure Specification

**Document Version**: 1.0.0  
**Status**: APPROVED  
**Target Milestone**: M5 (E2E Testing Track)  
**Governing Documents**: `PROJECT.md`, `ORIGINAL_REQUEST.md`, `spec_inventory.md`

---

## 1. Executive Summary & Test Philosophy

The Mellow Native End-to-End (E2E) Test Suite provides systematic, opaque-box, dual-architecture verification for the Mellow Native language toolchain and runtime.

### Core Philosophy
1. **Zero-Facade / No-Cheating Integrity**: Every test case exercises real compiler and runtime processes. No test may pass via hardcoded mock returns, empty stubs, or trivial true assertions.
2. **Authoritative Expected Output Derivation**: Every test case derives its expected values directly from:
   - Normative specifications (`spec/mellow-2.9-core.json`, `docs/LANGUAGE_SPEC_2_9.md`, `PROJECT.md`, `ORIGINAL_REQUEST.md`),
   - Direct execution of authoritative native binaries (`bin/mellow.exe`), or
   - Explicit mathematical/logical specifications for compiler outputs (PE COFF machine codes, C ABI marshaling).
3. **Progressive Testability**: Tests are designed to execute reliably across all implementation stages:
   - Base language and bundled toolchain features run and pass against current deliverables.
   - Milestone-dependent features (M1 precompiled stubs, M2 FFI, M3 C ABI export, M4 AOT build) cleanly identify and report readiness state.
   - Once sibling milestones land, identical test cases execute full end-to-end verification without modifying test code.
4. **Clean Environment Isolation**: Tests verify that compiled standalone binaries run in a pristine process environment with Python and external C compilers stripped from `PATH`.
5. **Dual Architecture Validation**: Tests verify PE binary headers (`0x8664` for x86_64, `0xAA64` for ARM64) and calling convention contracts across both target architectures.

---

## 2. Directory Layout & Architecture

```
tests/e2e/
├── __init__.py
├── conftest.py                   # Pytest fixtures and shared configuration
├── runner.py                     # Standalone CLI test engine & reporter
├── run_all.py                    # Standalone CLI entrypoint
├── common/                       # Shared test infrastructure helpers
│   ├── __init__.py
│   ├── env.py                    # Clean environment isolation & path management
│   ├── pe_checker.py             # PE COFF binary machine & header validator
│   ├── c_compiler.py             # Bundled Zig C cross-compiler driver
│   ├── assertions.py             # Structured assertion helpers & diff reporting
│   └── models.py                 # Test data models (TestCase, TestResult, Tier)
├── tier1_features/               # Tier 1: Feature Coverage (>=5 tests per feature, F1..F21)
│   ├── test_f01_standalone_runtime.py
│   ├── test_f02_precompiled_stubs.py
│   ├── test_f03_bundled_toolchain.py
│   ├── test_f04_ffi_load.py
│   ├── test_f05_ffi_bind.py
│   ├── test_f06_x86_64_calling_convention.py
│   ├── test_f07_arm64_calling_convention.py
│   ├── test_f08_ffi_diagnostics.py
│   ├── test_f09_header_generator.py
│   ├── test_f10_export_wrapper.py
│   ├── test_f11_toolchain_dll_compilation.py
│   ├── test_f12_export_cli.py
│   ├── test_f13_host_consumability.py
│   ├── test_f14_payload_packager.py
│   ├── test_f15_build_cli.py
│   ├── test_f16_dual_target_generation.py
│   ├── test_f17_standalone_independence.py
│   ├── test_f18_cli_wrappers.py
│   ├── test_f19_toolchain_docs.py
│   ├── test_f20_e2e_suite_structure.py
│   └── test_f21_adversarial_hardening.py
├── tier2_boundaries/             # Tier 2: Boundary & Corner Cases (>=5 tests per feature, F1..F21)
│   ├── test_b01_standalone_runtime_boundaries.py
│   ├── test_b02_stubs_boundaries.py
│   ├── test_b03_toolchain_boundaries.py
│   ├── test_b04_ffi_load_boundaries.py
│   ├── test_b05_ffi_bind_boundaries.py
│   ├── test_b06_x86_64_thunk_boundaries.py
│   ├── test_b07_arm64_thunk_boundaries.py
│   ├── test_b08_ffi_diag_boundaries.py
│   ├── test_b09_header_gen_boundaries.py
│   ├── test_b10_export_wrapper_boundaries.py
│   ├── test_b11_dll_compilation_boundaries.py
│   ├── test_b12_export_cli_boundaries.py
│   ├── test_b13_host_boundaries.py
│   ├── test_b14_payload_boundaries.py
│   ├── test_b15_build_cli_boundaries.py
│   ├── test_b16_dual_target_boundaries.py
│   ├── test_b17_independence_boundaries.py
│   ├── test_b18_cli_wrappers_boundaries.py
│   ├── test_b19_docs_boundaries.py
│   ├── test_b20_e2e_suite_boundaries.py
│   └── test_b21_adversarial_boundaries.py
├── tier3_combinations/           # Tier 3: Pairwise Cross-Feature Interactions
│   ├── test_c01_ffi_loops.py
│   ├── test_c02_ffi_memory_pointers.py
│   ├── test_c03_build_storage_sandbox.py
│   ├── test_c04_export_type_marshaling.py
│   ├── test_c05_ffi_float_math.py
│   ├── test_c06_build_cli_args_env.py
│   ├── test_c07_export_host_concurrency.py
│   ├── test_c08_ffi_diagnostics_recovery.py
│   ├── test_c09_build_and_export_coexistence.py
│   ├── test_c10_toolchain_cross_arch_matrix.py
│   ├── test_c11_ffi_with_nested_collections.py
│   ├── test_c12_build_with_json_sqlite.py
│   ├── test_c13_export_with_money_ledger.py
│   ├── test_c14_standalone_with_package_manager.py
│   └── test_c15_dual_arch_stub_switching.py
└── tier4_applications/           # Tier 4: Real-World Applications
    ├── test_app01_ledger_app_build.py
    ├── test_app02_data_streaming_pipeline.py
    ├── test_app03_c_host_analytics_embed.py
    ├── test_app04_system_interop_ffi.py
    ├── test_app05_multimodule_utility.py
    └── test_app06_dual_target_distribution.py
```

---

## 3. Four-Tier Test Suite Specification

### Tier 1: Feature Coverage (>=5 test cases per feature across all 21 features)
- **Scope**: Positive verification of core functional requirements (happy path) for every feature listed in `PROJECT.md`.
- **Target Count**: 21 features × 5 test cases = **105 tests minimum**.
- **Coverage**:
  - `F01`: Standalone Runtime & Architecture Detection (5 tests)
  - `F02`: Dual-Arch Precompiled Stubs (5 tests)
  - `F03`: Bundled Toolchain Integration (5 tests)
  - `F04`: Dynamic Library Loading (`ffi.load`) (5 tests)
  - `F05`: C ABI Symbol Binding (`ffi.bind`) (5 tests)
  - `F06`: x86_64 Calling Convention Thunk (5 tests)
  - `F07`: ARM64 Calling Convention Thunk (5 tests)
  - `F08`: FFI Error Diagnostics (5 tests)
  - `F09`: C Header Generator (`.h`) (5 tests)
  - `F10`: C ABI Export Wrapper Stub (5 tests)
  - `F11`: Bundled Toolchain DLL Compilation (5 tests)
  - `F12`: `mellow export` CLI Command (5 tests)
  - `F13`: External Host Consumability (5 tests)
  - `F14`: Payload Packager & Embedder (5 tests)
  - `F15`: `mellow build` CLI Command (5 tests)
  - `F16`: Dual-Target Executable Generation (5 tests)
  - `F17`: Standalone Execution Independence (5 tests)
  - `F18`: Unified CLI & Script Wrappers (5 tests)
  - `F19`: Native Toolchain Documentation (5 tests)
  - `F20`: E2E Test Suite Structure & Coverage (5 tests)
  - `F21`: Adversarial Hardening Verification (5 tests)

### Tier 2: Boundary & Corner Cases (>=5 test cases per feature across all 21 features)
- **Scope**: Stress testing, limits, empty inputs, negative numbers, integer overflows, malformed signatures, missing files, corrupted headers, and graceful error diagnostics.
- **Target Count**: 21 features × 5 test cases = **105 tests minimum**.
- **Coverage**:
  - `B01` to `B21`: Matching all 21 features with dedicated boundary and error stress suites.

### Tier 3: Cross-Feature Combinations (Pairwise Interactions)
- **Scope**: Verifying that independent features interact smoothly without subtle memory corruptions, register clobbering, or state leakage.
- **Target Count**: **15 comprehensive tests**.
- **Pairs Covered**:
  - `C01`: FFI + Loops & High-frequency calling
  - `C02`: FFI + Pointer Lifecycle & Memory Management
  - `C03`: `mellow build` + Sandboxed Filesystem / Storage
  - `C04`: `mellow export` + Complex Type Marshaling (structs/strings/numbers)
  - `C05`: FFI + Floating Point Math & IEEE-754 Precision
  - `C06`: `mellow build` + CLI Argument Parsing & CWD Isolation
  - `C07`: `mellow export` + Multi-threaded External C Host Calling
  - `C08`: FFI Error Diagnostics + Process Recovery (non-fatal error handling)
  - `C09`: `mellow build` and `mellow export` Coexistence on same source
  - `C10`: Bundled Toolchain Cross-Architecture Matrix (x86_64 vs ARM64)
  - `C11`: FFI Calls Returning Data Stored in Mellow Maps/Lists
  - `C12`: `mellow build` Executable with Embedded JSON & SQLite Workloads
  - `C13`: `mellow export` DLL Wrapping Mellow Money & Ledger Modules
  - `C14`: Standalone Runtime Combined with Package Manager Operations
  - `C15`: Dual-Architecture Stub Header & Machine Switching

### Tier 4: Real-World Application Scenarios
- **Scope**: End-to-end user application workflows simulating real production deployments.
- **Target Count**: **6 comprehensive application tests**.
- **Scenarios**:
  - `APP01`: Standalone Compiled Financial Ledger Accounting System
  - `APP02`: High-Throughput Stream Data Processing CLI Utility
  - `APP03`: External C Application Embedding Mellow Analytics DLL
  - `APP04`: Mellow Script Calling System C Shared Library (Win32 API / libc)
  - `APP05`: Multi-Module Modular Utility Application AOT Compilation
  - `APP06`: Dual-Target Cross-Compilation Release Distribution Pipeline

**Total Suite Size**: **231+ tests across 4 tiers**.

---

## 4. Execution Commands & Runner Semantics

### Standalone Runner Execution
The standalone runner is executable without pytest:
```powershell
# Run the entire test suite
python tests/e2e/run_all.py

# Run a specific tier
python tests/e2e/run_all.py --tier 1
python tests/e2e/run_all.py --tier 2
python tests/e2e/run_all.py --tier 3
python tests/e2e/run_all.py --tier 4

# Run tests for a specific feature (e.g. F01)
python tests/e2e/run_all.py --feature F01

# Run tests for a specific milestone dependency (e.g. M1, M2)
python tests/e2e/run_all.py --milestone M1

# Verbose output with full stdout/stderr capture
python tests/e2e/run_all.py -v

# Strict mode: fail if any milestone dependencies are skipped
python tests/e2e/run_all.py --strict
```

### Pytest Execution
The test suite is fully discoverable and runnable via pytest:
```powershell
python -m pytest tests/e2e -v
```

### Pass / Fail / Skip Semantics
- **PASS**: The test ran completely, exercised genuine compiler/runtime logic, and all assertions matched authoritative expectations.
- **SKIP (Pending Milestone)**: The test requires a milestone feature (e.g., M2 FFI, M3 Export, M4 Build) that has not yet been integrated into the current build. The runner logs the required milestone dependency.
- **FAIL**: A test encountered an assertion mismatch, unexpected crash, unhandled exception, or non-zero exit code when 0 was expected.
- **Exit Code**:
  - `0`: All executed tests passed (or were legitimately skipped pending milestones in non-strict mode).
  - `1`: One or more tests failed.

---

## 5. Test Infrastructure Components

### 1. Clean Environment Runner (`common/env.py`)
- Provides `make_clean_env()` which creates an environment where `python`, `gcc`, `clang`, and `msvc` are eliminated from `PATH`.
- Ensures binaries execute under clean-room conditions.
- Handles Windows DLL locking (`FreeLibrary`) so temporary directories clean up reliably.

### 2. PE Binary Inspector (`common/pe_checker.py`)
- Zero-dependency PE/COFF parser implemented in pure Python `struct`.
- Validates:
  - DOS Magic: `MZ` (`0x5A4D`)
  - PE Offset & Signature: `PE\0\0` (`0x00004550`)
  - Machine Architecture: `0x8664` (`IMAGE_FILE_MACHINE_AMD64`) vs `0xAA64` (`IMAGE_FILE_MACHINE_ARM64`)
  - Subsystem: Console vs GUI
  - Embedded Bytecode Payload Footers (`MELLOW_AOT_V1`, `MLVIPAYL`)

### 3. Bundled Cross-Compiler Driver (`common/c_compiler.py`)
- Interfaces with `tools/zig/zig-x86_64-windows-0.16.0/zig.exe`.
- Compiles C source files into:
  - x86_64 DLLs (`-target x86_64-windows -shared`)
  - ARM64 DLLs (`-target aarch64-windows -shared`)
  - Host C executable harnesses (`-target x86_64-windows`)
- Zero dependency on host MSVC or GCC.

### 4. Structured Assertions & Diff Reporting (`common/assertions.py`)
- Provides readable, diff-highlighted failure diagnostics for stdout, stderr, return codes, and binary properties.
