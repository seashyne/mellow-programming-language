# Mellow Cranelift Native Backend

Modular Cranelift (`0.138`) JIT & AOT machine-code compiler for MellowLang — zero C compiler required when running (`--jit`) or building (`mellow build`).

## Module Layout

- `src/ffi.rs` — C ABI struct bindings (`MNativeProgram`, `MInstruction`, `MValue`) and opcode/syscall IDs
- `src/types.rs` — Static IR types (`Ty`, `ConstVal`, `FuncIr`, `ProgramIr`)
- `src/decode.rs` — Bytecode decoder and basic-block CFG splitter
- `src/infer.rs` — Whole-program fixed-point type inference (`i64`, `f64`, `bool`, `str`, `I64List`, `F64List`)
- `src/codegen/runtime.rs` — Cranelift runtime helper declarations and type conversions
- `src/codegen/ops.rs` — Arithmetic, comparisons, boolean ops, fast loops, and native `CallConv::Fast` calls
- `src/codegen/lists.rs` — Inline bounds-checked unboxed `i64`/`f64` list build, indexing, and mutation
- `src/codegen/syscalls.rs` — Built-in syscalls (`print`, `math`, `list`, `clock_ms`, `exit`)
- `src/codegen/mod.rs` — Module/function SSA builder and standalone C `main` entry wrapper
- `src/lib.rs` — C FFI exports (`mellow_cranelift_jit_run`, `mellow_cranelift_compile_object`)

## Build & Install (Linux)

```bash
bash scripts/build-cranelift-linux.sh
```

## Usage

```bash
# In-memory native machine-code JIT (falls back to VM for dynamic features)
mellow run --jit script.mellow
mellow run --jit-strict script.mellow

# Standalone native ELF executable via Cranelift AOT + ld (zero C compiler)
mellow build script.mellow -o app
mellow build --aot-strict script.mellow -o app

# Force VM stub bundler
mellow build --vm script.mellow -o app
```
