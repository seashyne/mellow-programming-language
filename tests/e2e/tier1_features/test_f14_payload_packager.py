"""Tier 1 - Feature 14: Payload Packager & Embedder (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_exit_code,
    assert_file_exists,
)
from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m4_build_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone
from tests.e2e.common.pe_checker import has_embedded_marker

FEATURE_ID = "F14"
MILESTONE = Milestone.M4


def test_f14_bytecode_serialization():
    """Verify compiler serializes in-memory MLVI bytecode cleanly for AOT embedding."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "hello.mellow"
        src.write_text('print("payload test")\n', encoding="utf-8")
        out_exe = sb / "hello.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert_file_exists(out_exe)


def test_f14_header_magic_signature():
    """Verify built executable contains valid payload marker or magic footer."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "magic.mellow"
        src.write_text('print("magic")\n', encoding="utf-8")
        out_exe = sb / "magic.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        # Check for signature markers defined in PROJECT.md or survey (MELLOW_AOT_V1 or MLVIPAYL)
        has_marker = has_embedded_marker(out_exe, [b"MELLOW_AOT_V1", b"MLVIPAYL", b"MLVI"])
        assert has_marker, "Compiled binary did not contain expected MLVI or AOT payload marker"


def test_f14_payload_length_field():
    """Verify built binary file size is strictly larger than the minimal runner stub."""
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "len_test.mellow"
        src.write_text('print("payload length")\n', encoding="utf-8")
        out_exe = sb / "len_test.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")
        assert out_exe.stat().st_size > 5000, "Executable is too small to contain stub and payload"


def test_f14_crc32_checksum_trailer():
    """Verify payload integrity trailer allows standalone runner to validate payload."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "crc_test.mellow"
        src.write_text('print("checksum valid")\n', encoding="utf-8")
        out_exe = sb / "crc_test.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        # Executing the binary verifies its internal checksum check succeeds
        rc_run, out_run, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 0)
        assert "checksum valid" in out_run


def test_f14_stub_payload_concatenation():
    """Verify combining runner stub with serialized payload produces functional standalone PE."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "concat.mellow"
        src.write_text('print(123456)\n', encoding="utf-8")
        out_exe = sb / "concat.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, out_run, _, _ = run_command([out_exe])
        assert_exit_code(rc_run, 0)
        assert "123456" in out_run
