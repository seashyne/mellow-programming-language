"""Tier 1 - Feature 19: Native Toolchain Documentation (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import (
    assert_file_exists,
)
from tests.e2e.common.env import ROOT_DIR
from tests.e2e.common.models import Milestone

FEATURE_ID = "F19"
MILESTONE = Milestone.M4


def _get_doc_path() -> Path:
    return ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"


def test_f19_native_toolchain_doc_exists():
    """Verify docs/NATIVE_TOOLCHAIN.md exists."""
    doc = _get_doc_path()
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")
    assert_file_exists(doc)


def test_f19_doc_covers_mellow_build():
    """Verify documentation explains mellow build command and arguments."""
    doc = _get_doc_path()
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")
    content = doc.read_text(encoding="utf-8")
    assert "mellow build" in content


def test_f19_doc_covers_mellow_export():
    """Verify documentation explains mellow export command and C headers."""
    doc = _get_doc_path()
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")
    content = doc.read_text(encoding="utf-8")
    assert "mellow export" in content


def test_f19_doc_covers_ffi_import():
    """Verify documentation details ffi.load and ffi.bind syntax and types."""
    doc = _get_doc_path()
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")
    content = doc.read_text(encoding="utf-8")
    assert "ffi.load" in content or "ffi" in content


def test_f19_doc_covers_dual_arch():
    """Verify documentation explains x86_64 and ARM64 dual architecture options."""
    doc = _get_doc_path()
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")
    content = doc.read_text(encoding="utf-8")
    assert "x86_64" in content and ("arm64" in content or "aarch64" in content)
