"""Tier 3 - Combination 02: FFI Memory Pointer Roundtripping (M2 + Memory)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C02"
MILESTONE = Milestone.M2


def test_c02_pointer_lifecycle_and_dereference():
    """Verify pointer obtained from C function can be passed into another C function."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="ptr_test")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let get_ptr = ffi.bind(lib, "get_token_ptr", "ptr", [])
let read_tok = ffi.bind(lib, "read_token", "i32", ["ptr"])

let p = get_ptr()
let val = read_tok(p)
print(val == 305419896)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "true")
