"""Native C support for `repeat ... until` and counted `loop` forms.

These statements were documented but only the Python parser knew them; the
native compiler rejected them with "unknown variable". The lowering here is
plain jumps, so the tests check the observable output plus break/continue
inside each form and the diagnostics for malformed input.
"""

from __future__ import annotations

import subprocess
import textwrap
from pathlib import Path

import pytest


def _write_script(source: str, cwd: Path) -> Path:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    return script


def _run_native(binary: Path, source: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    script = _write_script(source, cwd)
    return subprocess.run(
        [str(binary), "run", str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        check=False,
    )


def _stdout(binary: Path, source: str, cwd: Path) -> str:
    result = _run_native(binary, source, cwd)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


CASES = {
    "repeat_basic": (
        """
        let attempts = 0
        repeat:
            attempts = attempts + 1
        until attempts >= 3
        print(attempts)
        """,
        "3\n",
    ),
    "repeat_runs_at_least_once": (
        """
        let n = 0
        repeat:
            n = n + 1
        until n > 0
        print(n)
        """,
        "1\n",
    ),
    "repeat_continue": (
        """
        let n = 0
        repeat:
            n = n + 1
            if n == 2:
                continue
            print(n)
        until n >= 3
        """,
        "1\n3\n",
    ),
    "repeat_break": (
        """
        let n = 0
        repeat:
            n = n + 1
            if n == 2:
                break
        until n >= 10
        print(n)
        """,
        "2\n",
    ),
    "loop_times": (
        """
        loop 3 times:
            print(count)
        """,
        "0\n1\n2\n",
    ),
    "loop_times_continue_break": (
        """
        loop 5 times:
            if count == 2:
                continue
            if count == 4:
                break
            print(count)
        """,
        "0\n1\n3\n",
    ),
    "loop_count_less_than": (
        """
        loop count < 3:
            print(count)
        """,
        "0\n1\n2\n",
    ),
    "loop_count_expression": (
        """
        let limit = 1 + 1
        loop count < limit:
            print(count)
        """,
        "0\n1\n",
    ),
    "count_loop_nested": (
        """
        let total = 0
        loop 3 times:
            let i = 0
            while i < 2:
                total = total + count
                i = i + 1
        print(total)
        """,
        "6\n",
    ),
}


@pytest.mark.parametrize("case", sorted(CASES))
def test_repeat_and_counted_loops(native_binary: Path, tmp_path: Path, case: str) -> None:
    source, expected = CASES[case]
    assert _stdout(native_binary, source, tmp_path) == expected


def test_repeat_without_until_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    result = _run_native(
        native_binary,
        """
        repeat:
            print(1)
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "expected 'until <condition>' after repeat body" in result.stderr


def test_unsupported_loop_form_names_the_alternatives(
    native_binary: Path, tmp_path: Path
) -> None:
    result = _run_native(
        native_binary,
        """
        let hp = 2
        loop hp > 0:
            hp = hp - 1
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "unsupported loop form" in result.stderr
    assert "loop N times:" in result.stderr
