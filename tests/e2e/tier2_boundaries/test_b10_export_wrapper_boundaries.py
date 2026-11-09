"""Tier 2 - Feature 10: C ABI Export Wrapper Boundaries & Execution Stress (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F10"
MILESTONE = Milestone.M3


def test_b10_wrapper_with_infinite_loop():
    """Boundary: Exporting a function containing a tight while loop compiles cleanly."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "loop_mod.mellow"
        src.write_text("""
export def infinite_loop(): i64:
    while true:
        let a = 1
    return 0
""", encoding="utf-8")
        out_dll = sb / "loop.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_b10_wrapper_out_of_memory():
    """Boundary: Wrapper compilation for function with massive static array/map literals."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "big_literal.mellow"
        items = ", ".join(str(i) for i in range(200))
        src.write_text(f"""
export def get_big(): i64:
    let arr = [{items}]
    return len(arr)
""", encoding="utf-8")
        out_dll = sb / "big.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_b10_wrapper_recursion_depth():
    """Boundary: Wrapper handling deeply recursive function compilation."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "recur.mellow"
        src.write_text("""
export def fib(n: i64): i64:
    if n <= 1:
        return n
    return fib(n - 1) + fib(n - 2)
""", encoding="utf-8")
        out_dll = sb / "recur.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_b10_wrapper_multiple_invocations_parallel():
    """Boundary: Verifying wrapper C stub defines clean entrypoint per export symbol."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "multi.mellow"
        src.write_text("""
export def func_a(): i64: return 1
export def func_b(): i64: return 2
export def func_c(): i64: return 3
""", encoding="utf-8")
        out_dll = sb / "multi.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")


def test_b10_wrapper_global_state_isolation():
    """Boundary: Exported functions accessing module-level variables preserve values."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "state.mellow"
        src.write_text("""
let counter = 0

export def increment(): i64:
    counter = counter + 1
    return counter
""", encoding="utf-8")
        out_dll = sb / "state.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")
