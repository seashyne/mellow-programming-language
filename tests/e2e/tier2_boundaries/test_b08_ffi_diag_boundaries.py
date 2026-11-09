"""Tier 2 - Feature 08: FFI Diagnostics Boundaries & Error Resilience (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m2_ffi_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F08"
MILESTONE = Milestone.M2


def test_b08_crash_resilience_null_deref():
    """Boundary: C function that encounters NULL check returns error without terminating runtime."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="null_deref_lib")
        script = sb / "test_null_deref.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let read_tok = ffi.bind(lib, "read_token", "i32", ["ptr"])
let res = read_tok(none)
print(res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477, "Process crashed with Access Violation"


def test_b08_error_message_non_empty():
    """Boundary: Verifying that diagnostic messages produced on error are non-empty."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "bad_lib.mellow"
        script.write_text("""
use ffi as ffi
ffi.load("completely_fake_lib_name.dll")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert len(out + err) > 5, "Expected meaningful error message output"


def test_b08_repeated_errors_no_state_corruption():
    """Boundary: Triggering 10 consecutive missing library errors does not exhaust handles."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "loop_errors.mellow"
        script.write_text("""
use ffi as ffi
for i in range(0, 10):
    let lib = ffi.load("missing_lib_" + i + ".dll")
print("resilient")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b08_nested_error_in_loop():
    """Boundary: Symbol resolution error inside a loop terminates loop safely."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="nest_err")
        script = sb / "nest.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let i = 0
while i < 3:
    let fn = ffi.bind(lib, "missing_" + i, "void", [])
    i = i + 1
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b08_type_mismatch_at_invocation():
    """Boundary: Passing incompatible type (e.g. string to int param) reports runtime type error."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="type_err")
        script = sb / "type_err.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
add("not_a_number", 42)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected error on argument type mismatch"
        assert rc != 3221225477
