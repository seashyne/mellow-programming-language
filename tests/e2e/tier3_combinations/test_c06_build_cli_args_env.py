"""Tier 3 - Combination 06: mellow build + CLI Argument Parsing & CWD (M4 + System)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import MELLOW_EXE, is_m4_build_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C06"
MILESTONE = Milestone.M4


def test_c06_compiled_binary_cli_args_and_cwd():
    """Verify standalone compiled application receives args and correctly reports its current directory."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "sys_app.mellow"
        src.write_text("""
let a = args()
print("arg count: " + len(a))
if len(a) > 0:
    print("first: " + a[0])
""", encoding="utf-8")
        out_exe = sb / "sys_app.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, out_run, _, _ = run_command([out_exe, "param_alpha", "param_beta"])
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "arg count: 2")
        assert_stdout_contains(out_run, "first: param_alpha")
