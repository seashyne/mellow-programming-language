"""Tier 4 - Application 06: Dual-Target Cross-Compilation Release Distribution Pipeline."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_file_exists, assert_pe_machine
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "APP06"
MILESTONE = Milestone.M4


def test_app06_dual_target_release_packaging_matrix():
    """Verify automated build matrix emitting both x86_64 and ARM64 binary distributions."""
    if not is_m4_build_available() or not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3 (export) and Milestone M4 (build)")

    with temporary_sandbox() as sb:
        dist_dir = sb / "dist"
        dist_dir.mkdir()

        src = sb / "app.mellow"
        src.write_text("""
export def get_version(): i64:
    return 2910

print("Distribution App Ready")
""", encoding="utf-8")

        # 1. Compile x86_64 standalone executable
        exe_x64 = dist_dir / "mellow_app_x86_64.exe"
        rc1, _, err1, _ = run_command([MELLOW_EXE, "build", src, "-o", exe_x64, "--target", "x86_64"])
        assert_exit_code(rc1, 0, f"x86_64 build failed: {err1}")

        # 2. Compile ARM64 standalone executable
        exe_arm64 = dist_dir / "mellow_app_arm64.exe"
        rc2, _, err2, _ = run_command([MELLOW_EXE, "build", src, "-o", exe_arm64, "--target", "arm64"])
        assert_exit_code(rc2, 0, f"ARM64 build failed: {err2}")

        # 3. Export x86_64 C ABI DLL
        dll_x64 = dist_dir / "mellow_lib_x86_64.dll"
        rc3, _, err3, _ = run_command([MELLOW_EXE, "export", src, "-o", dll_x64, "--target", "x86_64"])
        assert_exit_code(rc3, 0, f"x86_64 export failed: {err3}")

        # 4. Export ARM64 C ABI DLL
        dll_arm64 = dist_dir / "mellow_lib_arm64.dll"
        rc4, _, err4, _ = run_command([MELLOW_EXE, "export", src, "-o", dll_arm64, "--target", "arm64"])
        assert_exit_code(rc4, 0, f"ARM64 export failed: {err4}")

        # Verify all 4 PE binaries exist with exact architecture headers
        assert_pe_machine(exe_x64, "x86_64")
        assert_pe_machine(exe_arm64, "arm64")
        assert_pe_machine(dll_x64, "x86_64")
        assert_pe_machine(dll_arm64, "arm64")
