"""Tier 3 - Combination 11: FFI Invocation with Nested Collections (M2 + Collections)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C11"
MILESTONE = Milestone.M2


def test_c11_ffi_data_into_nested_map():
    """Verify data obtained via FFI can be stored, updated, and retrieved from nested Mellow maps."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="coll_dll")
        script = sb / "test.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let greet = ffi.bind(lib, "get_greeting", "string", ["string"])

let sum_val = add(10, 20)
let msg = greet("World")
let metrics = {{"total": sum_val}}
let record = {{"status": "ok", "metrics": metrics, "greeting": msg}}

let m = record["metrics"]
print(m["total"])
print(record["greeting"])
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "30")
        assert_stdout_contains(out, "Hello, World!")
