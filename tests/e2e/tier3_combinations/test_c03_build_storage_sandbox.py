"""Tier 3 - Combination 03: mellow build + Sandboxed Storage/Filesystem (M4 + Storage)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import MELLOW_EXE, is_m4_build_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C03"
MILESTONE = Milestone.M4


def test_c03_compiled_app_storage_and_filesystem():
    """Verify application compiled with mellow build successfully executes storage & file ops."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "storage_app.mellow"
        src.write_text("""
storage_dir("app_data")
file_write("app_data/config.txt", "port=8080\\n")
let c = file_read("app_data/config.txt")
print("read config: " + c)
""", encoding="utf-8")
        out_exe = sb / "storage_app.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, out_run, _, _ = run_command([out_exe], cwd=sb)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "read config: port=8080")
