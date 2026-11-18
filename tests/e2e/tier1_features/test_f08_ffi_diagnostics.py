"""Tier 1 - Feature 08: FFI Error Diagnostics (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stderr_contains,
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

FEATURE_ID = "F08"
MILESTONE = Milestone.M2


def test_f08_missing_library_diagnostic():
    """Verify loading non-existent library outputs actionable error and avoids crashing process."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "test_missing_lib.mellow"
        script.write_text("""
use ffi as ffi
let lib = ffi.load("non_existent_library_987654.dll")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected non-zero exit code on missing library"
        # Must not crash with Windows error 0xC0000005 (Access Violation)
        assert rc != 3221225477, "Process crashed with Access Violation (0xC0000005)"
        assert "non_existent_library" in (out + err).lower() or "error" in (out + err).lower()


def test_f08_missing_symbol_diagnostic():
    """Verify binding non-existent export symbol produces clear error diagnostic without crashing."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_test_sym")
        script = sb / "test_missing_sym.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "non_existent_function_abc", "void", [])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected non-zero exit code on missing symbol"
        assert rc != 3221225477, "Process crashed with Access Violation (0xC0000005)"
        assert "symbol" in (out + err).lower() or "non_existent" in (out + err).lower() or "error" in (out + err).lower()


def test_f08_type_descriptor_mismatch():
    """Verify binding with unsupported type descriptor reports syntax/runtime error."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_test_type")
        script = sb / "test_bad_type.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "add_i64", "unsupported_bogus_type", ["i64", "i64"])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected error on invalid type descriptor"


def test_f08_arity_mismatch_at_call():
    """Verify calling bound FFI function with mismatched argument count reports error cleanly."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_test_arity")
        script = sb / "test_arity.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
add(10) # Missing second argument
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected error on argument arity mismatch"


def test_f08_null_pointer_safety():
    """Verify passing null/none to pointer or string arguments is handled safely."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_test_null")
        script = sb / "test_null.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let greet = ffi.bind(lib, "get_greeting", "string", ["string"])
print(greet(none))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        # The C function handles NULL by returning "Hello, World!"
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert "Hello, World!" in out
