"""Tier 2 - Feature 12: mellow export CLI Boundaries (Milestone M3)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.env import (
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F12"
MILESTONE = Milestone.M3


def test_b12_export_missing_source_file():
    """Boundary: mellow export with non-existent source file reports file error."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    rc, out, err, _ = run_command([MELLOW_EXE, "export", "missing_file_xyz.mellow", "-o", "out.dll"])
    assert rc != 0, "Expected error on missing source file"


def test_b12_export_missing_o_flag():
    """Boundary: mellow export without -o flag uses sensible default or prints usage."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "mylib.mellow"
        src.write_text("export def f(): i64: return 1\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, "export", src], cwd=sb)
        assert rc in (0, 1)  # Either succeeds with default mylib.dll or prints usage requirement


def test_b12_export_invalid_header_path():
    """Boundary: Specifying impossible header destination path reports clean error."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "lib.mellow"
        src.write_text("export def f(): i64: return 1\n", encoding="utf-8")
        bad_h = sb / "non_existent_folder_xyz" / "deep" / "header.h"

        rc, out, err, _ = run_command([MELLOW_EXE, "export", src, "-o", sb / "lib.dll", "--header", bad_h])
        assert rc != 0


def test_b12_export_overwrite_existing_dll():
    """Boundary: Exporting over an existing DLL file overwrites it cleanly."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "overwrite.mellow"
        src.write_text("export def get_v(): i64: return 42\n", encoding="utf-8")
        target_dll = sb / "overwrite.dll"
        target_dll.write_bytes(b"EXISTING_DATA")

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", target_dll])
        assert rc == 0
        assert target_dll.read_bytes() != b"EXISTING_DATA"


def test_b12_export_non_mellow_extension():
    """Boundary: Exporting a file with .mel extension is accepted."""
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: mellow export CLI command")

    with temporary_sandbox() as sb:
        src = sb / "module.mel"
        src.write_text("export def val(): i64: return 9\n", encoding="utf-8")
        out_dll = sb / "module.dll"

        rc, _, err, _ = run_command([MELLOW_EXE, "export", src, "-o", out_dll])
        assert rc == 0
