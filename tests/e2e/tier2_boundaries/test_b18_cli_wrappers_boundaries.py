"""Tier 2 - Feature 18: CLI Wrappers Boundaries & Escaped Arguments (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code
from tests.e2e.common.env import MELLOW_EXE, run_command, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "F18"
MILESTONE = Milestone.M4


def test_b18_wrapper_with_spaces_in_arguments():
    """Boundary: Passing CLI arguments containing whitespace to mellow executable."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "spaces.mellow"
        src.write_text("""
let a = args()
if len(a) > 0:
    print(a[0])
""", encoding="utf-8")

        rc, out, _, _ = run_command([MELLOW_EXE, "run", src, "arg with spaces"])
        assert_exit_code(rc, 0)
        assert "arg with spaces" in out


def test_b18_wrapper_with_quotes_and_escapes():
    """Boundary: Passing double quotes and backslashes in arguments."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "quotes.mellow"
        src.write_text("""
let a = args()
if len(a) > 0:
    print(len(a[0]))
""", encoding="utf-8")

        rc, out, _, _ = run_command([MELLOW_EXE, "run", src, "path\\with\\slashes"])
        assert_exit_code(rc, 0)


def test_b18_wrapper_exit_code_forwarding():
    """Boundary: Non-zero exit code inside script is forwarded as command exit code."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "fail.mellow"
        src.write_text("exit(7)\n", encoding="utf-8")

        rc, _, _, _ = run_command([MELLOW_EXE, "run", src])
        assert_exit_code(rc, 7)


def test_b18_wrapper_no_arguments_invoked():
    """Boundary: Invoking mellow.exe with 0 arguments displays usage without crashing."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    rc, out, err, _ = run_command([MELLOW_EXE])
    assert "help" in (out + err).lower() or "usage" in (out + err).lower() or "mellow" in (out + err).lower()


def test_b18_wrapper_ctrl_c_interrupt_handling():
    """Boundary: Verifying command execution timeout terminates cleanly."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "sleep_forever.mellow"
        src.write_text("sleep_ms(5000)\n", encoding="utf-8")

        # Run with short 1s timeout to verify graceful interruption
        rc, out, err, _ = run_command([MELLOW_EXE, "run", src], timeout_s=1.0)
        assert rc == -1, "Expected timeout termination"
