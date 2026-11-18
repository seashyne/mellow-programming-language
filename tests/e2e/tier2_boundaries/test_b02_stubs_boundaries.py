"""Tier 2 - Feature 02: Stubs Boundaries & Corrupted Images (Milestone M1)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_file_exists,
)
from tests.e2e.common.env import (
    requires_windows,
    STUB_X86_64,
    is_m1_stubs_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F02"
MILESTONE = Milestone.M1


def test_b02_stub_truncated_footer():
    """Boundary: Executable with incomplete footer bytes (< 16 bytes) rejects execution cleanly."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    with temporary_sandbox() as sb:
        stub_data = STUB_X86_64.read_bytes()
        # Append only 4 bytes (truncated footer)
        test_exe = sb / "trunc_footer.exe"
        test_exe.write_bytes(stub_data + b"FAKE")

        rc, out, err, _ = run_command([test_exe])
        assert rc != 0, "Expected non-zero exit on truncated payload footer"


def test_b02_stub_corrupt_payload_magic():
    """Boundary: Binary with invalid magic signature footer is rejected."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    with temporary_sandbox() as sb:
        stub_data = STUB_X86_64.read_bytes()
        # Append invalid 16-byte footer
        corrupt_footer = b"\x00\x00\x00\x00\x00\x00\x00\x20BOGUS_MAGIC_FOOT"
        test_exe = sb / "bad_magic.exe"
        test_exe.write_bytes(stub_data + corrupt_footer)

        rc, out, err, _ = run_command([test_exe])
        assert rc != 0, "Expected non-zero exit on corrupted magic footer"


def test_b02_stub_payload_len_larger_than_file():
    """Boundary: Binary where footer length field exceeds physical file size reports error."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    with temporary_sandbox() as sb:
        stub_data = STUB_X86_64.read_bytes()
        import struct
        # 8-byte length = 100MB, 8-byte magic
        huge_footer = struct.pack("<Q", 100_000_000) + b"MLVIPAYL"
        test_exe = sb / "huge_len.exe"
        test_exe.write_bytes(stub_data + huge_footer)

        rc, out, err, _ = run_command([test_exe])
        assert rc != 0, "Expected error when payload length exceeds file boundaries"


def test_b02_stub_crc_mismatch():
    """Boundary: Manipulated payload bytes causing checksum failure halt execution cleanly."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    with temporary_sandbox() as sb:
        stub_data = STUB_X86_64.read_bytes()
        payload = b"CORRUPTED_MLVI_PAYLOAD_BYTES"
        import struct
        footer = struct.pack("<Q", len(payload)) + b"MLVIPAYL"
        test_exe = sb / "bad_crc.exe"
        test_exe.write_bytes(stub_data + payload + footer)

        rc, out, err, _ = run_command([test_exe])
        assert rc != 0, "Expected error on CRC/checksum mismatch"


def test_b02_stub_zero_length_payload():
    """Boundary: Attached payload footer specifying 0 bytes length reports error."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1: precompiled stubs in share/mellow/stubs/")

    with temporary_sandbox() as sb:
        stub_data = STUB_X86_64.read_bytes()
        import struct
        footer = struct.pack("<Q", 0) + b"MLVIPAYL"
        test_exe = sb / "zero_len.exe"
        test_exe.write_bytes(stub_data + footer)

        rc, out, err, _ = run_command([test_exe])
        assert rc != 0, "Expected error on 0-byte payload"
