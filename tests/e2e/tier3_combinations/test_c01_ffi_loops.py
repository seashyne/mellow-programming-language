"""Tier 3 - Combination 01: FFI Dynamic Calls Inside Loops (M2 + Core Loops)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C01"
MILESTONE = Milestone.M2


def test_c01_ffi_repeated_calls_in_for_loop():
    """Verify invoking bound C function inside for-loop 100 times executes without state or stack corruption."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="loop_test")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let total = 0
for i in range(0, 100):
    total = add(total, 1)
print(total)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "100")
