"""Tier 3 - Combination 13: mellow export + Exact Money & Ledger (M3 + Finance)."""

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

FEATURE_ID = "C13"
MILESTONE = Milestone.M3


def test_c13_exported_dll_wrapping_money_math():
    """Verify C ABI exported DLL can encapsulate exact Mellow money operations."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "finance_lib.mellow"
        src.write_text("""
export def compute_net_cents(gross_cents: i64, fee_cents: i64): i64:
    let gross = money(str(gross_cents), "USD")
    let fee = money(str(fee_cents), "USD")
    let net = money_sub(gross, fee)
    return money_amount(net)
""", encoding="utf-8")
        out_dll = sb / "finance_lib.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.compute_net_cents.argtypes = [ctypes.c_int64, ctypes.c_int64]
            lib.compute_net_cents.restype = ctypes.c_int64
            res = lib.compute_net_cents(10000, 250)
            assert res == 9750
        finally:
            unload_dll(lib._handle)
