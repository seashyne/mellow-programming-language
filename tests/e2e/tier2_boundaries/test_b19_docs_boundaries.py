"""Tier 2 - Feature 19: Documentation Structure & Verification Boundaries (Milestone M4)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.env import ROOT_DIR
from tests.e2e.common.models import Milestone

FEATURE_ID = "F19"
MILESTONE = Milestone.M4


def test_b19_docs_no_broken_markdown_links():
    """Boundary: Verifying markdown files do not reference broken relative targets."""
    doc = ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")

    content = doc.read_text(encoding="utf-8")
    import re
    links = re.findall(r"\[.*?\]\((.*?)\)", content)
    for l in links:
        if l.startswith("http") or l.startswith("#"):
            continue
        target = (doc.parent / l).resolve()
        # Verify link target exists if pointing to local file
        assert target.exists(), f"Broken relative doc link: {l}"


def test_b19_docs_code_snippets_syntactically_valid():
    """Boundary: Verifying code blocks in documentation have proper matching quotes."""
    doc = ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")

    content = doc.read_text(encoding="utf-8")
    assert content.count("```") % 2 == 0, "Unclosed code fence in documentation"


def test_b19_docs_cli_command_accuracy():
    """Boundary: Verifying documentation specifies exact command invocations."""
    doc = ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")

    content = doc.read_text(encoding="utf-8")
    assert "mellow build" in content
    assert "mellow export" in content


def test_b19_docs_table_of_contents():
    """Boundary: Verifying documentation contains multiple structured sections."""
    doc = ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")

    content = doc.read_text(encoding="utf-8")
    assert content.count("#") >= 5, "Documentation lacks expected heading structure"


def test_b19_docs_file_size_and_readability():
    """Boundary: Documentation file is comprehensive (> 1KB in size)."""
    doc = ROOT_DIR / "docs" / "NATIVE_TOOLCHAIN.md"
    if not doc.is_file():
        raise unittest.SkipTest("Requires Milestone M4: docs/NATIVE_TOOLCHAIN.md")

    assert doc.stat().st_size > 1000, "Documentation file is too brief"
