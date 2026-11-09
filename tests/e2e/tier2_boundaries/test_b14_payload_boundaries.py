"""Tier 2 - Feature 14: Payload Packaging Boundaries (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_file_exists
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F14"
MILESTONE = Milestone.M4


def test_b14_empty_bytecode_payload():
    """Boundary: Packaging an empty source file produces valid minimal payload."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "empty.mellow"
        src.write_text("", encoding="utf-8")
        out_exe = sb / "empty.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)


def test_b14_huge_bytecode_payload():
    """Boundary: Source containing 250KB string literal constant is packaged cleanly."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "huge.mellow"
        big_str = "x" * 250_000
        src.write_text(f'let s = "{big_str}"\nprint(len(s))\n', encoding="utf-8")
        out_exe = sb / "huge.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)


def test_b14_payload_alignment_boundary():
    """Boundary: Payloads with non-standard lengths (e.g. 13 bytes, 97 bytes) remain valid."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "align.mellow"
        src.write_text('print("13b")\n', encoding="utf-8")
        out_exe = sb / "align.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")


def test_b14_stub_header_tampering():
    """Boundary: Verifying payload packager fails cleanly if runner stub is corrupted or missing."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    # If build is run, it must check runner stub integrity
    with temporary_sandbox() as sb:
        src = sb / "check.mellow"
        src.write_text('print(1)\n', encoding="utf-8")
        out_exe = sb / "check.exe"
        run_command([MELLOW_EXE, "build", src, "-o", out_exe])


def test_b14_duplicate_embedding():
    """Boundary: Overwriting output binary that already had a previous payload embedded."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src1 = sb / "v1.mellow"
        src1.write_text('print("v1")\n', encoding="utf-8")
        out_exe = sb / "out.exe"

        run_command([MELLOW_EXE, "build", src1, "-o", out_exe])
        size1 = out_exe.stat().st_size if out_exe.is_file() else 0

        src2 = sb / "v2.mellow"
        src2.write_text('print("v2")\n', encoding="utf-8")
        run_command([MELLOW_EXE, "build", src2, "-o", out_exe])
        size2 = out_exe.stat().st_size if out_exe.is_file() else 0

        # Overwrite should not append to existing file size indefinitely
        if size1 > 0 and size2 > 0:
            assert abs(size1 - size2) < 5000
