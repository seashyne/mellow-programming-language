"""Native parity for the compatibility aliases and `put ... into`.

The parser accepted `skill`/`fn`/`function`, `check`/`also` and `put x into xs`
from the start, but the native compiler only looked for `def`, `if` and `elif`,
so the same source ran on Python and failed natively. Each case below is run on
both engines and the output must match.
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
    "skill_block": """
        skill add(a, b):
            return a + b
        print(add(2, 3))
    """,
    "fn_block": """
        fn double(n):
            return n * 2
        print(double(21))
    """,
    "function_block": """
        function square(n):
            return n * n
        print(square(7))
    """,
    "skill_with_default": """
        skill greet(name, greeting="Hi"):
            return greeting + " " + name
        print(greet("Mali"))
    """,
    "check_also": """
        let score = 55
        check score >= 80:
            print("great")
        also score >= 50:
            print("pass")
        else:
            print("retry")
    """,
    "check_only": """
        let score = 90
        check score >= 80:
            print("great")
        else:
            print("retry")
    """,
    "put_into": """
        let values = [1, 2]
        put 3 into values
        put 4 into values
        print(values)
    """,
    "put_expression": """
        let values = []
        let v = 3
        put v * 2 into values
        print(values)
    """,
    "put_in_function": """
        def build():
            let xs = []
            put 1 into xs
            put 2 into xs
            return xs
        print(build())
    """,
}


@pytest.mark.parametrize("case", sorted(CASES))
def test_alias_and_put_parity(native_binary: Path, tmp_path: Path, case: str) -> None:
    source = CASES[case]
    assert _native_stdout(native_binary, source, tmp_path) == _python_stdout(
        source, tmp_path
    )


def test_put_without_list_name_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    result = _run_native(
        native_binary,
        """
        put 1 into missing
        """,
        tmp_path,
    )
    assert result.returncode != 0
    assert "unknown list in put" in result.stderr
