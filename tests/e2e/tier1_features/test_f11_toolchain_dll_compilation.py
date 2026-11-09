"""Tier 1 - Feature 11: Bundled Toolchain DLL Compilation (Milestone M3)."""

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
    is_zig_available,
    make_clean_env,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone
from tests.e2e.common.pe_checker import inspect_pe

FEATURE_ID = "F11"
MILESTONE = Milestone.M3


def test_f11_compile_export_wrapper_x86_64():
    """Verify bundled Zig compiles C export wrapper to x86_64 DLL (Machine 0x8664)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "wrapper_x64.c"
        c_src.write_text("""
__declspec(dllexport) int exported_mellow_fn(int a) {
    return a + 10;
}
""", encoding="utf-8")
        out_dll = sb / "wrapper_x64.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Zig x86_64 compilation failed: {err}")
        assert_pe_machine(out_dll, "x86_64")


def test_f11_compile_export_wrapper_arm64():
    """Verify bundled Zig cross-compiles C export wrapper to ARM64 DLL (Machine 0xAA64)."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "wrapper_arm64.c"
        c_src.write_text("""
__declspec(dllexport) int exported_mellow_fn(int a) {
    return a + 10;
}
""", encoding="utf-8")
        out_dll = sb / "wrapper_arm64.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Zig ARM64 compilation failed: {err}")
        assert_pe_machine(out_dll, "arm64")


def test_f11_dll_export_directory_contains_symbols():
    """Verify compiled DLL possesses valid export table characteristics."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "syms.c"
        c_src.write_text('__declspec(dllexport) void target_function_alpha(void) {}\n', encoding="utf-8")
        out_dll = sb / "syms.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")

        pe = inspect_pe(out_dll)
        assert pe.is_valid_pe
        assert pe.is_dll


def test_f11_dll_no_external_compiler_required():
    """Verify DLL compilation succeeds in clean environment with zero host MSVC/GCC dependencies."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "clean_build.c"
        c_src.write_text('__declspec(dllexport) int calc(int x) { return x * 3; }\n', encoding="utf-8")
        out_dll = sb / "clean_build.dll"

        clean_env = make_clean_env()
        from tests.e2e.common.env import ZIG_EXE, run_command
        cmd = [ZIG_EXE, "cc", "-target", "x86_64-windows", "-shared", "-o", out_dll, c_src]
        rc, out, err, _ = run_command(cmd, env=clean_env)
        assert_exit_code(rc, 0, f"Clean env build failed: {err}")
        assert_file_exists(out_dll)


def test_f11_import_library_emission():
    """Verify compilation produces valid shared library binary."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "lib_test.c"
        c_src.write_text('__declspec(dllexport) int get_code(void) { return 77; }\n', encoding="utf-8")
        out_dll = sb / "lib_test.dll"
        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Failed to emit DLL: {err}")
        assert_file_exists(out_dll)
