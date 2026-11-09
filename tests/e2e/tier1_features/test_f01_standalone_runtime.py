"""Tier 1 - Feature 01: Standalone Runtime & Architecture Detection (Milestone M1)."""

from __future__ import annotations

import json
import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stdout_contains,
    assert_stdout_exact,
)
from tests.e2e.common.env import (
    FIXTURES_DIR,
    MELLOW_EXE,
    make_clean_env,
    run_command,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F01"
MILESTONE = Milestone.M1


def test_f01_clean_env_execution():
    """Verify mellow.exe executes full_native_core.mellow in a clean environment without Python or external C compilers."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    fixture = FIXTURES_DIR / "full_native_core.mellow"
    clean_env = make_clean_env()

    rc, stdout, stderr, _ = run_command([MELLOW_EXE, fixture], env=clean_env)
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    expected_output = "30\nmellow\n3"
    assert_stdout_exact(stdout, expected_output, "full_native_core output verification")


def test_f01_runtime_info_json():
    """Verify mellow.exe --runtime-info emits valid JSON specifying runtime, architecture, and backend."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    clean_env = make_clean_env()
    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "--runtime-info"], env=clean_env)
    assert_exit_code(rc, 0, f"Stderr: {stderr}")

    info = json.loads(stdout.strip())
    assert info.get("runtime") == "mellow-c", f"Unexpected runtime: {info.get('runtime')}"
    assert info.get("architecture") in ("x86_64", "arm64"), f"Unexpected arch: {info.get('architecture')}"
    assert info.get("pointer_bits") in (32, 64), f"Unexpected pointer bits: {info.get('pointer_bits')}"
    assert isinstance(info.get("little_endian"), bool)


def test_f01_version_reporting():
    """Verify mellow.exe --version reports full native C version."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "--version"])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "Mellow Programming Language 2.9.10 (Full Native C)")


def test_f01_check_command():
    """Verify mellow check <file> parses and validates source without executing."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    fixture = FIXTURES_DIR / "hello_core.mellow"
    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "check", fixture])
    assert_exit_code(rc, 0, f"Check command failed: {stderr}")


def test_f01_direct_native_run():
    """Verify mellow run <file> executes script with zero dependencies."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    fixture = FIXTURES_DIR / "storage_core.mellow"
    clean_env = make_clean_env()
    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "run", fixture], env=clean_env)
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "storage ok")
