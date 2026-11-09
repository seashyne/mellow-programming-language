"""Data models for test case registration, execution, and reporting."""

from __future__ import annotations

import dataclasses
from enum import Enum
from typing import Any, Callable, Optional


class TestStatus(str, Enum):
    PASSED = "PASSED"
    FAILED = "FAILED"
    SKIPPED = "SKIPPED"
    ERROR = "ERROR"


class TestTier(str, Enum):
    TIER1 = "Tier 1: Feature Coverage"
    TIER2 = "Tier 2: Boundary & Corner Cases"
    TIER3 = "Tier 3: Cross-Feature Combinations"
    TIER4 = "Tier 4: Real-World Applications"


class Milestone(str, Enum):
    M1 = "Milestone 1 (Self-Contained Toolchain & Stubs)"
    M2 = "Milestone 2 (Universal C ABI FFI)"
    M3 = "Milestone 3 (C ABI Shared Library Export)"
    M4 = "Milestone 4 (Native AOT mellow build)"
    M5 = "Milestone 5 (E2E Verification & Hardening)"


@dataclasses.dataclass
class TestCase:
    id: str
    name: str
    tier: TestTier
    feature_id: str
    milestone: Milestone
    description: str
    fn: Callable[[], Any]
    tags: list[str] = dataclasses.field(default_factory=list)


@dataclasses.dataclass
class TestResult:
    test_id: str
    name: str
    tier: TestTier
    feature_id: str
    milestone: Milestone
    status: TestStatus
    duration_s: float
    message: str = ""
    stdout: str = ""
    stderr: str = ""
