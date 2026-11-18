"""Tier 1 - Feature 15: mellow build CLI Command (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_stdout_contains,
)
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m4_build_available,
    make_clean_env,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F15"
MILESTONE = Milestone.M4


def test_f15_build_help_options():
    """Verify mellow build --help documents target, output path, and usage flags."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    rc, stdout, stderr, _ = run_command([MELLOW_EXE, "build", "--help"])
    assert_exit_code(rc, 0, f"Stderr: {stderr}")
    assert_stdout_contains(stdout, "-o")
    assert_stdout_contains(stdout, "--target")


def test_f15_build_default_executable():
    """Verify mellow build compiles source file into standalone native .exe."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "hello.mellow"
        src.write_text('print("hello from native build")\n', encoding="utf-8")
        out_exe = sb / "hello.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)

        rc_run, out_run, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "hello from native build")


def test_f15_build_custom_output_name():
    """Verify -o flag correctly names the generated executable binary."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "source.mellow"
        src.write_text('print("custom named executable")\n', encoding="utf-8")
        out_exe = sb / "my_custom_binary_name.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)

        rc_run, out_run, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "custom named executable")


def test_f15_build_compilation_failure_reporting():
    """Verify build command reports compiler syntax errors and exits non-zero."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "broken.mellow"
        src.write_text("let x = \n", encoding="utf-8")
        out_exe = sb / "broken.exe"

        rc, out, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert rc != 0, "Expected non-zero exit code on compiler syntax error"
        assert not out_exe.is_file(), "Executable should not be emitted on syntax error"


def test_f15_build_zero_dependency_generation():
    """Verify mellow build functions in clean environment without Python or external compilers."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "clean_build.mellow"
        src.write_text('print("zero dependency build success")\n', encoding="utf-8")
        out_exe = sb / "clean_build.exe"

        clean_env = make_clean_env()
        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe], env=clean_env)
        assert_exit_code(rc, 0, f"Build failed in clean env: {err}")

        rc_run, out_run, _, _ = run_command([out_exe], env=clean_env)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "zero dependency build success")
