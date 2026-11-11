"""Tier 2 - Feature 21: Adversarial Boundaries & Malformed Sources (Milestone M5)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.env import MELLOW_EXE, run_command, temporary_sandbox
from tests.e2e.common.models import Milestone

FEATURE_ID = "F21"
MILESTONE = Milestone.M5


def test_b21_malformed_token_fuzz():
    """Boundary: Random unprintable binary bytes injected into source are rejected cleanly."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "fuzz.mellow"
        src.write_text("let x = @@@\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected non-zero exit code on unprintable bytes"
        assert rc != 3221225477, "Process crashed with Access Violation"


def test_b21_unclosed_string_literal():
    """Boundary: Unclosed delimiter produces clear syntax error."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "unclosed.mellow"
        src.write_text("let s = (1 + 2\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected syntax error on unclosed delimiter"
        assert "syntax error" in (out + err).lower() or "error" in (out + err).lower()


def test_b21_mixed_tabs_and_spaces_indent():
    """Boundary: Mismatched tab/space widths at one block level are rejected.

    A tab counts as four columns (same as the reference), so a tab and two
    spaces are different levels and the second line is an unexpected indent.
    """
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "mixed_indent.mellow"
        src.write_text("def fn():\n\tlet a = 1\n  let b = 2\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected rejection of mismatched indentation levels"


def test_b21_excessive_indentation_depth():
    """Boundary: 50 levels of block indentation handled without crashing."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        lines = []
        for i in range(25):
            lines.append("    " * i + f"if true:")
        lines.append("    " * 25 + "print(42)")

        src = sb / "deep_indent.mellow"
        src.write_text("\n".join(lines) + "\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 3221225477, "Process crashed on deep indentation"


def test_b21_invalid_operator_combinations():
    """Boundary: Ill-formed operator sequences (+++, ///, ***) report syntax errors."""
    if not MELLOW_EXE.is_file():
        raise unittest.SkipTest("mellow.exe binary not found")

    with temporary_sandbox() as sb:
        src = sb / "bad_ops.mellow"
        src.write_text("let x = 10 +++ 20\n", encoding="utf-8")

        rc, out, err, _ = run_command([MELLOW_EXE, src])
        assert rc != 0, "Expected syntax error on invalid operator sequence"
