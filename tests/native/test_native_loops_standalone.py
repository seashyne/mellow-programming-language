"""Standalone C parity for the loop and expression forms added in 2.9.x.

`for ... in range(start, stop, step)` with a negative step, container
iteration, the `**` operator, string escapes and tab indentation all have to
produce the same output on the native runtime and the Python reference CLI.
"""

from __future__ import annotations

import os
import subprocess
import sys
import textwrap
from pathlib import Path

import pytest


ROOT = Path(__file__).resolve().parents[2]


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


def _native_stdout(binary: Path, source: str, cwd: Path) -> str:
    result = _run_native(binary, source, cwd)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


def _run_python(source: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    script = _write_script(source, cwd)
    env = os.environ.copy()
    env["PYTHONPATH"] = os.pathsep.join(
        [str(ROOT / "src"), env.get("PYTHONPATH", "")]
    ).rstrip(os.pathsep)
    return subprocess.run(
        [sys.executable, "-m", "mellowlang", "run", str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        env=env,
        check=False,
    )


def _python_stdout(source: str, cwd: Path) -> str:
    result = _run_python(source, cwd)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


PARITY_CASES = {
    "range_one_arg": """
        for i in range(3):
            print(i)
    """,
    "range_two_args": """
        for i in range(2, 5):
            print(i)
    """,
    "range_positive_step": """
        for i in range(0, 6, 2):
            print(i)
    """,
    "range_negative_step": """
        for i in range(5, 0, -1):
            print(i)
    """,
    "list_iteration": """
        for item in ["a", "b", "c"]:
            print(item)
    """,
    "string_iteration": """
        for ch in "abc":
            print(ch)
    """,
    "nested_loops": """
        for x in [1, 2]:
            for y in [3, 4]:
                print(x * y)
    """,
    "power_operator": """
        print(2 ** 3 ** 2)
        print(-2 ** 2)
        print(2 ** -1)
        print((2 + 3) ** 2)
        print(2 * 3 ** 2)
    """,
    "string_escapes": """
        print("a\\nb")
        print("tab\\tend")
        print("q\\"q")
        print("u\\u00e9")
        print("back\\\\slash")
    """,
    "tab_indentation": "def f():\n\tlet a = 1\n\treturn a\nprint(f())\n",
    "repeat_until": """
        let attempts = 0
        repeat:
            attempts = attempts + 1
        until attempts >= 3
        print(attempts)
    """,
    "count_loop_times": """
        loop 3 times:
            print(count)
    """,
    "count_loop_continue_break": """
        loop 5 times:
            if count == 2:
                continue
            if count == 4:
                break
            print(count)
    """,
    "range_continue": """
        for i in range(5):
            if i == 2:
                continue
            print(i)
    """,
}


@pytest.mark.parametrize("case", sorted(PARITY_CASES))
def test_loop_and_expression_parity(
    native_binary: Path, tmp_path: Path, case: str
) -> None:
    source = PARITY_CASES[case]
    assert _native_stdout(native_binary, source, tmp_path) == _python_stdout(source, tmp_path)


def test_zero_step_range_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    source = "for i in range(0, 5, 0):\n    print(i)\n"
    native_result = _run_native(native_binary, source, tmp_path)
    assert native_result.returncode != 0
    assert "range: step cannot be 0" in native_result.stderr

    python_result = _run_python(source, tmp_path)
    assert python_result.returncode != 0
    assert "range: step cannot be 0" in python_result.stderr


def test_mismatched_tab_indentation_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    source = "def f():\n\tlet a = 1\n  let b = 2\nprint(f())\n"
    native_result = _run_native(native_binary, source, tmp_path)
    assert native_result.returncode != 0
    assert "unexpected indentation" in native_result.stderr

    python_result = _run_python(source, tmp_path)
    assert python_result.returncode != 0
    assert "unexpected indentation" in python_result.stderr
