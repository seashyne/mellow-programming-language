"""Tier 3 - Combination 07: mellow export + Host Threading Concurrency (M3 + Host)."""

from __future__ import annotations

import ctypes
import threading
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

FEATURE_ID = "C07"
MILESTONE = Milestone.M3


def test_c07_threaded_host_invocations():
    """Verify exported DLL functions can be invoked concurrently from multiple host threads."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "pure_calc.mellow"
        src.write_text("""
export def compute(n: i64): i64:
    return n * 2 + 1
""", encoding="utf-8")
        out_dll = sb / "pure_calc.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.compute.argtypes = [ctypes.c_int64]
            lib.compute.restype = ctypes.c_int64

            results = [0] * 8

            def worker(idx):
                results[idx] = lib.compute(idx)

            threads = [threading.Thread(target=worker, args=(i,)) for i in range(8)]
            for t in threads:
                t.start()
            for t in threads:
                t.join()

            for i in range(8):
                assert results[i] == i * 2 + 1
        finally:
            unload_dll(lib._handle)
