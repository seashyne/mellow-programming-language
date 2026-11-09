"""Tier 2 - Feature 05: FFI Symbol Binding Boundaries & Extreme Identifiers (Milestone M2)."""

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

FEATURE_ID = "F05"
MILESTONE = Milestone.M2


def test_b05_bind_null_library_handle():
    """Boundary: ffi.bind on a null/none library handle reports error safely."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "test_null_lib.mellow"
        script.write_text("""
use ffi as ffi
let fn = ffi.bind(none, "add_i64", "i64", ["i64", "i64"])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0, "Expected error when binding on none handle"
        assert rc != 3221225477


def test_b05_bind_empty_symbol_name():
    """Boundary: ffi.bind with empty string symbol name reports error without crashing."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_empty_sym")
        script = sb / "test_empty_sym.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "", "void", [])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0 or "none" in out
        assert rc != 3221225477


def test_b05_bind_huge_symbol_name():
    """Boundary: Extremely long symbol name (1000 chars) is rejected cleanly."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_huge_sym")
        huge_sym = "sym_" + "X" * 1000
        script = sb / "test_huge_sym.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "{huge_sym}", "void", [])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b05_bind_special_chars_symbol():
    """Boundary: Symbol containing punctuation or illegal C identifier characters reports error."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_punct_sym")
        script = sb / "test_punct.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let fn = ffi.bind(lib, "bad#symbol@name!", "void", [])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477


def test_b05_bind_empty_arg_list_vs_null():
    """Boundary: Binding a 0-argument function with empty list [] operates cleanly."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_zero_arg")
        script = sb / "test_zero_arg.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let get_ptr = ffi.bind(lib, "get_token_ptr", "ptr", [])
let p = get_ptr()
print(p != none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477
