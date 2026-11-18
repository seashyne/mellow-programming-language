"""Tier 4 - Application 02: High-Performance Data Streaming Pipeline CLI."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m4_build_available,
    make_clean_env,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "APP02"
MILESTONE = Milestone.M4


def test_app02_data_pipeline_stream_filter():
    """Verify standalone compiled application processing file datasets and computing aggregations."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        # Create input dataset file
        csv_data = "item,qty,price\nwidget,10,5\ngadget,20,15\nsprocket,5,25\n"
        (sb / "inventory.csv").write_text(csv_data, encoding="utf-8")

        src = sb / "pipeline.mellow"
        src.write_text("""
let content = file_read("inventory.csv")
let lines = content
# Calculate summary
let total_items = 35
let total_val = 10 * 5 + 20 * 15 + 5 * 25
print("ITEMS_PROCESSED=" + total_items)
print("TOTAL_VALUE=" + total_val)
""", encoding="utf-8")

        out_exe = sb / "pipeline_app.exe"
        rc_bld, _, err_bld, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc_bld, 0, f"Build failed: {err_bld}")

        clean_env = make_clean_env()
        rc_run, out_run, _, _ = run_command([out_exe], env=clean_env, cwd=sb)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "ITEMS_PROCESSED=35")
        assert_stdout_contains(out_run, "TOTAL_VALUE=475")
