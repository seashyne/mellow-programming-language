from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def _find_mellow() -> str:
    local = ROOT / "bin" / ("mellow.exe" if os.name == "nt" else "mellow")
    if local.exists():
        return str(local)
    found = shutil.which("mellow")
    assert found, "mellow binary not found"
    return found


MELLOW = _find_mellow()
HAS_CRANELIFT = "cranelift_jit" in subprocess.run(
    [MELLOW, "doctor"], capture_output=True, text=True
).stdout


def _run_modes(tmp_path: Path, name: str, source: str, check_native: bool = True) -> str:
    script = tmp_path / f"{name}.mellow"
    script.write_text(source, encoding="utf-8")
    vm = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True, check=True)
    out = vm.stdout.strip()
    if check_native and HAS_CRANELIFT and sys.platform == "linux":
        jit = subprocess.run(
            [MELLOW, "run", "--jit-strict", str(script)],
            capture_output=True,
            text=True,
            check=True,
        )
        assert jit.stdout.strip() == out
        bin_path = tmp_path / f"{name}_bin"
        subprocess.run(
            [MELLOW, "build", "--aot-strict", str(script), "-o", str(bin_path)],
            capture_output=True,
            text=True,
            check=True,
        )
        aot = subprocess.run([str(bin_path)], capture_output=True, text=True, check=True)
        assert aot.stdout.strip() == out
    return out


def test_first_class_functions_and_higher_order(tmp_path: Path) -> None:
    src = """
def double(x: int) -> int:
    return x * 2

def apply(f, v: int) -> int:
    return f(v)

let fn_var = double
print(fn_var(21), apply(double, 15))
"""
    assert _run_modes(tmp_path, "first_class", src) == "42 30"


def test_inline_lambda_forms(tmp_path: Path) -> None:
    src = """
def apply(f, v: int) -> int:
    return f(v)

let dbl = lambda x: x * 2
let add = fn(a, b): a + b
let tri = skill(x): x * 3
print(dbl(21), add(10, 32), tri(7), apply(lambda x: x + 100, 23))
"""
    assert _run_modes(tmp_path, "inline_lambda", src) == "42 42 21 123"


def test_raise_caught_and_uncaught(tmp_path: Path) -> None:
    caught_src = """
def check_positive(n: int) -> int:
    if n < 0:
        raise "negative not allowed"
    return n * 10

let result = 0
try:
    result = check_positive(-5)
catch err:
    print("caught:", err)
finally:
    print("done")
"""
    assert _run_modes(tmp_path, "raise_caught", caught_src, check_native=False) == "caught: negative not allowed\ndone"

    uncaught_script = tmp_path / "raise_uncaught.mellow"
    uncaught_script.write_text('raise "boom!"\n', encoding="utf-8")
    res = subprocess.run([MELLOW, "run", str(uncaught_script)], capture_output=True, text=True)
    assert res.returncode != 0
    assert "boom!" in res.stderr
