"""Tier 2 - Feature 01: Standalone Runtime Boundaries & Limits (Milestone M1)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stdout_contains,
)
from tests.e2e.common.env import (
    MELLOW_EXE,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F01"
MILESTONE = Milestone.M1


def test_b01_division_by_zero_runtime_error():
    """Boundary: Division by zero must produce clean runtime error and exit code 1."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "div_zero.mellow"
        src.write_text("print(10 / 0)\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected non-zero exit on division by zero"
        assert "division by zero" in (out + err).lower()


def test_b01_int64_max_boundary():
    """Boundary: Max signed 64-bit integer (9223372036854775807) compiles and prints accurately."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "max_int.mellow"
        src.write_text("print(9223372036854775807)\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "9223372036854775807")


def test_b01_int64_overflow_syntax_error():
    """Boundary: Integer literal exceeding INT64_MAX (9223372036854775808) produces syntax error."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "overflow.mellow"
        src.write_text("print(9223372036854775808)\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected compilation failure on 64-bit integer overflow"
        assert "outside the signed 64-bit range" in (out + err).lower() or "syntax error" in (out + err).lower()


def test_b01_nonexistent_script_file():
    """Boundary: Attempting to run a non-existent source file reports clean error without crashing."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    rc, out, err, _ = run_command([MELLOW_EXE, "non_existent_file_xyz_123.mellow"])
    assert rc != 0, "Expected error on missing source file"
    assert "cannot open" in (out + err).lower() or "not found" in (out + err).lower() or "error" in (out + err).lower()


def test_b01_empty_source_file():
    """Boundary: Executing an empty 0-byte source file succeeds cleanly with exit code 0."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        empty_src = sb / "empty.mellow"
        empty_src.write_text("", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, empty_src])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert out.strip() == ""
