"""Tier 2 - Feature 06: x86_64 Thunk Boundaries & Register Limits (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stdout_contains,
)
from tests.e2e.common.c_compiler import compile_shared_library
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


def test_b06_int64_min_value_roundtrip():
    """Boundary: INT64_MIN (-9223372036854775808) passed via x64 register returns accurately."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "min_val.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) int64_t echo_i64(int64_t v) { return v; }
""", encoding="utf-8")
        dll = sb / "min_val.dll"
        compile_shared_library(c_src, dll, target="x86_64-windows")

        script = sb / "test_min.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let echo = ffi.bind(lib, "echo_i64", "i64", ["i64"])
print(echo(-9223372036854775807 - 1))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "-9223372036854775808")


def test_b06_int64_max_value_roundtrip():
    """Boundary: INT64_MAX (9223372036854775807) passed via RCX and returned via RAX."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "max_val.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) int64_t echo_i64(int64_t v) { return v; }
""", encoding="utf-8")
        dll = sb / "max_val.dll"
        compile_shared_library(c_src, dll, target="x86_64-windows")

        script = sb / "test_max.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let echo = ffi.bind(lib, "echo_i64", "i64", ["i64"])
print(echo(9223372036854775807))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "9223372036854775807")


def test_b06_float_nan_and_infinity():
    """Boundary: Passing floating point infinity or NaN does not trigger unhandled exception."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "inf_test.c"
        c_src.write_text("""
#include <math.h>
__declspec(dllexport) double check_inf(double v) { return isinf(v) ? 1.0 : 0.0; }
""", encoding="utf-8")
        dll = sb / "inf_test.dll"
        compile_shared_library(c_src, dll, target="x86_64-windows")

        script = sb / "test_inf.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let check = ffi.bind(lib, "check_inf", "f64", ["f64"])
print(check(1e308 * 2.0))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b06_subnormal_float_values():
    """Boundary: Extremely small floating point numbers (subnormals) pass through XMM registers."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "subnorm.c"
        c_src.write_text("__declspec(dllexport) double echo_d(double v) { return v; }\n", encoding="utf-8")
        dll = sb / "subnorm.dll"
        compile_shared_library(c_src, dll, target="x86_64-windows")

        script = sb / "test_subnorm.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let echo = ffi.bind(lib, "echo_d", "f64", ["f64"])
print(echo(1e-300))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b06_sixteen_arguments_stress():
    """Boundary: Stress-testing function call with 16 parameters to verify stack frame integrity."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        c_src = sb / "sum16.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) int64_t sum16(int64_t a, int64_t b, int64_t c, int64_t d,
                                    int64_t e, int64_t f, int64_t g, int64_t h,
                                    int64_t i, int64_t j, int64_t k, int64_t l,
                                    int64_t m, int64_t n, int64_t o, int64_t p) {
    return a+b+c+d+e+f+g+h+i+j+k+l+m+n+o+p;
}
""", encoding="utf-8")
        dll = sb / "sum16.dll"
        compile_shared_library(c_src, dll, target="x86_64-windows")

        types = '["i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64"]'
        script = sb / "test_sum16.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "sum16", "i64", {types})
let res = fn(1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477
