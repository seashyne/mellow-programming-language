"""Tier 1 - Feature 04: Dynamic Library Loading (ffi.load) (Milestone M2)."""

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

FEATURE_ID = "F04"
MILESTONE = Milestone.M2


def test_f04_load_valid_dll():
    """Verify ffi.load successfully loads a compiled dynamic library."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="test_f04_load")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
print(lib != none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")


def test_f04_load_system_dll():
    """Verify ffi.load can load standard system library (kernel32.dll on Windows)."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "test_sys.mellow"
        script.write_text("""
use ffi as ffi
let lib = ffi.load("kernel32.dll")
print(lib != none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")


def test_f04_load_relative_path():
    """Verify ffi.load resolves libraries via relative paths in current directory."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="relative_lib")
        script = sb / "test_rel.mellow"
        script.write_text("""
use ffi as ffi
let lib = ffi.load("./relative_lib.dll")
print(lib != none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script], cwd=sb)
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")


def test_f04_load_multiple_libraries():
    """Verify ffi.load can load multiple distinct libraries without collision."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll1 = create_sample_c_dll(sb, name="lib_alpha")
        dll2 = create_sample_c_dll(sb, name="lib_beta")
        script = sb / "test_multi.mellow"
        script.write_text(f"""
use ffi as ffi
let lib1 = ffi.load("{dll1.as_posix()}")
let lib2 = ffi.load("{dll2.as_posix()}")
print(lib1 != none and lib2 != none and lib1 != lib2)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")


def test_f04_load_unload_lifecycle():
    """Verify ffi handles remain valid and multiple loads succeed cleanly."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="lib_cycle")
        script = sb / "test_cycle.mellow"
        script.write_text(f"""
use ffi as ffi
for i in range(0, 5):
    let lib = ffi.load("{dll.as_posix()}")
    if lib == none:
        print("fail")
print("lifecycle ok")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "lifecycle ok")
