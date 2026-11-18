"""Tier 1 - Feature 03: Bundled Toolchain Integration (Milestone M1)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_pe_machine,
    assert_stdout_contains,
)
from tests.e2e.common.c_compiler import compile_executable, compile_shared_library
from tests.e2e.common.env import (
    ZIG_EXE,
    is_bundled_zig,
    is_zig_available,
    requires_windows,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone
from tests.e2e.common.pe_checker import inspect_pe

FEATURE_ID = "F03"
MILESTONE = Milestone.M1


def test_f03_zig_executable_version():
    """Verify bundled tools/zig toolchain reports version 0.16.0."""
    if not is_bundled_zig():
        raise unittest.SkipTest("Bundled Zig toolchain not present (using a fallback compiler)")

    rc, stdout, stderr, _ = run_command([ZIG_EXE, "version"])
    assert_exit_code(rc, 0, f"Zig version failed: {stderr}")
    assert_stdout_contains(stdout, "0.16.0")


def test_f03_compile_c_x86_64():
    """Verify bundled Zig compiles standalone C program targeting x86_64-windows."""
    requires_windows()
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "hello_x64.c"
        c_src.write_text('#include <stdio.h>\nint main(void) { printf("x86_64 ok\\n"); return 0; }\n', encoding="utf-8")
        out_exe = sb / "hello_x64.exe"

        rc, stdout, stderr = compile_executable(c_src, out_exe, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Zig x86_64 compilation failed: {stderr}")
        assert_file_exists(out_exe)
        assert_pe_machine(out_exe, "x86_64")

        # Run generated binary
        rc_run, out_run, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "x86_64 ok")


def test_f03_compile_c_arm64():
    """Verify bundled Zig cross-compiles C program targeting aarch64-windows with PE Machine 0xAA64."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "hello_arm64.c"
        c_src.write_text('#include <stdio.h>\nint main(void) { printf("arm64 ok\\n"); return 0; }\n', encoding="utf-8")
        out_exe = sb / "hello_arm64.exe"

        rc, stdout, stderr = compile_executable(c_src, out_exe, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Zig ARM64 cross-compilation failed: {stderr}")
        assert_file_exists(out_exe)
        assert_pe_machine(out_exe, "arm64")


def test_f03_compile_shared_dll_x86_64():
    """Verify bundled Zig compiles shared DLL targeting x86_64-windows with DLL characteristics."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "lib_x64.c"
        c_src.write_text('__declspec(dllexport) int get_answer(void) { return 42; }\n', encoding="utf-8")
        out_dll = sb / "lib_x64.dll"

        rc, stdout, stderr = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Zig x86_64 DLL compilation failed: {stderr}")
        assert_file_exists(out_dll)

        pe = inspect_pe(out_dll)
        assert pe.is_valid_pe
        assert pe.machine_name == "x86_64"
        assert pe.is_dll, "Expected PE characteristics to indicate DLL"


def test_f03_compile_shared_dll_arm64():
    """Verify bundled Zig compiles shared DLL targeting aarch64-windows with DLL characteristics."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "lib_arm64.c"
        c_src.write_text('__declspec(dllexport) int get_answer(void) { return 42; }\n', encoding="utf-8")
        out_dll = sb / "lib_arm64.dll"

        rc, stdout, stderr = compile_shared_library(c_src, out_dll, target="aarch64-windows")
        assert_exit_code(rc, 0, f"Zig ARM64 DLL compilation failed: {stderr}")
        assert_file_exists(out_dll)

        pe = inspect_pe(out_dll)
        assert pe.is_valid_pe
        assert pe.machine_name == "arm64"
        assert pe.is_dll, "Expected PE characteristics to indicate DLL"
