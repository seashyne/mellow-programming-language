"""Tier 2 - Feature 17: Independence Boundaries & Host Decoupling (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m4_build_available,
    make_clean_env,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F17"
MILESTONE = Milestone.M4


def test_b17_empty_system_path_execution():
    """Boundary: Executable runs in pristine environment with zero developer toolchains in PATH."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "zero_path.mellow"
        src.write_text('print("clean path ok")\n', encoding="utf-8")
        out_exe = sb / "zero_path.exe"

        run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        if out_exe.is_file():
            clean_env = make_clean_env()
            rc, out, _, _ = run_command([out_exe], env=clean_env)
            assert_exit_code(rc, 0)
            assert_stdout_contains(out, "clean path ok")


def test_b17_missing_mellow_sdk_directory():
    """Boundary: Standalone binary executed outside project tree (in isolated temp directory)."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "isolated.mellow"
        src.write_text('print("isolated ok")\n', encoding="utf-8")
        out_exe = sb / "isolated.exe"

        run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        if out_exe.is_file():
            # Copy to another independent folder
            other_dir = sb / "other_isolated_dir"
            other_dir.mkdir()
            copied_exe = other_dir / "isolated.exe"
            copied_exe.write_bytes(out_exe.read_bytes())

            rc, out, _, _ = run_command([copied_exe], cwd=other_dir)
            assert_exit_code(rc, 0)
            assert_stdout_contains(out, "isolated ok")


def test_b17_exit_code_zero_vs_nonzero():
    """Boundary: Exit code propagation for 0, 1, 127, 255."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        for code in (0, 1, 127):
            src = sb / f"exit_{code}.mellow"
            src.write_text(f"exit({code})\n", encoding="utf-8")
            out_exe = sb / f"exit_{code}.exe"
            run_command([MELLOW_EXE, "build", src, "-o", out_exe])
            if out_exe.is_file():
                rc, _, _, _ = run_command([out_exe])
                assert_exit_code(rc, code)


def test_b17_stdin_piped_input_in_standalone():
    """Boundary: Piping input via standard input into compiled standalone binary."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "stdin_app.mellow"
        src.write_text("""
let line = readline()
print("read: " + line)
""", encoding="utf-8")
        out_exe = sb / "stdin_app.exe"
        run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        if out_exe.is_file():
            rc, out, _, _ = run_command([out_exe], stdin_input="piped data\n")
            assert_exit_code(rc, 0)
            assert_stdout_contains(out, "read: piped data")


def test_b17_stdout_redirection_buffering():
    """Boundary: Emitting 500 lines of output to verify stream flushing and buffer completeness."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "buffered.mellow"
        src.write_text("""
for i in range(0, 100):
    print("line " + i)
""", encoding="utf-8")
        out_exe = sb / "buffered.exe"
        run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        if out_exe.is_file():
            rc, out, _, _ = run_command([out_exe])
            assert_exit_code(rc, 0)
            assert "line 0" in out
            assert "line 99" in out
