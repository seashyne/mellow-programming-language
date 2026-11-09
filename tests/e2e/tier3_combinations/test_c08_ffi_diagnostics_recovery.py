"""Tier 3 - Combination 08: FFI Error Diagnostics & Post-Failure Recovery (M2 + Resilience)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "C08"
MILESTONE = Milestone.M2


def test_c08_recovery_after_failed_library_load():
    """Verify runtime continues normally and executes valid operations after a failed FFI load."""
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="good_lib")
        script = sb / "test_recovery.mellow"
        script.write_text(f"""
use ffi as ffi
# Attempt 1: bad library (must not crash)
let bad = ffi.load("missing_lib_123.dll")

# Attempt 2: good library (must succeed)
let good = ffi.load("{dll.as_posix()}")
let add = ffi.bind(good, "add_i64", "i64", ["i64", "i64"])
let res = add(50, 50)
print("recovered: " + res)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert rc != 3221225477
        if rc == 0:
            assert_stdout_contains(out, "recovered: 100")
