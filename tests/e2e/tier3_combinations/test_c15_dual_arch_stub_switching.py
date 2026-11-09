"""Tier 3 - Combination 15: Dual-Architecture Stub Header & Machine Switching (M1 + M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_pe_machine
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "C15"
MILESTONE = Milestone.M4


def test_c15_target_flag_switches_pe_machine_and_stub():
    """Verify switching --target between x86_64 and arm64 emits respective 0x8664 and 0xAA64 PE binaries."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "switch.mellow"
        src.write_text('print("stub switch test")\n', encoding="utf-8")
        exe_x64 = sb / "switch_x64.exe"
        exe_arm = sb / "switch_arm.exe"

        rc1, _, err1, _ = run_command([MELLOW_EXE, "build", src, "-o", exe_x64, "--target", "x86_64"])
        rc2, _, err2, _ = run_command([MELLOW_EXE, "build", src, "-o", exe_arm, "--target", "arm64"])

        assert_exit_code(rc1, 0, f"x86_64 build failed: {err1}")
        assert_exit_code(rc2, 0, f"ARM64 build failed: {err2}")

        assert_pe_machine(exe_x64, "x86_64")
        assert_pe_machine(exe_arm, "arm64")
