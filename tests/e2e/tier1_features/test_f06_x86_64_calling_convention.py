"""Tier 1 - Feature 06: x86_64 Calling Convention Thunk (MS x64 ABI) (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stdout_contains,
)
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m2_ffi_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F06"
MILESTONE = Milestone.M2


def test_f06_four_register_args():
    """Verify first 4 integer parameters pass correctly via RCX, RDX, R8, R9 registers."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f06_reg4")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let sum4 = ffi.bind(lib, "sum_8_ints", "i64", ["i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64"])
let res = sum4(10, 20, 30, 40, 0, 0, 0, 0)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "100")


def test_f06_stack_spill_eight_args():
    """Verify 8 integer parameters spill to shadow stack beyond 4th register correctly."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f06_spill8")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let sum8 = ffi.bind(lib, "sum_8_ints", "i64", ["i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64"])
let res = sum8(1, 2, 3, 4, 5, 6, 7, 8)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "36")


def test_f06_float_in_xmm_registers():
    """Verify floating point parameters pass in XMM0..XMM3 registers."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f06_xmm")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let mul = ffi.bind(lib, "multiply_f64", "f64", ["f64", "f64"])
print(mul(3.5, 2.0))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "7")


def test_f06_mixed_int_and_float_args():
    """Verify thunk correctly handles mixed register sets (integer and float)."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "mixed.c"
        c_src.write_text("""
__declspec(dllexport) double mix_calc(int a, double b, int c, double d) {
    return (a + c) * (b + d);
}
""", encoding="utf-8")
        dll = sb / "mixed.dll"
        from tests.e2e.common.c_compiler import compile_shared_library
        compile_shared_library(c_src, dll, target="x86_64-windows")

        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let mix = ffi.bind(lib, "mix_calc", "f64", ["i32", "f64", "i32", "f64"])
print(mix(2, 1.5, 3, 2.5))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "20")  # (2+3) * (1.5+2.5) = 5 * 4 = 20


def test_f06_return_value_in_rax_and_xmm0():
    """Verify 64-bit integers return via RAX and double precision floats via XMM0."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f06_ret")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let mul = ffi.bind(lib, "multiply_f64", "f64", ["f64", "f64"])
print(add(9000000000, 1000000000))
print(mul(1.25, 8.0))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "10000000000")
        assert_stdout_contains(out, "10")
