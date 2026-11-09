"""Pytest configuration and fixtures for Mellow Native E2E tests."""

from __future__ import annotations

import sys
from pathlib import Path
import pytest

ROOT_DIR = Path(__file__).resolve().parents[2]
if str(ROOT_DIR) not in sys.path:
    sys.path.insert(0, str(ROOT_DIR))

from tests.e2e.common.env import MELLOW_EXE, ZIG_EXE, temporary_sandbox, make_clean_env


@pytest.fixture(scope="session")
def mellow_binary() -> Path:
    if not MELLOW_EXE.is_file():
        pytest.skip(f"mellow binary not found at {MELLOW_EXE}")
    return MELLOW_EXE


@pytest.fixture(scope="session")
def zig_binary() -> Path:
    if not ZIG_EXE.is_file():
        pytest.skip(f"Zig binary not found at {ZIG_EXE}")
    return ZIG_EXE


@pytest.fixture
def clean_env():
    return make_clean_env()


@pytest.fixture
def sandbox():
    with temporary_sandbox() as sb:
        yield sb
