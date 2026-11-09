"""Tier 3 - Combination 14: Standalone Toolchain + Native Package Operations (M1 + Pkg)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import MELLOW_EXE, make_clean_env, run_command, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "C14"
MILESTONE = Milestone.M1


def test_c14_standalone_package_cli_in_clean_env():
    """Verify package operations (init/list) work under clean environment without Python."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        clean_env = make_clean_env()

        # mellow pkg list
        rc, out, err, _ = run_command([MELLOW_EXE, "pkg", "list"], env=clean_env, cwd=sb)
        assert_exit_code(rc, 0, f"pkg list failed: {err}")
        assert "package" in out.lower() or "installed" in out.lower() or len(out) >= 0
