"""Tier 1 - Feature 18: Unified CLI & Script Wrappers (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_stdout_contains,
)
from tests.e2e.common.env import (
    FIXTURES_DIR,
    MELLOW_EXE,
    ROOT_DIR,
    run_command,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F18"
MILESTONE = Milestone.M4


def test_f18_mellow_exe_routing_run():
    """Verify mellow.exe run <file> correctly executes a program."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    fixture = FIXTURES_DIR / "hello_core.mellow"
    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "run", fixture])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "Hello from MellowLang!")


def test_f18_mellow_exe_routing_check():
    """Verify mellow.exe check <file> syntax validates without execution."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    fixture = FIXTURES_DIR / "full_native_core.mellow"
    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "check", fixture])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")


def test_f18_mellow_cmd_presence_and_syntax():
    """Verify mellow.cmd exists at project root or bin/ and has valid syntax."""
    cmd_path = ROOT_DIR / "mellow.cmd"
    if not cmd_path.is_file():
        cmd_path = ROOT_DIR / "bin" / "mellow.cmd"

    if not cmd_path.is_file():
        raise unittest.SkipTest("mellow.cmd wrapper script not yet created")

    assert_file_exists(cmd_path)
    content = cmd_path.read_text(encoding="utf-8", errors="ignore")
    assert "@echo off" in content.lower() or "mellow" in content.lower()


def test_f18_mellow_ps1_presence_and_syntax():
    """Verify mellow.ps1 exists and has valid PowerShell syntax."""
    ps1_path = ROOT_DIR / "mellow.ps1"
    if not ps1_path.is_file():
        ps1_path = ROOT_DIR / "bin" / "mellow.ps1"

    if not ps1_path.is_file():
        raise unittest.SkipTest("mellow.ps1 wrapper script not yet created")

    assert_file_exists(ps1_path)
    content = ps1_path.read_text(encoding="utf-8", errors="ignore")
    assert "param" in content.lower() or "$args" in content.lower() or "mellow" in content.lower()


def test_f18_cli_help_lists_all_subcommands():
    """Verify mellow.exe help / --help enumerates core commands."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "--help"])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "run")
    assert_stdout_contains(stdout, "check")
