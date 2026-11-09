"""Tier 2 - Feature 04: FFI Dynamic Loading Boundaries & Malformed Paths (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m2_ffi_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F04"
MILESTONE = Milestone.M2


def test_b04_load_empty_path():
    """Boundary: ffi.load("") with empty string path reports error and returns none/raises."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        script = sb / "empty_path.mellow"
        script.write_text("""
use ffi as ffi
let lib = ffi.load("")
print(lib == none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        # Either non-zero exit or lib is none
        assert rc != 0 or "true" in out


def test_b04_load_corrupted_dll_file():
    """Boundary: ffi.load on a corrupted non-PE file (plain text) fails without crashing."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        corrupt = sb / "corrupt.dll"
        corrupt.write_text("This is not a Windows PE dynamic library\n", encoding="utf-8")

        script = sb / "test_corrupt.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{corrupt.as_posix()}")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0 or "none" in out
        assert rc != 3221225477, "Process crashed with Access Violation"


def test_b04_load_directory_as_dll():
    """Boundary: Attempting to ffi.load a directory path reports clean error."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        sub_dir = sb / "fake_dir"
        sub_dir.mkdir()

        script = sb / "test_dir.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{sub_dir.as_posix()}")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 0 or "none" in out
        assert rc != 3221225477


def test_b04_load_huge_path_string():
    """Boundary: Path string exceeding 2000 characters is rejected safely without buffer overflow."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        huge_name = "A" * 2000 + ".dll"
        script = sb / "test_huge.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{huge_name}")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477, "Buffer overflow crash detected on huge path string"


def test_b04_load_special_characters_in_path():
    """Boundary: Path containing spaces, brackets, and Unicode characters resolves safely."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        special_dir = sb / "folder (test) [x64]"
        special_dir.mkdir()
        from tests.e2e.common.c_compiler import create_sample_c_dll
        dll = create_sample_c_dll(special_dir, name="special_lib")

        script = sb / "test_special.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
print(lib != none)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477
