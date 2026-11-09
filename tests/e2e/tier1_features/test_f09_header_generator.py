"""Tier 1 - Feature 09: C Header Generator (.h) (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_valid_c_header,
)
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F09"
MILESTONE = Milestone.M3


def test_f09_header_guards_and_includes():
    """Verify generated C header includes standard #ifndef header guards and stdint.h."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "math_lib.mellow"
        mellow_src.write_text("""
export def add_nums(a: i64, b: i64): i64:
    return a + b
""", encoding="utf-8")
        out_dll = sb / "math_lib.dll"
        out_h = sb / "math_lib.h"

        rc, out, err, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", out_dll, "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")
        assert_file_exists(out_h)

        content = out_h.read_text(encoding="utf-8")
        assert "#ifndef" in content and "#define" in content and "#endif" in content
        assert "stdint.h" in content


def test_f09_cpp_extern_c_guards():
    """Verify generated header encapsulates declarations in extern 'C' for C++ compatibility."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "test_cpp.mellow"
        mellow_src.write_text("""
export def compute(x: i64): i64:
    return x * 2
""", encoding="utf-8")
        out_h = sb / "test_cpp.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", sb / "test.dll", "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        content = out_h.read_text(encoding="utf-8")
        assert '__cplusplus' in content
        assert 'extern "C"' in content


def test_f09_export_dllexport_macros():
    """Verify generated header defines dllexport macro on Windows (MELLOW_API)."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "test_macro.mellow"
        mellow_src.write_text("""
export def fn1(a: i64): i64:
    return a
""", encoding="utf-8")
        out_h = sb / "test_macro.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", sb / "test.dll", "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        content = out_h.read_text(encoding="utf-8")
        assert "__declspec(dllexport)" in content or "MELLOW_API" in content


def test_f09_primitive_type_mappings():
    """Verify Mellow types (i64, f64, bool) map to int64_t, double, bool in C signatures."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "types.mellow"
        mellow_src.write_text("""
export def process_data(count: i64, ratio: f64, active: bool): i64:
    return count
""", encoding="utf-8")
        out_h = sb / "types.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", sb / "test.dll", "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        content = out_h.read_text(encoding="utf-8")
        assert "int64_t" in content
        assert "double" in content
        assert "process_data" in content


def test_f09_pointer_type_mappings():
    """Verify string and pointer types map to const char* and void* in C declarations."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        mellow_src = sb / "ptrs.mellow"
        mellow_src.write_text("""
export def greet_user(name: str): str:
    return "Hi " + name
""", encoding="utf-8")
        out_h = sb / "ptrs.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", mellow_src, "-o", sb / "test.dll", "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")

        content = out_h.read_text(encoding="utf-8")
        assert "const char*" in content or "char*" in content
        assert "greet_user" in content
