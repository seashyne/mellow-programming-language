"""List slicing parity between the native and Python engines.

`values[1:4]`, `values[:2]` and `values[2:]` are documented in the syntax
reference. The native expression parser used to stop at the colon with
"expected ']' after index"; the Python IR refused SliceExpr outright. Both now
lower to the `list.slice` host call, so the same source has to print the same
thing on either engine.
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


def _python_stdout(source: str, cwd: Path) -> str:
    script = _write_script(source, cwd)
    env = os.environ.copy()
    env["PYTHONPATH"] = os.pathsep.join(
        [str(ROOT / "src"), env.get("PYTHONPATH", "")]
    ).rstrip(os.pathsep)
    result = subprocess.run(
        [sys.executable, "-m", "mellowlang", "run", str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        env=env,
        check=False,
    )
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


CASES = {
    "middle": """
        let values = [0, 1, 2, 3, 4]
        print(values[1:4])
    """,
    "from_start": """
        let values = [0, 1, 2, 3, 4]
        print(values[:2])
    """,
    "to_end": """
        let values = [0, 1, 2, 3, 4]
        print(values[2:])
    """,
    "whole_list": """
        let values = [0, 1, 2, 3, 4]
        print(values[:])
    """,
    "negative_start": """
        let values = [0, 1, 2, 3, 4]
        print(values[-2:])
    """,
    "empty_result": """
        let values = [0, 1, 2, 3, 4]
        print(values[:0])
        print(values[10:])
    """,
    "out_of_range_end": """
        let values = [0, 1, 2]
        print(values[1:99])
    """,
    "slice_of_expression": """
        let values = [0, 1, 2, 3]
        print(values[1 + 1:])
    """,
}


@pytest.mark.parametrize("case", sorted(CASES))
def test_slice_parity(native_binary: Path, tmp_path: Path, case: str) -> None:
    source = CASES[case]
    assert _native_stdout(native_binary, source, tmp_path) == _python_stdout(
        source, tmp_path
    )


def test_slice_step_is_rejected_natively(native_binary: Path, tmp_path: Path) -> None:
    result = _run_native(
        native_binary,
        """
        let values = [1, 2, 3]
        print(values[0:2:1])
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "slice step is not supported" in result.stderr
