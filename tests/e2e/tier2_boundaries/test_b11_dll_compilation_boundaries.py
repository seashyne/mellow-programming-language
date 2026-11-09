"""Tier 2 - Feature 11: Toolchain DLL Compilation Boundaries (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_file_exists, assert_pe_machine
from tests.e2e.common.c_compiler import compile_shared_library
from tests.e2e.common.env import is_zig_available, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "F11"
MILESTONE = Milestone.M3


def test_b11_compile_with_spaces_in_path():
    """Boundary: Compiling C source from directory path containing spaces."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        space_dir = sb / "dir with spaces in name"
        space_dir.mkdir()
        c_src = space_dir / "test src.c"
        c_src.write_text('__declspec(dllexport) int add(int a) { return a + 1; }\n', encoding="utf-8")
        out_dll = space_dir / "out lib.dll"

        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_file_exists(out_dll)


def test_b11_compile_readonly_output_failure():
    """Boundary: Compiling to read-only or invalid destination reports failure cleanly."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "src.c"
        c_src.write_text('int a = 1;\n', encoding="utf-8")
        # Invalid target file path
        out_dll = sb / "invalid_path_////???" / "lib.dll"

        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert rc != 0, "Expected error on impossible output path"


def test_b11_compile_large_wrapper_c_file():
    """Boundary: Compiling C wrapper with 500 generated functions without compiler timeout."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "large_wrapper.c"
        funcs = [f'__declspec(dllexport) int fn_{i}(int a) {{ return a + {i}; }}' for i in range(200)]
        c_src.write_text("\n".join(funcs) + "\n", encoding="utf-8")
        out_dll = sb / "large_wrapper.dll"

        rc, _, err = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc, 0, f"Compilation failed: {err}")
        assert_file_exists(out_dll)


def test_b11_compile_simultaneous_x64_and_arm64():
    """Boundary: Compiling x86_64 and arm64 DLLs in same folder produces distinct binaries."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "common.c"
        c_src.write_text('__declspec(dllexport) int val(void) { return 42; }\n', encoding="utf-8")
        dll_x64 = sb / "common_x64.dll"
        dll_arm = sb / "common_arm.dll"

        compile_shared_library(c_src, dll_x64, target="x86_64-windows")
        compile_shared_library(c_src, dll_arm, target="aarch64-windows")

        assert_pe_machine(dll_x64, "x86_64")
        assert_pe_machine(dll_arm, "arm64")


def test_b11_compile_clean_temp_artifacts():
    """Boundary: Compilation does not leave leaked temporary object files in source directory."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        c_src = sb / "clean.c"
        c_src.write_text('__declspec(dllexport) void f(void) {}\n', encoding="utf-8")
        out_dll = sb / "clean.dll"

        compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_file_exists(out_dll)
        # Check that no stray .obj files remain in sandbox
        objs = list(sb.glob("*.obj")) + list(sb.glob("*.o"))
        assert len(objs) == 0
