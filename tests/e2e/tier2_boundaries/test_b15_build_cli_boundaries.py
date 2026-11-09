"""Tier 2 - Feature 15: mellow build CLI Boundaries & Error Conditions (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F15"
MILESTONE = Milestone.M4


def test_b15_build_missing_input_file():
    """Boundary: mellow build with no arguments reports usage error."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    rc, out, err, _ = run_command([MELLOW_EXE, "build"])
    assert rc != 0, "Expected error on empty build invocation"


def test_b15_build_nonexistent_input_file():
    """Boundary: mellow build on missing file reports not found."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    rc, out, err, _ = run_command([MELLOW_EXE, "build", "missing_app.mellow"])
    assert rc != 0


def test_b15_build_empty_source():
    """Boundary: mellow build on 0-byte source file succeeds and emits valid executable."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "zero.mellow"
        src.write_text("", encoding="utf-8")
        out_exe = sb / "zero.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert rc == 0
        assert out_exe.is_file()


def test_b15_build_output_overwrite():
    """Boundary: mellow build overwrites existing output file without crash."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "prog.mellow"
        src.write_text('print("new")\n', encoding="utf-8")
        out_exe = sb / "prog.exe"
        out_exe.write_bytes(b"OLD_CONTENT")

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert rc == 0
        assert out_exe.read_bytes() != b"OLD_CONTENT"


def test_b15_build_invalid_flag_combination():
    """Boundary: Passing invalid CLI flags to mellow build reports error cleanly."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "test.mellow"
        src.write_text("print(1)\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, "build", src, "--unknown-flag-xyz"])
        assert rc != 0
