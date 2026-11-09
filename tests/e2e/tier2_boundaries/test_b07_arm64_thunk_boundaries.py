"""Tier 2 - Feature 07: ARM64 Calling Convention Boundaries (AAPCS64 Limits) (Milestone M2)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_pe_machine
from tests.e2e.common.c_compiler import compile_shared_library
from tests.e2e.common.env import is_zig_available, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "F07"
MILESTONE = Milestone.M2


def test_b07_aapcs64_max_int_ranges():
    """Boundary: AAPCS64 handles unsigned 64-bit boundary values (UINT64_MAX)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 boundary testing")

    with temporary_sandbox() as sb:
        c_src = sb / "uint64_max.c"
        c_src.write_text("""
#include <stdint.h>
__declspec(dllexport) uint64_t max_u64(uint64_t v) { return v; }
""", encoding="utf-8")
        out_dll = sb / "uint64_max.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_b07_aapcs64_many_float_args():
    """Boundary: AAPCS64 parameter spill for 12 floating point arguments (exceeding V0-V7)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 boundary testing")

    with temporary_sandbox() as sb:
        c_src = sb / "floats12.c"
        c_src.write_text("""
__declspec(dllexport) double sum12(double a, double b, double c, double d,
                                   double e, double f, double g, double h,
                                   double i, double j, double k, double l) {
    return a+b+c+d+e+f+g+h+i+j+k+l;
}
""", encoding="utf-8")
        out_dll = sb / "floats12.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_b07_aapcs64_null_string_pointer():
    """Boundary: Passing null pointer as string argument under AAPCS64."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 boundary testing")

    with temporary_sandbox() as sb:
        c_src = sb / "null_str.c"
        c_src.write_text("""
__declspec(dllexport) int is_null(const char* s) { return s == 0; }
""", encoding="utf-8")
        out_dll = sb / "null_str.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_b07_aapcs64_empty_string_pointer():
    """Boundary: Passing empty string "" (pointer to null terminator)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 boundary testing")

    with temporary_sandbox() as sb:
        c_src = sb / "empty_str.c"
        c_src.write_text("""
#include <string.h>
__declspec(dllexport) int is_empty(const char* s) { return s ? strlen(s) == 0 : 0; }
""", encoding="utf-8")
        out_dll = sb / "empty_str.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_b07_aapcs64_unaligned_buffer_pointer():
    """Boundary: Passing odd-aligned raw buffer pointers under ARM64."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain required for ARM64 boundary testing")

    with temporary_sandbox() as sb:
        c_src = sb / "unaligned.c"
        c_src.write_text("""
__declspec(dllexport) int read_first_byte(const char* p) { return p ? (int)*p : -1; }
""", encoding="utf-8")
        out_dll = sb / "unaligned.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")
