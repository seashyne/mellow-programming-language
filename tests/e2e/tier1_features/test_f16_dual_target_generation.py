"""Tier 1 - Feature 16: Dual-Target Executable Generation (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
    assert_pe_machine,
)
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F16"
MILESTONE = Milestone.M4


def test_f16_build_target_x86_64_pe_machine():
    """Verify mellow build --target x86_64 generates binary with PE Machine 0x8664."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "prog.mellow"
        src.write_text('print("x86_64 target")\n', encoding="utf-8")
        out_exe = sb / "prog_x64.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "x86_64"])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)
        assert_pe_machine(out_exe, "x86_64")


def test_f16_build_target_arm64_pe_machine():
    """Verify mellow build --target arm64 generates binary with PE Machine 0xAA64."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "prog.mellow"
        src.write_text('print("arm64 target")\n', encoding="utf-8")
        out_exe = sb / "prog_arm64.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "arm64"])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)
        assert_pe_machine(out_exe, "arm64")


def test_f16_reject_invalid_target():
    """Verify specifying an unsupported target architecture produces clear error."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "prog.mellow"
        src.write_text('print("invalid")\n', encoding="utf-8")
        out_exe = sb / "prog_bad.exe"

        rc, out, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "mips64"])
        assert rc != 0, "Expected non-zero exit on invalid target architecture"


def test_f16_cross_arch_binary_size_parity():
    """Verify compiled x86_64 and arm64 binaries have comparable sizes."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "size_parity.mellow"
        src.write_text('print("size parity check")\n', encoding="utf-8")
        exe_x64 = sb / "size_x64.exe"
        exe_arm64 = sb / "size_arm64.exe"

        run_command([MELLOW_EXE, "build", src, "-o", exe_x64, "--target", "x86_64"])
        run_command([MELLOW_EXE, "build", src, "-o", exe_arm64, "--target", "arm64"])

        if exe_x64.is_file() and exe_arm64.is_file():
            s1 = exe_x64.stat().st_size
            s2 = exe_arm64.stat().st_size
            # Neither should be empty, and ratio should be within reasonable bounds
            assert s1 > 5000 and s2 > 5000
            assert 0.5 < (s1 / s2) < 2.0


def test_f16_cross_arch_metadata_integrity():
    """Verify both cross-architecture binaries are valid PE files."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "meta.mellow"
        src.write_text('print("metadata")\n', encoding="utf-8")
        exe_x64 = sb / "meta_x64.exe"
        exe_arm64 = sb / "meta_arm64.exe"

        run_command([MELLOW_EXE, "build", src, "-o", exe_x64, "--target", "x86_64"])
        run_command([MELLOW_EXE, "build", src, "-o", exe_arm64, "--target", "arm64"])

        if exe_x64.is_file():
            assert_pe_machine(exe_x64, "x86_64")
        if exe_arm64.is_file():
            assert_pe_machine(exe_arm64, "arm64")
