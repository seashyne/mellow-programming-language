"""Core language surface on the native CLI.

The fixture pair `native_core_surface.mellow` / `.expected` pins the frozen
2.9 core surface, and the snippets below pin the behaviour that used to be
compared against the Python reference engine. Error messages are checked by
fragment because the native runtime prefixes them with `file:line:col`.
"""

from __future__ import annotations

import subprocess
import textwrap
from pathlib import Path

import pytest

import _golden


ROOT = Path(__file__).resolve().parents[2]
SURFACE = ROOT / "tests" / "fixtures" / "native_core_surface.mellow"
SURFACE_EXPECTED = ROOT / "tests" / "fixtures" / "native_core_surface.expected"


def _write(source: str, cwd: Path) -> Path:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    return script


def _run(binary: Path, source: str, cwd: Path) -> subprocess.CompletedProcess[str]:
    script = _write(source, cwd)
    return subprocess.run(
        [str(binary), "run", str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        check=False,
    )


def _stdout(binary: Path, source: str, cwd: Path) -> str:
    result = _run(binary, source, cwd)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


CORE_SNIPPETS = {
    "print_arithmetic_and_variables": """
        let score = 1
        score = score + 4
        print(score)
    """,
    "function_call": """
        def add(a, b):
            return a + b

        print(add(2, 3))
    """,
    "while_loop": """
        let i = 0
        let total = 0
        while i < 4:
            total = total + i
            i = i + 1
        print(total)
    """,
    "range_loop": """
        let total = 0
        for i in range(0, 6):
            total = total + i
        print(total)
    """,
    "list_and_map_indexing": """
        let xs = [10, 20, 30]
        let data = {"name": "mellow", "score": 20}
        print(data["name"])
        print(xs[1])
        print(data["score"])
    """,
    "keep_if_else_and_boolean_logic": """
        keep enabled = true
        let disabled = false
        if enabled and not disabled:
            print("stable")
        else:
            print("broken")
    """,
    "negative_index_and_core_builtins": """
        let values = [9, -4, 16]
        print(values[-1])
        print(len(values))
        print(str(abs(values[1])))
        print(type(values))
        print(floor(2.8))
        print(ceil(2.1))
        print(sqrt(16))
        print(min(3, 7))
        print(max(3, 7))
    """,
}

CORE_ERROR_SNIPPETS = {
    "undefined_name": ("print(missing_name)\n", "unknown variable"),
    "list_index_out_of_range": ("let xs = [1]\nprint(xs[2])\n", "index out of range"),
    "string_index_out_of_range": (
        'let value = "mellow"\nprint(value[20])\n',
        "index out of range",
    ),
    "missing_map_key": (
        'let item = {"name": "mellow"}\nprint(item["version"])\n',
        "missing map key",
    ),
    "non_indexable_value": ("let value = 42\nprint(value[0])\n", "not indexable"),
}


def test_core_surface_fixture_matches_expected_output(native_binary: Path, tmp_path: Path) -> None:
    result = subprocess.run(
        [str(native_binary), str(SURFACE)],
        capture_output=True,
        text=True,
        cwd=tmp_path,
        check=False,
    )
    assert result.returncode == 0, result.stderr
    assert result.stdout == SURFACE_EXPECTED.read_text(encoding="utf-8")


@pytest.mark.parametrize("name", sorted(CORE_SNIPPETS))
def test_core_snippet_matches_recorded_output(
    name: str, native_binary: Path, tmp_path: Path
) -> None:
    source = CORE_SNIPPETS[name]
    native = _stdout(native_binary, source, tmp_path)
    assert native == _golden.expect("core", source, {"case": name}, lambda: native)


@pytest.mark.parametrize("name", sorted(CORE_ERROR_SNIPPETS))
def test_core_runtime_error_reports_the_expected_message(
    name: str, native_binary: Path, tmp_path: Path
) -> None:
    source, fragment = CORE_ERROR_SNIPPETS[name]
    result = _run(native_binary, source, tmp_path)
    assert result.returncode != 0
    assert fragment in result.stderr.lower()


def test_runtime_error_includes_source_line_and_column(
    native_binary: Path, tmp_path: Path
) -> None:
    result = _run(native_binary, "let values = [1]\nprint(values[4])\n", tmp_path)
    assert result.returncode != 0
    assert "case.mellow:2:1" in result.stderr
    assert "index out of range" in result.stderr.lower()
