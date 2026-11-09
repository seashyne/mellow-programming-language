"""Tier 3 - Combination 09: mellow build & mellow export Coexistence (M3 + M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_file_exists
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "C09"
MILESTONE = Milestone.M4


def test_c09_same_source_both_built_and_exported():
    """Verify a module with both top-level execution code and exported functions can be built and exported."""
    if not is_m3_export_available() or not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M3 (export) and Milestone M4 (build)")

    with temporary_sandbox() as sb:
        src = sb / "dual_module.mellow"
        src.write_text("""
export def get_secret(): i64:
    return 777

print("module executed")
""", encoding="utf-8")

        out_exe = sb / "dual_app.exe"
        out_dll = sb / "dual_lib.dll"

        # Build standalone executable
        rc1, _, err1, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc1, 0, f"Build failed: {err1}")
        assert_file_exists(out_exe)

        # Export shared library
        rc2, _, err2, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc2, 0, f"Export failed: {err2}")
        assert_file_exists(out_dll)
