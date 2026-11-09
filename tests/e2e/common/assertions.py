"""Assertion helpers and detailed diff reporting for E2E tests."""

from __future__ import annotations

import difflib
import re
from pathlib import Path
from typing import List, Optional

from .pe_checker import inspect_pe


class TestAssertionError(AssertionError):
    pass


def assert_exit_code(actual: int, expected: int, context: str = "") -> None:
    if actual != expected:
        msg = f"Expected exit code {expected}, got {actual}."
        if context:
            msg += f" Context: {context}"
        raise TestAssertionError(msg)


def assert_stdout_contains(stdout: str, snippet: str, context: str = "") -> None:
    if snippet not in stdout:
        msg = f"Expected snippet {snippet!r} not found in stdout:\n---\n{stdout}\n---"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_stdout_matches(stdout: str, pattern: str, context: str = "") -> None:
    if not re.search(pattern, stdout):
        msg = f"Pattern {pattern!r} did not match stdout:\n---\n{stdout}\n---"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_stdout_exact(actual: str, expected: str, context: str = "") -> None:
    norm_actual = actual.replace("\r\n", "\n").strip()
    norm_expected = expected.replace("\r\n", "\n").strip()
    if norm_actual != norm_expected:
        diff = "\n".join(
            difflib.unified_diff(
                norm_expected.splitlines(),
                norm_actual.splitlines(),
                fromfile="expected",
                tofile="actual",
            )
        )
        msg = f"Stdout did not match expected.\nDiff:\n{diff}"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_stderr_contains(stderr: str, snippet: str, context: str = "") -> None:
    if snippet.lower() not in stderr.lower():
        msg = f"Expected error snippet {snippet!r} not found in stderr:\n---\n{stderr}\n---"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_file_exists(path: Path | str, context: str = "") -> None:
    p = Path(path)
    if not p.is_file():
        msg = f"Expected file to exist: {p}"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_pe_machine(path: Path | str, expected_arch: str, context: str = "") -> None:
    info = inspect_pe(path)
    if not info.is_valid_pe:
        msg = f"File is not a valid PE binary: {path} ({info.error_message})"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)

    if info.machine_name.lower() != expected_arch.lower():
        msg = f"Expected PE machine {expected_arch!r}, got {info.machine_name!r} (code 0x{info.machine_code:04X}) for {path}"
        if context:
            msg += f"\nContext: {context}"
        raise TestAssertionError(msg)


def assert_valid_c_header(content: str, expected_functions: List[str]) -> None:
    """Verifies that generated header content has standard header guards and declarations."""
    if "#ifndef" not in content or "#endif" not in content:
        raise TestAssertionError("Missing standard header guards (#ifndef / #endif)")
    if 'extern "C"' not in content:
        raise TestAssertionError('Missing extern "C" guard for C++ compatibility')
    for fn in expected_functions:
        if fn not in content:
            raise TestAssertionError(f"Expected exported C function signature {fn!r} missing from header")
