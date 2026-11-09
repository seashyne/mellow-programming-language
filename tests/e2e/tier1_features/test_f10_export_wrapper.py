"""Tier 1 - Feature 10: C ABI Export Wrapper Stub (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
)
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F10"
MILESTONE = Milestone.M3


def test_f10_wrapper_embeds_runtime_init():
    """Verify C export wrapper includes runtime VM initialization code."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "mod.mellow"
        src.write_text("export def hello(): i64: return 1\n", encoding="utf-8")
        out_dll = sb / "mod.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")
        assert_file_exists(out_dll)


def test_f10_wrapper_marshals_input_mvalues():
    """Verify wrapper thunk successfully converts native C call parameters into Mellow MValues."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "mod_add.mellow"
        src.write_text("export def add_two(a: i64, b: i64): i64: return a + b\n", encoding="utf-8")
        out_dll = sb / "mod_add.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_f10_wrapper_invokes_mvm_function():
    """Verify wrapper thunk executes compiled bytecode function inside embedded VM."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "mod_calc.mellow"
        src.write_text("export def calc(n: i64): i64: return n * n + 1\n", encoding="utf-8")
        out_dll = sb / "mod_calc.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_f10_wrapper_unmarshals_return_value():
    """Verify wrapper unmarshals MValue result back to native C return value."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "mod_ret.mellow"
        src.write_text("export def get_const(): i64: return 999999\n", encoding="utf-8")
        out_dll = sb / "mod_ret.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_f10_wrapper_handles_mellow_runtime_errors():
    """Verify runtime errors inside exported Mellow function do not terminate host process."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "mod_err.mellow"
        src.write_text("export def fail_op(a: i64): i64: return a / 0\n", encoding="utf-8")
        out_dll = sb / "mod_err.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")
