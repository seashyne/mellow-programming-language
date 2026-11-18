"""Tier 1 - Feature 05: C ABI Symbol Binding (ffi.bind) (Milestone M2)."""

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

FEATURE_ID = "F05"
MILESTONE = Milestone.M2


def test_f05_bind_integer_arithmetic():
    """Verify ffi.bind resolves exported function and performs 64-bit integer addition."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f05_int")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let res = add(100, 250)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "350")


def test_f05_bind_float_arithmetic():
    """Verify ffi.bind handles floating point arguments and return values."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f05_float")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let mul = ffi.bind(lib, "multiply_f64", "f64", ["f64", "f64"])
let res = mul(2.5, 4.0)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "10")


def test_f05_bind_boolean_function():
    """Verify ffi.bind correctly marshals boolean return types."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f05_bool")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let is_pos = ffi.bind(lib, "is_positive_i32", "bool", ["i32"])
print(is_pos(10))
print(is_pos(-5))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")
        assert_stdout_contains(out, "false")


def test_f05_bind_string_parameter():
    """Verify ffi.bind marshals null-terminated C strings."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f05_str")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let greet = ffi.bind(lib, "get_greeting", "string", ["string"])
print(greet("MellowUser"))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "Hello, MellowUser!")


def test_f05_bind_pointer_roundtrip():
    """Verify ffi.bind passes opaque native pointers across boundaries."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f05_ptr")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let get_ptr = ffi.bind(lib, "get_token_ptr", "ptr", [])
let read_tok = ffi.bind(lib, "read_token", "i32", ["ptr"])
let p = get_ptr()
let val = read_tok(p)
print(val)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "305419896")  # 0x12345678 in decimal
