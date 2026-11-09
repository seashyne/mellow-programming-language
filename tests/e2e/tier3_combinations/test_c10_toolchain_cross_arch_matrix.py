"""Tier 3 - Combination 10: Toolchain Cross-Architecture Matrix (M1 + Zig Matrix)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_pe_machine
from tests.e2e.common.c_compiler import compile_executable, compile_shared_library
from tests.e2e.common.env import is_zig_available, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "C10"
MILESTONE = Milestone.M1


def test_c10_cross_architecture_matrix_compilation():
    """Verify bundled Zig cross-compiles both executables and DLLs for x86_64 and ARM64 in single pass."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "matrix.c"
        c_src.write_text("""
#include <stdio.h>
__declspec(dllexport) int get_num(void) { return 42; }
int main(void) { printf("42\\n"); return 0; }
""", encoding="utf-8")

        x64_exe = sb / "matrix_x64.exe"
        arm_exe = sb / "matrix_arm.exe"
        x64_dll = sb / "matrix_x64.dll"
        arm_dll = sb / "matrix_arm.dll"

        rc1, _, _ = compile_executable(c_src, x64_exe, target="x86_64-windows")
        rc2, _, _ = compile_executable(c_src, arm_exe, target="aarch64-windows")
        rc3, _, _ = compile_shared_library(c_src, x64_dll, target="x86_64-windows")
        rc4, _, _ = compile_shared_library(c_src, arm_dll, target="aarch64-windows")

        assert_exit_code(rc1, 0)
        assert_exit_code(rc2, 0)
        assert_exit_code(rc3, 0)
        assert_exit_code(rc4, 0)

        assert_pe_machine(x64_exe, "x86_64")
        assert_pe_machine(arm_exe, "arm64")
        assert_pe_machine(x64_dll, "x86_64")
        assert_pe_machine(arm_dll, "arm64")
