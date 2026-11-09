"""Tier 1 - Feature 12: mellow export CLI Command (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_pe_machine,
    assert_stdout_contains,
)
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F12"
MILESTONE = Milestone.M3


def test_f12_export_help_options():
    """Verify mellow export --help displays syntax, output options, and target architecture flags."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "export", "--help"])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "-o")
    assert_stdout_contains(stdout, "--target")


def test_f12_export_default_target_x86_64():
    """Verify mellow export defaults to x86_64 DLL generation on Windows host."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "lib.mellow"
        src.write_text("export def add(a: i64, b: i64): i64: return a + b\n", encoding="utf-8")
        out_dll = sb / "lib.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert_exit_code(rc, 0, f"Export failed: {err}")
        assert_file_exists(out_dll)
        assert_pe_machine(out_dll, "x86_64")


def test_f12_export_explicit_target_arm64():
    """Verify mellow export --target arm64 emits an ARM64 DLL (Machine 0xAA64)."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "lib_arm.mellow"
        src.write_text("export def add(a: i64, b: i64): i64: return a + b\n", encoding="utf-8")
        out_dll = sb / "lib_arm.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll, "--target", "arm64"])
        assert_exit_code(rc, 0, f"Export failed: {err}")
        assert_file_exists(out_dll)
        assert_pe_machine(out_dll, "arm64")


def test_f12_export_with_header_flag():
    """Verify mellow export --header <file.h> writes corresponding C header file."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "math_mod.mellow"
        src.write_text("export def square(n: i64): i64: return n * n\n", encoding="utf-8")
        out_dll = sb / "math_mod.dll"
        out_h = sb / "math_mod.h"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll, "--header", out_h])
        assert_exit_code(rc, 0, f"Export failed: {err}")
        assert_file_exists(out_h)
        content = out_h.read_text(encoding="utf-8")
        assert "square" in content


def test_f12_export_syntax_error_handling():
    """Verify export fails gracefully with non-zero exit and diagnostic on source syntax errors."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "bad.mellow"
        src.write_text("export def bad(: return\n", encoding="utf-8")
        out_dll = sb / "bad.dll"

        rc, out, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert rc != 0, "Expected non-zero exit on invalid syntax"
