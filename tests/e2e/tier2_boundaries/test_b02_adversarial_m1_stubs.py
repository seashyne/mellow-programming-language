"""Tier 2 - Adversarial Challenge: Milestone 1 Runtime Stubs (stub_x86_64.exe).

Stress tests payload extraction and bytecode parsing against corrupted, malformed,
and oversized inputs to ensure the stub exits cleanly with non-zero code rather
than crashing with memory corruption or segmentation fault (0xC0000005).
"""

from __future__ import annotations

import os
import struct
import subprocess
import unittest
from pathlib import Path

from tests.e2e.common.env import (
    requires_windows,
    STUB_X86_64,
    is_m1_stubs_available,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F02"
MILESTONE = Milestone.M1

STATUS_ACCESS_VIOLATION = 3221225477  # 0xC0000005


def _craft_mlvi(counts, consts_data=b"", code_data=b"", spans_data=b"", globals_data=b"", funcs_data=b"", events_data=b"", modules_data=b""):
    hdr = b"MLVI0200" + struct.pack("<II", 2, 0)
    src_name = struct.pack("<I", 4) + b"test"
    pipeline = struct.pack("<I", 4) + b"core"
    counts_bytes = struct.pack("<7I", *counts)
    return hdr + src_name + pipeline + counts_bytes + globals_data + funcs_data + events_data + modules_data + consts_data + code_data + spans_data


import uuid


def _run_stub_embedded(sb, payload_bytes, footer_override=None):
    stub_bytes = STUB_X86_64.read_bytes()
    if footer_override is not None:
        data = stub_bytes + payload_bytes + footer_override
    else:
        footer = struct.pack("<Q", len(payload_bytes)) + b"MLVIPAYL"
        data = stub_bytes + payload_bytes + footer
    exe_path = sb / f"embedded_{uuid.uuid4().hex[:8]}.exe"
    exe_path.write_bytes(data)
    proc = subprocess.run([str(exe_path)], capture_output=True, timeout=5)
    return proc.returncode, proc.stdout, proc.stderr


def _run_stub_mvi(sb, mvi_bytes):
    mvi_path = sb / f"test_{uuid.uuid4().hex[:8]}.mvi"
    mvi_path.write_bytes(mvi_bytes)
    proc = subprocess.run([str(STUB_X86_64), str(mvi_path)], capture_output=True, timeout=5)
    return proc.returncode, proc.stdout, proc.stderr


def test_adversarial_stub_corrupted_magic():
    """Verify stub exits cleanly on corrupted MLVI magic."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        bad_payload = b"BOGUS000" + b"\x00" * 64
        rc, out, err = _run_stub_embedded(sb, bad_payload)
        assert rc != 0, "Expected non-zero exit code"
        assert rc != STATUS_ACCESS_VIOLATION, "Stub crashed with Access Violation"

        rc, out, err = _run_stub_mvi(sb, bad_payload)
        assert rc != 0, "Expected non-zero exit code"
        assert rc != STATUS_ACCESS_VIOLATION, "Stub crashed with Access Violation"


def test_adversarial_stub_truncated_magic():
    """Verify stub exits cleanly on truncated magic (< 8 bytes)."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        bad_payload = b"MLVI"
        rc, out, err = _run_stub_embedded(sb, bad_payload)
        assert rc != 0, "Expected non-zero exit code"
        assert rc != STATUS_ACCESS_VIOLATION, "Stub crashed with Access Violation"


def test_adversarial_stub_oversized_payload_len_uint64():
    """Verify stub exits cleanly when payload_len field exceeds 32-bit and 64-bit bounds."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        # Sign bit set in 32-bit (0x80000000)
        footer_sign = struct.pack("<Q", 0x80000000) + b"MLVIPAYL"
        rc, _, _ = _run_stub_embedded(sb, b"A", footer_override=footer_sign)
        assert rc != 0 and rc != STATUS_ACCESS_VIOLATION, "Failed on 0x80000000 payload length"

        # 32-bit wrap around (0x100000000 + 10)
        footer_wrap = struct.pack("<Q", 0x100000000 + 10) + b"MLVIPAYL"
        rc, _, _ = _run_stub_embedded(sb, b"A", footer_override=footer_wrap)
        assert rc != 0 and rc != STATUS_ACCESS_VIOLATION, "Failed on wrapped payload length"

        # Max uint64 - 16
        footer_max = struct.pack("<Q", 0xFFFFFFFFFFFFFFF0) + b"MLVIPAYL"
        rc, _, _ = _run_stub_embedded(sb, b"A", footer_override=footer_max)
        assert rc != 0 and rc != STATUS_ACCESS_VIOLATION, "Failed on max uint64 payload length"


def test_adversarial_stub_corrupted_instruction_stream():
    """Verify invalid opcodes and out-of-bounds operands trigger clean runtime error, not crash."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        # Invalid opcode 255
        bad_op = _craft_mlvi([0, 1, 0, 0, 0, 0, 0], code_data=b"\xFF" + struct.pack("<iii", 0, 0, 0))
        rc, _, err = _run_stub_embedded(sb, bad_op)
        assert rc != 0, "Expected non-zero exit code on invalid opcode"
        assert rc != STATUS_ACCESS_VIOLATION, "Crashed on invalid opcode"

        # Push const out of bounds (MOP_PUSH_CONST = 1)
        oob_const = _craft_mlvi([0, 1, 0, 0, 0, 0, 0], code_data=b"\x01" + struct.pack("<iii", 10, 0, 0))
        rc, _, err = _run_stub_embedded(sb, oob_const)
        assert rc != 0, "Expected non-zero exit code on push_const out of bounds"
        assert rc != STATUS_ACCESS_VIOLATION, "Crashed on push_const out of bounds"

        # Division by zero (MOP_DIV = 7)
        consts_div = b"\x02" + struct.pack("<q", 10) + b"\x02" + struct.pack("<q", 0)
        insns_div = (
            b"\x01" + struct.pack("<iii", 0, 0, 0) +
            b"\x01" + struct.pack("<iii", 1, 0, 0) +
            b"\x07" + struct.pack("<iii", 0, 0, 0)
        )
        div_zero = _craft_mlvi([2, 3, 0, 0, 0, 0, 0], consts_data=consts_div, code_data=insns_div)
        rc, _, err = _run_stub_embedded(sb, div_zero)
        assert rc != 0, "Expected non-zero exit code on division by zero"
        assert rc != STATUS_ACCESS_VIOLATION, "Crashed on division by zero"


def test_adversarial_stub_table_count_alloc_failure():
    """Adversarial stress: Oversized table counts (0xFFFFFFFF, boundary counts) larger than payload must exit cleanly with code 1."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        for count_val in [10000, 0x80000000, 0xFFFFFFFF]:
            tables = [
                ("consts", [count_val, 0, 0, 0, 0, 0, 0]),
                ("code", [0, count_val, 0, 0, 0, 0, 0]),
                ("spans", [0, 0, count_val, 0, 0, 0, 0]),
                ("globals", [0, 0, 0, count_val, 0, 0, 0]),
                ("functions", [0, 0, 0, 0, count_val, 0, 0]),
                ("events", [0, 0, 0, 0, 0, count_val, 0]),
                ("modules", [0, 0, 0, 0, 0, 0, count_val]),
            ]

            for tbl_name, counts in tables:
                payload = _craft_mlvi(counts)
                rc, out, err = _run_stub_embedded(sb, payload)
                assert rc != STATUS_ACCESS_VIOLATION, (
                    f"STUB CRASHED with Access Violation (0xC0000005) when table '{tbl_name}' count is {hex(count_val)} (embedded)!"
                )
                assert rc != 0, f"Expected non-zero exit on corrupted table '{tbl_name}'"

                rc_mvi, _, _ = _run_stub_mvi(sb, payload)
                assert rc_mvi != STATUS_ACCESS_VIOLATION, (
                    f"STUB CRASHED with Access Violation (0xC0000005) when table '{tbl_name}' count is {hex(count_val)} (mvi)!"
                )
                assert rc_mvi != 0, f"Expected non-zero exit on corrupted table '{tbl_name}' (mvi)"


def test_adversarial_stub_malformed_string_const_length():
    """Verify stub exits cleanly without crash when string constant length is adversarial."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    with temporary_sandbox() as sb:
        for slen in [0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 100000]:
            const_data = b"\x04" + struct.pack("<I", slen) + b"hello"
            p = _craft_mlvi([1, 0, 0, 0, 0, 0, 0], consts_data=const_data)
            rc, _, _ = _run_stub_embedded(sb, p)
            assert rc != 0 and rc != STATUS_ACCESS_VIOLATION, f"Crashed on string length {hex(slen)} (embedded)"
            rc_mvi, _, _ = _run_stub_mvi(sb, p)
            assert rc_mvi != 0 and rc_mvi != STATUS_ACCESS_VIOLATION, f"Crashed on string length {hex(slen)} (mvi)"


def test_adversarial_stub_truncated_stream_fuzzing():
    """Verify stub never crashes when valid bytecode is chopped at arbitrary byte boundaries."""
    requires_windows()
    if not is_m1_stubs_available():
        raise unittest.SkipTest("Requires Milestone M1 stubs")

    valid_mlvi = _craft_mlvi(
        [1, 1, 0, 0, 0, 0, 0],
        consts_data=b"\x02" + struct.pack("<q", 42),
        code_data=b"\x01" + struct.pack("<iii", 0, 0, 0),
    )
    with temporary_sandbox() as sb:
        for cut in range(len(valid_mlvi) + 1):
            truncated = valid_mlvi[:cut]
            rc, _, _ = _run_stub_mvi(sb, truncated)
            assert rc != STATUS_ACCESS_VIOLATION, f"Crashed on truncated stream cut at {cut}/{len(valid_mlvi)}"



