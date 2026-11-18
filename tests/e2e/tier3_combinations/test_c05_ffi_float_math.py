"""Tier 3 - Combination 05: FFI + Floating Point Math & Precision (M2 + Math)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import create_sample_c_dll
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C05"
MILESTONE = Milestone.M2


def test_c05_ffi_float_precision_interop():
    """Verify IEEE-754 double precision floats preserve accuracy across Mellow and C FFI."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        dll = create_sample_c_dll(sb, name="math_dll")
        script = sb / "test_math.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{dll.as_posix()}")
let mul = ffi.bind(lib, "multiply_f64", "f64", ["f64", "f64"])

# 0.125 * 8.0 = 1.0 exactly
let r1 = mul(0.125, 8.0)
let r2 = sqrt(r1 * 16.0)
print(r2)
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "4")
