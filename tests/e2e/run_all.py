"""CLI entrypoint for running the Mellow Native E2E Test Suite."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

# Ensure root directory is on sys.path
ROOT_DIR = Path(__file__).resolve().parents[2]
if str(ROOT_DIR) not in sys.path:
    sys.path.insert(0, str(ROOT_DIR))

from tests.e2e.runner import E2ERunner


def main() -> int:
    parser = argparse.ArgumentParser(description="Mellow Native E2E Test Runner")
    parser.add_argument("--tier", choices=["1", "2", "3", "4"], help="Filter by tier number (1, 2, 3, or 4)")
    parser.add_argument("--feature", help="Filter by feature ID (e.g. F01, F02, B01, etc.)")
    parser.add_argument("--milestone", help="Filter by milestone (M1, M2, M3, M4, M5)")
    parser.add_argument("-k", "--keyword", help="Filter by test name or ID keyword")
    parser.add_argument("-v", "--verbose", action="store_true", help="Enable verbose failure reporting")
    parser.add_argument("--strict", action="store_true", help="Fail if any milestone tests are skipped")
    parser.add_argument("--json", help="Path to write JSON execution summary report")

    args = parser.parse_args()

    tier_map = {
        "1": "Tier 1",
        "2": "Tier 2",
        "3": "Tier 3",
        "4": "Tier 4",
    }
    tier_filter = tier_map.get(args.tier)

    runner = E2ERunner()
    exit_code = runner.run(
        tier_filter=tier_filter,
        feature_filter=args.feature,
        milestone_filter=args.milestone,
        keyword_filter=args.keyword,
        verbose=args.verbose,
        strict=args.strict,
    )

    if args.json:
        runner.dump_json(args.json)
        print(f"Saved execution report to {args.json}")

    return exit_code


if __name__ == "__main__":
    sys.exit(main())
