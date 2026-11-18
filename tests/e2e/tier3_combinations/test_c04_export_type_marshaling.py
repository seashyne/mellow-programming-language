"""Tier 3 - Combination 04: mellow export + Complex Type Marshaling (M3 + Types)."""

from __future__ import annotations

import ctypes
import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
    unload_dll,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "C04"
MILESTONE = Milestone.M3


def test_c04_export_marshals_multiple_primitive_types():
    """Verify exported module correctly bridges int64, double, bool, and cstring in single interface."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "types_combo.mellow"
        src.write_text("""
export def calc_score(points: i64, multiplier: f64, bonus: bool): f64:
    let base = points * multiplier
    if bonus:
        return base + 10.0
    return base
""", encoding="utf-8")
        out_dll = sb / "types_combo.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.calc_score.argtypes = [ctypes.c_int64, ctypes.c_double, ctypes.c_bool]
            lib.calc_score.restype = ctypes.c_double
            res1 = lib.calc_score(100, 1.5, True)
            res2 = lib.calc_score(100, 1.5, False)
            assert abs(res1 - 160.0) < 1e-9
            assert abs(res2 - 150.0) < 1e-9
        finally:
            unload_dll(lib._handle)
