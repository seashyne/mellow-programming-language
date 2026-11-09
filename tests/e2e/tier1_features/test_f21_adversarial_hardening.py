"""Tier 1 - Feature 21: Adversarial Hardening (Tier 5) (Milestone M5)."""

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

FEATURE_ID = "F21"
MILESTONE = Milestone.M5


def test_f21_unicode_source_encoding():
    """Verify compiler and runtime handle complex UTF-8 characters and non-ASCII string literals."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "unicode_test.mellow"
        src.write_text('let s = "ภาษาไทย 🚀 日本語 Café \\u00A9"\nprint(s)\n', encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert "ภาษาไทย" in out
        assert "Café" in out


def test_f21_deeply_nested_expressions():
    """Verify compiler handles deeply nested parentheses without crashing the stack."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        depth = 50
        expr = "(" * depth + "42" + ")" * depth
        src = sb / "nested.mellow"
        src.write_text(f"let x = {expr}\nprint(x)\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert_exit_code(rc, 0, f"Failed on nested expression: {err}")
        assert_stdout_contains(out, "42")


def test_f21_large_string_and_list_allocations():
    """Verify runtime safely allocates and operates on large strings."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "large_alloc.mellow"
        src.write_text("""
let s = "0123456789"
for i in range(0, 100):
    s = s + "ABCDEFGHIJ"
print(len(s))
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert_exit_code(rc, 0, f"Stderr: {err}")
        assert_stdout_contains(out, "1010")


def test_f21_path_traversal_rejection():
    """Verify sandboxed storage operations reject directory traversal attack attempts."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "traversal.mellow"
        src.write_text("""
storage_dir("../outside_vault")
""", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src], cwd=sb)
        assert rc != 0, "Expected error on path traversal attempt"
        assert "traversal is blocked" in (out + err).lower() or "error" in (out + err).lower()


def test_f21_corrupted_bytecode_header():
    """Verify executing corrupted bytecode image produces clean error rather than crash."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        bad_mvi = sb / "corrupted.mvi"
        bad_mvi.write_bytes(b"CORRUPTED_BYTECODE_HEADER_BYTES\x00\xFF\xAA\x55")

        rc, out, err, _ = run_command([MELLOW_EXE, bad_mvi])
        assert rc != 0, "Expected non-zero exit on corrupted bytecode"
        assert rc != 3221225477, "Process crashed with Access Violation (0xC0000005)"
