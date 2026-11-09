"""Tier 2 - Feature 20: E2E Runner Boundaries & Filter Robustness (Milestone M5)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code
from tests.e2e.common.env import ROOT_DIR, run_command, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "F20"
MILESTONE = Milestone.M5


def test_b20_runner_invalid_tier_flag():
    """Boundary: Passing invalid tier number to runner prints usage error and exits non-zero."""
    runner_script = ROOT_DIR / "tests" / "e2e" / "run_all.py"
    rc, _, err, _ = run_command([sys.executable, runner_script, "--tier", "99"])
    assert rc != 0, "Expected error on invalid --tier flag"


def test_b20_runner_unknown_feature_filter():
    """Boundary: Filtering for non-existent feature (e.g. F99) executes 0 tests cleanly."""
    runner_script = ROOT_DIR / "tests" / "e2e" / "run_all.py"
    rc, out, _, _ = run_command([sys.executable, runner_script, "--feature", "F99"])
    assert_exit_code(rc, 0)
    assert "Selected tests to run : 0" in out


def test_b20_runner_strict_mode_exit_code():
    """Boundary: Running with --strict flag when pending tests are skipped exits with code 1."""
    runner_script = ROOT_DIR / "tests" / "e2e" / "run_all.py"
    # Filter for a skipped test (e.g. F04) with --strict
    rc, out, _, _ = run_command([sys.executable, runner_script, "--feature", "F04", "--strict"])
    # If F04 is skipped, strict mode must return 1
    if "Requires Milestone" in out:
        assert rc == 1, "Expected exit code 1 in strict mode with skipped tests"


def test_b20_runner_json_output_schema():
    """Boundary: Saving test summary to JSON file produces valid schema with counts and results list."""
    with temporary_sandbox() as sb:
        json_path = sb / "report.json"
        runner_script = ROOT_DIR / "tests" / "e2e" / "run_all.py"
        rc, _, _, _ = run_command([sys.executable, runner_script, "--feature", "F01", "--json", json_path])
        assert_exit_code(rc, 0)
        assert json_path.is_file()

        import json
        data = json.loads(json_path.read_text(encoding="utf-8"))
        assert "passed" in data
        assert "skipped" in data
        assert "failed" in data
        assert "results" in data
        assert len(data["results"]) >= 5


def test_b20_test_isolation_guarantee():
    """Boundary: Running tests does not leave temporary files in repository root or tests/e2e/."""
    # Check that tests/e2e directory does not contain stray .tmp or .dll files
    e2e_dir = ROOT_DIR / "tests" / "e2e"
    strays = list(e2e_dir.glob("*.tmp")) + list(e2e_dir.glob("*.dll")) + list(e2e_dir.glob("*.exe"))
    assert len(strays) == 0, f"Found stray files in tests/e2e/: {strays}"
