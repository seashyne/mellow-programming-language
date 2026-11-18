"""Tier 3 - Combination 12: mellow build + JSON & SQLite Data Processing (M4 + Data)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.env import MELLOW_EXE, is_m4_build_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "C12"
MILESTONE = Milestone.M4


def test_c12_compiled_binary_sqlite_and_json():
    """Verify application compiled with mellow build executes embedded SQLite queries standalone."""
    requires_windows()
    if not is_m4_build_available():
        raise unittest.SkipTest("Requires Milestone M4: native AOT mellow build")

    with temporary_sandbox() as sb:
        src = sb / "db_app.mellow"
        src.write_text("""
let db = data_sqlite_open("test_vault.db")
data_sqlite_execute(db, "CREATE TABLE logs (id INTEGER PRIMARY KEY, msg TEXT);")
data_sqlite_execute(db, "INSERT INTO logs (msg) VALUES ('first_entry');")
let rows = data_sqlite_query(db, "SELECT msg FROM logs;")
print(rows)
""", encoding="utf-8")
        out_exe = sb / "db_app.exe"

        rc, _, err, _ = run_command([MELLOW_EXE, "build", src, "-o", out_exe])
        assert_exit_code(rc, 0, f"Build failed: {err}")

        rc_run, out_run, _, _ = run_command([out_exe], cwd=sb)
        assert_exit_code(rc_run, 0)
        assert_stdout_contains(out_run, "first_entry")
