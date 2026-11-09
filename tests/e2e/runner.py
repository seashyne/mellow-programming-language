"""E2E Test Runner Engine for Mellow Native.

Executes 4-tier test suites, handles milestone progressive testability,
and provides detailed CLI reporting with exit code semantics.
"""

from __future__ import annotations

import argparse
import importlib
import inspect
import json
import os
import sys
import time
import traceback
import unittest
from pathlib import Path
from typing import Dict, List, Optional, Tuple

from .common.models import Milestone, TestCase, TestResult, TestStatus, TestTier

# Color codes for terminal reporting
RESET = "\033[0m"
BOLD = "\033[1m"
GREEN = "\033[32m"
RED = "\033[31m"
YELLOW = "\033[33m"
CYAN = "\033[36m"
MAGENTA = "\033[35m"
DIM = "\033[2m"


class E2ERunner:
    def __init__(self, e2e_dir: Optional[Path] = None):
        self.e2e_dir = e2e_dir or Path(__file__).resolve().parent
        self.test_cases: List[TestCase] = []
        self.results: List[TestResult] = []

    def discover_tests(self) -> List[TestCase]:
        """Discovers all test cases across tier1..tier4 subdirectories."""
        self.test_cases.clear()
        tier_dirs = [
            ("tier1_features", TestTier.TIER1),
            ("tier2_boundaries", TestTier.TIER2),
            ("tier3_combinations", TestTier.TIER3),
            ("tier4_applications", TestTier.TIER4),
        ]

        # Add e2e_dir parent to sys.path so package imports resolve cleanly
        project_root = self.e2e_dir.parents[1]
        if str(project_root) not in sys.path:
            sys.path.insert(0, str(project_root))

        for dir_name, tier in tier_dirs:
            target_dir = self.e2e_dir / dir_name
            if not target_dir.is_dir():
                continue

            test_files = sorted(target_dir.glob("test_*.py"))
            for tf in test_files:
                module_name = f"tests.e2e.{dir_name}.{tf.stem}"
                try:
                    mod = importlib.import_module(module_name)
                except Exception as exc:
                    print(f"{RED}[DISCOVERY ERROR]{RESET} Failed to load {module_name}: {exc}")
                    traceback.print_exc()
                    continue

                # Inspect module functions
                for attr_name in dir(mod):
                    if not attr_name.startswith("test_"):
                        continue
                    obj = getattr(mod, attr_name)
                    if not callable(obj):
                        continue

                    # Extract metadata from function or module defaults
                    feature_id = getattr(obj, "__feature_id__", getattr(mod, "FEATURE_ID", "F00"))
                    milestone = getattr(obj, "__milestone__", getattr(mod, "MILESTONE", Milestone.M5))
                    description = getattr(obj, "__doc__", "") or f"{tf.stem}::{attr_name}"
                    test_id = f"{dir_name}::{tf.stem}::{attr_name}"

                    tc = TestCase(
                        id=test_id,
                        name=attr_name,
                        tier=tier,
                        feature_id=feature_id,
                        milestone=milestone,
                        description=description.strip(),
                        fn=obj,
                    )
                    self.test_cases.append(tc)

        return self.test_cases

    def run(
        self,
        tier_filter: Optional[str] = None,
        feature_filter: Optional[str] = None,
        milestone_filter: Optional[str] = None,
        keyword_filter: Optional[str] = None,
        verbose: bool = False,
        strict: bool = False,
    ) -> int:
        """Executes selected test cases and prints formatted summary."""
        if not self.test_cases:
            self.discover_tests()

        filtered_tests = self.test_cases
        if tier_filter:
            filtered_tests = [tc for tc in filtered_tests if tier_filter.lower() in tc.tier.value.lower()]
        if feature_filter:
            filtered_tests = [tc for tc in filtered_tests if feature_filter.lower() in tc.feature_id.lower()]
        if milestone_filter:
            filtered_tests = [tc for tc in filtered_tests if milestone_filter.lower() in tc.milestone.name.lower()]
        if keyword_filter:
            kw = keyword_filter.lower()
            filtered_tests = [tc for tc in filtered_tests if kw in tc.id.lower() or kw in tc.name.lower()]

        print(f"\n{BOLD}{CYAN}======================================================================{RESET}")
        print(f"{BOLD}{CYAN}               MELLOW NATIVE E2E TEST RUNNER                          {RESET}")
        print(f"{BOLD}{CYAN}======================================================================{RESET}")
        print(f"Total discovered tests: {len(self.test_cases)}")
        print(f"Selected tests to run : {len(filtered_tests)}")
        if strict:
            print(f"{YELLOW}Mode: STRICT (skips treated as failures){RESET}")
        print(f"{CYAN}----------------------------------------------------------------------{RESET}\n")

        self.results.clear()
        start_all = time.perf_counter()

        for idx, tc in enumerate(filtered_tests, 1):
            sys.stdout.write(f"[{idx:3d}/{len(filtered_tests)}] {tc.tier.name} | {tc.feature_id:4s} | {tc.name} ... ")
            sys.stdout.flush()

            t0 = time.perf_counter()
            status = TestStatus.PASSED
            msg = ""
            try:
                # Execute test function
                # Support 0-arg callable
                sig = inspect.signature(tc.fn)
                if len(sig.parameters) == 0:
                    tc.fn()
                else:
                    # If function requires fixture or temp dir, pass temporary sandbox if needed
                    tc.fn()
            except unittest.SkipTest as st:
                status = TestStatus.SKIPPED
                msg = str(st)
            except Exception as exc:
                # Check for pytest.skip
                if type(exc).__name__ == "Skipped":
                    status = TestStatus.SKIPPED
                    msg = str(exc)
                else:
                    status = TestStatus.FAILED
                    msg = f"{type(exc).__name__}: {exc}"
            duration = time.perf_counter() - t0

            res = TestResult(
                test_id=tc.id,
                name=tc.name,
                tier=tc.tier,
                feature_id=tc.feature_id,
                milestone=tc.milestone,
                status=status,
                duration_s=duration,
                message=msg,
            )
            self.results.append(res)

            if status == TestStatus.PASSED:
                print(f"{GREEN}[PASS]{RESET} {DIM}({duration:.3f}s){RESET}")
            elif status == TestStatus.SKIPPED:
                print(f"{YELLOW}[SKIP]{RESET} {DIM}{msg}{RESET}")
            else:
                print(f"{RED}[FAIL]{RESET} {DIM}({duration:.3f}s){RESET}")
                if verbose or True:
                    print(f"    {RED}Error: {msg}{RESET}")

        total_elapsed = time.perf_counter() - start_all
        return self._print_summary(total_elapsed, strict)

    def _print_summary(self, total_time: float, strict: bool) -> int:
        passed = sum(1 for r in self.results if r.status == TestStatus.PASSED)
        skipped = sum(1 for r in self.results if r.status == TestStatus.SKIPPED)
        failed = sum(1 for r in self.results if r.status == TestStatus.FAILED)
        total = len(self.results)

        print(f"\n{BOLD}{CYAN}======================================================================{RESET}")
        print(f"{BOLD}{CYAN}                           SUMMARY BREAKDOWN                          {RESET}")
        print(f"{BOLD}{CYAN}======================================================================{RESET}")

        # Tier breakdown
        for tier in TestTier:
            tier_results = [r for r in self.results if r.tier == tier]
            if tier_results:
                t_pass = sum(1 for r in tier_results if r.status == TestStatus.PASSED)
                t_skip = sum(1 for r in tier_results if r.status == TestStatus.SKIPPED)
                t_fail = sum(1 for r in tier_results if r.status == TestStatus.FAILED)
                print(f"{BOLD}{tier.value}:{RESET} Total: {len(tier_results):3d} | "
                      f"{GREEN}Pass: {t_pass:3d}{RESET} | "
                      f"{YELLOW}Skip: {t_skip:3d}{RESET} | "
                      f"{RED}Fail: {t_fail:3d}{RESET}")

        print(f"{CYAN}----------------------------------------------------------------------{RESET}")
        print(f"Total Tests Executed : {total}")
        print(f"Passed               : {GREEN}{passed}{RESET}")
        print(f"Skipped (Pending)    : {YELLOW}{skipped}{RESET}")
        print(f"Failed               : {RED}{failed}{RESET}")
        print(f"Total Execution Time : {total_time:.2f} seconds")

        if failed > 0:
            print(f"\n{RED}{BOLD}[FAILURE] {failed} test(s) failed.{RESET}")
            return 1

        if strict and skipped > 0:
            print(f"\n{RED}{BOLD}[FAILURE] Strict mode active: {skipped} test(s) were skipped.{RESET}")
            return 1

        print(f"\n{GREEN}{BOLD}[SUCCESS] All executed tests passed!{RESET}")
        return 0

    def dump_json(self, path: Path | str) -> None:
        """Saves detailed test execution metrics to a JSON report."""
        report = {
            "timestamp": time.time(),
            "total": len(self.results),
            "passed": sum(1 for r in self.results if r.status == TestStatus.PASSED),
            "skipped": sum(1 for r in self.results if r.status == TestStatus.SKIPPED),
            "failed": sum(1 for r in self.results if r.status == TestStatus.FAILED),
            "results": [
                {
                    "test_id": r.test_id,
                    "name": r.name,
                    "tier": r.tier.name,
                    "feature_id": r.feature_id,
                    "milestone": r.milestone.name,
                    "status": r.status.value,
                    "duration_s": r.duration_s,
                    "message": r.message,
                }
                for r in self.results
            ],
        }
        Path(path).write_text(json.dumps(report, indent=2), encoding="utf-8")
