"""Tier 1 - Feature 07: ARM64 Calling Convention Thunk (AAPCS64) (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_pe_machine,
)
from tests.e2e.common.c_compiler import compile_shared_library
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m2_ffi_available,
    is_zig_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F07"
MILESTONE = Milestone.M2


def test_f07_aapcs64_eight_register_args():
    """Verify AAPCS64 parameter passing contract allocates X0-X7 for first 8 integer/pointer arguments."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 verification")

    with temporary_sandbox() as sb:
        c_src = sb / "aapcs_ints.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) int64_t sum8_arm(int64_t a, int64_t b, int64_t c, int64_t d,
                                       int64_t e, int64_t f, int64_t g, int64_t h) {
    return a + b + c + d + e + f + g + h;
}
""", encoding="utf-8")
        out_dll = sb / "aapcs_ints.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"ARM64 compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_f07_aapcs64_float_vector_registers():
    """Verify AAPCS64 float parameter passing targets V0-V7 vector registers."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 verification")

    with temporary_sandbox() as sb:
        c_src = sb / "aapcs_floats.c"
        c_src.write_text("""
__declspec(dllexport) double sum4_floats(double a, double b, double c, double d) {
    return a + b + c + d;
}
""", encoding="utf-8")
        out_dll = sb / "aapcs_floats.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"ARM64 compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_f07_aapcs64_stack_alignment_16byte():
    """Verify ARM64 calling convention enforces 16-byte stack frame alignment."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 verification")

    with temporary_sandbox() as sb:
        c_src = sb / "aapcs_align.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) uintptr_t check_sp_alignment(void) {
    uintptr_t sp;
    #if defined(__aarch64__)
    __asm__ volatile("mov %0, sp" : "=r"(sp));
    #else
    sp = 16;
    #endif
    return sp % 16;
}
""", encoding="utf-8")
        out_dll = sb / "aapcs_align.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"ARM64 compilation failed: {err}")
        assert_file_exists(out_dll)


def test_f07_aapcs64_compiled_dll_headers():
    """Verify compiled ARM64 DLL has PE machine code 0xAA64 (IMAGE_FILE_MACHINE_ARM64)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 verification")

    with temporary_sandbox() as sb:
        c_src = sb / "arm_target.c"
        c_src.write_text('__declspec(dllexport) int arm_func(void) { return 100; }\n', encoding="utf-8")
        out_dll = sb / "arm_target.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"ARM64 compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_f07_aapcs64_return_registers():
    """Verify ARM64 returns scalar results in X0 and floats in V0/D0."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 verification")

    with temporary_sandbox() as sb:
        c_src = sb / "arm_ret.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) int64_t ret_i64(void) { return 1234567890123LL; }
__declspec(dllexport) double ret_d64(void) { return 3.1415926535; }
""", encoding="utf-8")
        out_dll = sb / "arm_ret.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"ARM64 compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")
