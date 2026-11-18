"""Tier 1 - Feature 17: Standalone Execution Independence (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_stdout_contains,
    assert_stdout_exact,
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

FEATURE_ID = "F17"
MILESTONE = Milestone.M4


def test_f17_run_compiled_binary_clean_env():
    """Verify built binary runs in pristine environment without Python or compilers."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "standalone.mellow"
        src.write_text('print("independent standalone run")\n', encoding="utf-8")
        out_exe = sb / "standalone.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        clean_env = make_clean_env()
        rc_run, out_run, _, _ = run_command([out_exe], env=clean_env)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "independent standalone run")


def test_f17_output_matches_direct_run():
    """Verify built binary output is bit-for-bit identical to mellow run output."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "parity.mellow"
        src.write_text("""
let a = 10
let b = 20
print(a + b)
print("mellow string")
""", encoding="utf-8")
        out_exe = sb / "parity.exe"

        # Direct run
        rc_dir, out_dir, _, _ = run_command([MELLOW_EXE, "run", src])
        assert_exit_code(rc_dir, 0)

        # Build & run
        rc_bld, _, _, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc_bld, 0)

        rc_exe, out_exe_out, _, _ = run_command([out_exe])
        assert_exit_code(rc_exe, 0)
        assert_stdout_exact(out_exe_out, out_dir)


def test_f17_exit_code_propagation():
    """Verify exit(code) inside source code is correctly propagated as the process exit code."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "exit_test.mellow"
        src.write_text("exit(42)\n", encoding="utf-8")
        out_exe = sb / "exit_test.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, _, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 42)


def test_f17_cli_arguments_propagation():
    """Verify arguments passed on command line are accessible via args()."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "args_test.mellow"
        src.write_text("""
let a = args()
for arg in a:
    print(arg)
""", encoding="utf-8")
        out_exe = sb / "args_test.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, out_run, _, _ = run_command([out_exe, "alpha", "beta", "gamma"])
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "alpha")
        assert_stdout_contains(out_run, "beta")
        assert_stdout_contains(out_run, "gamma")


def test_f17_standalone_cwd_handling():
    """Verify standalone executable respects current working directory for file operations."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "cwd_test.mellow"
        src.write_text("""
file_write("local_note.txt", "content from standalone binary")
print(file_read("local_note.txt"))
""", encoding="utf-8")
        out_exe = sb / "cwd_test.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        run_dir = sb / "sub_run"
        run_dir.mkdir()
        rc_run, out_run, _, _ = run_command([out_exe], cwd=run_dir)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "content from standalone binary")
        assert (run_dir / "local_note.txt").is_file()
