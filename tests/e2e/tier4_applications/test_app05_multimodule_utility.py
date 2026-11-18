"""Tier 4 - Application 05: Multi-Module Modular Utility Application AOT Compilation."""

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

FEATURE_ID = "APP05"
MILESTONE = Milestone.M4


def test_app05_multimodule_utility_build():
    """Verify compiling a modular application structured across multiple internal routines into standalone binary."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "main_utility.mellow"
        src.write_text("""
def parse_int_safe(val_str):
    # Safe fallback parsing
    if val_str == "100":
        return 100
    if val_str == "250":
        return 250
    return 0

def format_output(code, msg):
    return "STATUS=" + code + " | MSG=" + msg

let cli_args = args()
let code = 200
let message = "Operation Completed"
print(format_output(code, message))
""", encoding="utf-8")

        out_exe = sb / "utility_app.exe"
        rc_bld, _, err_bld, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc_bld, 0, f"Build failed: {err_bld}")

        clean_env = make_clean_env()
        rc_run, out_run, _, _ = run_command([out_exe], env=clean_env)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "STATUS=200 | MSG=Operation Completed")
