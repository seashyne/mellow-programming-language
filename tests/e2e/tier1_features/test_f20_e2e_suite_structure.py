"""Tier 1 - Feature 20: E2E Test Suite (Tiers 1-4) (Milestone M5)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_file_exists,
)
from tests.e2e.common.env import ROOT_DIR, run_command
from tests.e2e.common.models import Milestone

FEATURE_ID = "F20"
MILESTONE = Milestone.M5


def test_f20_test_infra_spec_exists():
    """Verify TEST_INFRA.md specification document exists at project root."""
    spec_path = ROOT_DIR / "TEST_INFRA.md"
    assert_file_exists(spec_path)
    content = spec_path.read_text(encoding="utf-8")
    assert "Four-Tier" in content or "Tier 1" in content


def test_f20_runner_script_executable():
    """Verify tests/e2e/run_all.py is executable via Python and supports --help."""
    runner_script = ROOT_DIR / "tests" / "e2e" / "run_all.py"
    assert_file_exists(runner_script)

    import sys
    rc, out, err, _ = run_command([sys.executable, runner_script, "--help"])
    assert rc == 0, f"run_all.py --help failed: {err}"
    assert "--tier" in out
    assert "--feature" in out


def test_f20_tier1_feature_coverage_count():
    """Verify Tier 1 test suite covers all 21 features with >=5 test cases per feature."""
    from tests.e2e.runner import E2ERunner
    from tests.e2e.common.models import TestTier

    runner = E2ERunner()
    tests = runner.discover_tests()
    tier1_tests = [t for t in tests if t.tier == TestTier.TIER1]

    # Must have at least 105 tests in Tier 1 (21 features * 5)
    assert len(tier1_tests) >= 105, f"Expected >= 105 Tier 1 tests, found {len(tier1_tests)}"

    # Check that F01 through F21 are all represented
    feature_ids = {t.feature_id for t in tier1_tests}
    for i in range(1, 22):
        fid = f"F{i:02d}"
        assert fid in feature_ids, f"Feature {fid} missing from Tier 1 coverage"
        count = sum(1 for t in tier1_tests if t.feature_id == fid)
        assert count >= 5, f"Feature {fid} has only {count} tests (minimum 5 required)"


def test_f20_tier2_boundary_coverage_count():
    """Verify Tier 2 boundary test suite exists with >=105 test cases."""
    from tests.e2e.runner import E2ERunner
    from tests.e2e.common.models import TestTier

    runner = E2ERunner()
    tests = runner.discover_tests()
    tier2_tests = [t for t in tests if t.tier == TestTier.TIER2]
    # Check that Tier 2 tests are authored and discoverable
    assert len(tier2_tests) >= 105, f"Expected >= 105 Tier 2 boundary tests, found {len(tier2_tests)}"


def test_f20_tier3_tier4_presence():
    """Verify Tier 3 (pairwise combinations) and Tier 4 (application scenarios) exist."""
    from tests.e2e.runner import E2ERunner
    from tests.e2e.common.models import TestTier

    runner = E2ERunner()
    tests = runner.discover_tests()
    tier3 = [t for t in tests if t.tier == TestTier.TIER3]
    tier4 = [t for t in tests if t.tier == TestTier.TIER4]

    assert len(tier3) >= 15, f"Expected >= 15 Tier 3 combination tests, found {len(tier3)}"
    assert len(tier4) >= 6, f"Expected >= 6 Tier 4 application tests, found {len(tier4)}"
