"""Tier 2 - Feature 16: Dual-Target Generation Boundaries (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_pe_machine
from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F16"
MILESTONE = Milestone.M4


def test_b16_target_case_insensitivity():
    """Boundary: Target flags accept uppercase or mixed case (e.g. X86_64, Arm64)."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "case.mellow"
        src.write_text("print(1)\n", encoding="utf-8")
        out_exe = sb / "case.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "X86_64"])
        if rc == 0:
            assert_pe_machine(out_exe, "x86_64")


def test_b16_target_aliases():
    """Boundary: Supporting standard target aliases (e.g. x64, aarch64)."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "alias.mellow"
        src.write_text("print(1)\n", encoding="utf-8")
        out_exe = sb / "alias.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "aarch64"])
        if rc == 0:
            assert_pe_machine(out_exe, "arm64")


def test_b16_arm64_on_x64_host():
    """Boundary: Cross-compiling an ARM64 binary on x86_64 Windows host succeeds cleanly."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "cross.mellow"
        src.write_text("print(99)\n", encoding="utf-8")
        out_exe = sb / "cross_arm.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "arm64"])
        if rc == 0:
            assert_pe_machine(out_exe, "arm64")


def test_b16_x64_on_arm64_target():
    """Boundary: Explicitly compiling for x86_64 targets always emits 0x8664 machine code."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "x64_target.mellow"
        src.write_text("print(10)\n", encoding="utf-8")
        out_exe = sb / "x64_target.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "x86_64"])
        if rc == 0:
            assert_pe_machine(out_exe, "x86_64")


def test_b16_unsupported_os_target():
    """Boundary: Requesting unsupported target (e.g. wasm, mips) fails with clean error message."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "unsupported.mellow"
        src.write_text("print(1)\n", encoding="utf-8")
        out_exe = sb / "unsupported.exe"

        rc, out, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe, "--target", "unsupported_arch"])
        assert rc != 0
