"""Tier 1 - Feature 13: External Host Consumability (Milestone M3)."""

from __future__ import annotations

import ctypes
import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_stdout_contains,
)
from tests.e2e.common.c_compiler import compile_executable
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
    unload_dll,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F13"
MILESTONE = Milestone.M3


def test_f13_python_ctypes_load_exported_dll():
    """Verify Python ctypes can load exported Mellow DLL and invoke functions."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "ctypes_mod.mellow"
        src.write_text("export def add(a: i64, b: i64): i64: return a + b\n", encoding="utf-8")
        out_dll = sb / "ctypes_mod.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.add.argtypes = [ctypes.c_int64, ctypes.c_int64]
            lib.add.restype = ctypes.c_int64
            res = lib.add(40, 2)
            assert res == 42, f"Expected 42, got {res}"
        finally:
            unload_dll(lib._handle)


def test_f13_c_host_binary_links_exported_dll():
    """Verify standalone C host program can link and call exported Mellow DLL."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "c_mod.mellow"
        src.write_text("export def multiply(a: i64, b: i64): i64: return a * b\n", encoding="utf-8")
        out_dll = sb / "c_mod.dll"
        out_h = sb / "c_mod.h"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll, "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        # Build host C executable linking DLL
        host_c = sb / "host.c"
        host_c.write_text(f"""
#include <stdio.h>
#include "{out_h.name}"

int main(void) {{
    int64_t val = multiply(6, 7);
    printf("Result: %lld\\n", val);
    return 0;
}}
""", encoding="utf-8")
        host_exe = sb / "host.exe"
        rc_c, _, err_c = compile_executable(
            host_c,
            host_exe,
            include_dirs=[sb],
            link_libraries=[out_dll],
        )
        assert_exit_code(rc_c, 0, f"Host compile failed: {err_c}")

        rc_run, out_run, _, _ = run_command([host_exe], cwd=sb)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "Result: 42")


def test_f13_host_receives_exact_return_values():
    """Verify C host receives exact return values across primitive integer and float types."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "math_precise.mellow"
        src.write_text("""
export def sub(a: i64, b: i64): i64: return a - b
export def div_float(a: f64, b: f64): f64: return a / b
""", encoding="utf-8")
        out_dll = sb / "math_precise.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.sub.argtypes = [ctypes.c_int64, ctypes.c_int64]
            lib.sub.restype = ctypes.c_int64
            assert lib.sub(100, 35) == 65

            lib.div_float.argtypes = [ctypes.c_double, ctypes.c_double]
            lib.div_float.restype = ctypes.c_double
            assert abs(lib.div_float(7.0, 2.0) - 3.5) < 1e-9
        finally:
            unload_dll(lib._handle)


def test_f13_host_string_return_memory():
    """Verify returned C strings from exported functions are readable by external host."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "str_mod.mellow"
        src.write_text('export def get_msg(): str: return "Hello from exported DLL!"\n', encoding="utf-8")
        out_dll = sb / "str_mod.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.get_msg.restype = ctypes.c_char_p
            res = lib.get_msg().decode("utf-8")
            assert "Hello from exported DLL!" in res
        finally:
            unload_dll(lib._handle)


def test_f13_host_repeated_calls_stability():
    """Verify external host can call exported functions repeatedly without leak or crash."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "loop_mod.mellow"
        src.write_text("export def inc(x: i64): i64: return x + 1\n", encoding="utf-8")
        out_dll = sb / "loop_mod.dll"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        lib = ctypes.CDLL(str(out_dll))
        try:
            lib.inc.argtypes = [ctypes.c_int64]
            lib.inc.restype = ctypes.c_int64
            total = 0
            for i in range(100):
                total = lib.inc(total)
            assert total == 100
        finally:
            unload_dll(lib._handle)
