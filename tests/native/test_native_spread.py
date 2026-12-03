"""List spread parity: `[1, *xs, 4]` on both engines.

The native parser had no notion of a spread item inside a list literal and the
Python IR raised "spread in list literals is not yet lowered". Both now build the
result incrementally with the `list.extend` host call, so the output has to match.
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
        let middle = [2, 3]
        print([1, *middle, 4])
    """,
    "leading": """
        let xs = [1, 2]
        print([*xs])
    """,
    "two_spreads": """
        let a = [1, 2]
        let b = [3]
        print([0, *a, *b, 9])
    """,
    "empty_spread": """
        let xs = []
        print([*xs])
        print([1, *xs])
    """,
    "nested": """
        let xs = [1, 2]
        print([[*xs], 5])
    """,
    "expression_items": """
        let xs = [1, 2]
        let n = 3
        print([xs[0] * n, *xs])
    """,
    "spread_of_literal": """
        print([*[1, 2], 3])
    """,
}


@pytest.mark.parametrize("case", sorted(CASES))
def test_spread_parity(native_binary: Path, tmp_path: Path, case: str) -> None:
    source = CASES[case]
    assert _native_stdout(native_binary, source, tmp_path) == _python_stdout(
        source, tmp_path
    )
