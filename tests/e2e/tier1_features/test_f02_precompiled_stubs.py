"""Tier 1 - Feature 02: Dual-Arch Precompiled Stubs (Milestone M1)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_file_exists,
    assert_pe_machine,
)
from tests.e2e.common.env import (
    requires_windows,
    STUB_ARM64,
    STUB_X86_64,
    is_m1_stubs_available,
    run_command,
)
from tests.e2e.common.models import Milestone
from tests.e2e.common.pe_checker import inspect_pe

FEATURE_ID = "F02"
MILESTONE = Milestone.M1


def test_f02_stub_x86_64_existence_and_pe():
    """Verify share/mellow/stubs/stub_x86_64.exe exists and has PE Machine 0x8664."""
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    assert_file_exists(STUB_X86_64)
    assert_pe_machine(STUB_X86_64, "x86_64")


def test_f02_stub_arm64_existence_and_pe():
    """Verify share/mellow/stubs/stub_arm64.exe exists and has PE Machine 0xAA64."""
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    assert_file_exists(STUB_ARM64)
    assert_pe_machine(STUB_ARM64, "arm64")


def test_f02_stub_size_compactness():
    """Verify both runner stubs are compact standalone binaries (< 10MB)."""
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    size_x64 = STUB_X86_64.stat().st_size
    size_arm64 = STUB_ARM64.stat().st_size
    assert 5_000 < size_x64 < 10_000_000, f"stub_x86_64 unexpected size: {size_x64}"
    assert 5_000 < size_arm64 < 10_000_000, f"stub_arm64 unexpected size: {size_arm64}"


def test_f02_stub_subsystem():
    """Verify both stubs have valid Console subsystem (subsystem == 3)."""
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    info_x64 = inspect_pe(STUB_X86_64)
    info_arm64 = inspect_pe(STUB_ARM64)
    assert info_x64.subsystem == 3, f"Expected CONSOLE subsystem, got {info_x64.subsystem_name}"
    assert info_arm64.subsystem == 3, f"Expected CONSOLE subsystem, got {info_arm64.subsystem_name}"


def test_f02_stub_execution_without_payload():
    """Verify running stub_x86_64.exe directly without payload produces clean usage error instead of crashing."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    rc, stdout, stderr, _ = run_command([STUB_X86_64])
    # Must exit cleanly with non-zero error or help message, NOT crash
    assert rc != 0 or "usage" in stdout.lower() or "no payload" in stderr.lower()
