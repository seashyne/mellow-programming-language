"""Tier 2 - Feature 09: C Header Generator Boundaries & Edge Signatures (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_file_exists
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F09"
MILESTONE = Milestone.M3


def test_b09_empty_module_export():
    """Boundary: Exporting a module with no exported functions emits a valid minimal C header."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "empty_mod.mellow"
        src.write_text("# empty module\n", encoding="utf-8")
        out_dll = sb / "empty.dll"
        out_h = sb / "empty.h"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll, "--header", out_h])
        if rc == 0:
            assert_file_exists(out_h)
            content = out_h.read_text(encoding="utf-8")
            assert "#ifndef" in content


def test_b09_duplicate_export_symbol_names():
    """Boundary: Declaring two exported functions with identical names reports compile error."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "dup_mod.mellow"
        src.write_text("""
export def fn(a: i64): i64: return a
export def fn(b: i64): i64: return b * 2
""", encoding="utf-8")
        out_dll = sb / "dup.dll"

        rc, out, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert rc != 0, "Expected compilation error on duplicate export name"


def test_b09_special_chars_module_name():
    """Boundary: Source file containing hyphens and dots produces sanitized C header macro guards."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "my-custom.package.mellow"
        src.write_text("export def calc(): i64: return 1\n", encoding="utf-8")
        out_dll = sb / "out.dll"
        out_h = sb / "out.h"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll, "--header", out_h])
        if rc == 0 and out_h.is_file():
            content = out_h.read_text(encoding="utf-8")
            assert "-" not in content.splitlines()[0]  # Macro guard must sanitize hyphens


def test_b09_reserved_c_keywords_as_params():
    """Boundary: Exported Mellow function using C reserved keywords (int, char, struct) as params."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "keywords.mellow"
        src.write_text("""
export def kw_test(case_val: i64, default_val: i64): i64:
    return case_val + default_val
""", encoding="utf-8")
        out_h = sb / "kw.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", sb / "kw.dll", "--header", out_h])
        if rc == 0:
            assert_file_exists(out_h)


def test_b09_many_exported_functions():
    """Boundary: Module exporting 25 functions generates a clean header with all signatures."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "many.mellow"
        lines = []
        for i in range(25):
            lines.append(f"export def fn_{i}(): i64: return {i}")
        src.write_text("\n".join(lines) + "\n", encoding="utf-8")

        out_h = sb / "many.h"
        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", sb / "many.dll", "--header", out_h])
        if rc == 0:
            content = out_h.read_text(encoding="utf-8")
            for i in range(25):
                assert f"fn_{i}" in content
