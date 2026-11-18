"""Tier 4 - Application 03: External C Host Embedding Exported Mellow Analytics Engine."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import compile_executable
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "APP03"
MILESTONE = Milestone.M3


def test_app03_c_host_invoking_exported_analytics():
    """Verify external C application embedding exported Mellow module for financial analytics."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "analytics.mellow"
        mellow_src.write_text("""
export def compound_interest(principal: f64, rate: f64, periods: i64): f64:
    let acc = principal
    let i = 0
    while i < periods:
        acc = acc * (1.0 + rate)
        i = i + 1
    return acc

export def analyze_portfolio(stock_val: i64, bond_val: i64): i64:
    return stock_val + bond_val
""", encoding="utf-8")

        out_dll = sb / "analytics.dll"
        out_h = sb / "analytics.h"

        rc_exp, _, err_exp, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", out_dll, "--header", out_h])
        assert_exit_code(rc_exp, 0, f"Export failed: {err_exp}")

        # Author host C program
        host_c = sb / "main_analytics.c"
        host_c.write_text(f"""
#include <stdio.h>
#include "{out_h.name}"

int main(void) {{
    int64_t total = analyze_portfolio(75000, 25000);
    double future = compound_interest(1000.0, 0.10, 2);
    printf("TOTAL_PORTFOLIO=%lld\\n", total);
    printf("COMPOUND_VAL=%.2f\\n", future);
    return 0;
}}
""", encoding="utf-8")

        host_exe = sb / "main_analytics.exe"
        rc_c, _, err_c = compile_executable(
            host_c,
            host_exe,
            include_dirs=[sb],
            link_libraries=[out_dll],
        )
        assert_exit_code(rc_c, 0, f"Host compile failed: {err_c}")

        rc_run, out_run, _, _ = run_command([host_exe], cwd=sb)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "TOTAL_PORTFOLIO=100000")
        assert_stdout_contains(out_run, "COMPOUND_VAL=1210.00")
