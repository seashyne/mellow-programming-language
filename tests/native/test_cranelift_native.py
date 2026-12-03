from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


def _find_mellow() -> str | None:
    local_bin = ROOT / "bin" / ("mellow.exe" if os.name == "nt" else "mellow")
    if local_bin.exists():
        return str(local_bin)
    return shutil.which("mellow")


def _has_cranelift(mellow: str) -> bool:
    res = subprocess.run([mellow, "doctor"], capture_output=True, text=True)
    return res.returncode == 0 and "cranelift_jit" in res.stdout


MELLOW = _find_mellow()
HAS_CRANELIFT = bool(MELLOW and _has_cranelift(MELLOW))

pytestmark = pytest.mark.skipif(
    not HAS_CRANELIFT or sys.platform != "linux",
    reason="Cranelift Linux native backend not built",
)


def _run_all_modes(tmp_path: Path, name: str, source: str) -> tuple[str, str, str]:
    script = tmp_path / f"{name}.mellow"
    out_bin = tmp_path / f"{name}_aot"
    script.write_text(source, encoding="utf-8")

    vm = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True, check=True)
    jit = subprocess.run(
        [MELLOW, "run", "--jit-strict", str(script)],
        capture_output=True,
        text=True,
        check=True,
    )
    subprocess.run(
        [MELLOW, "build", "--aot-strict", str(script), "-o", str(out_bin)],
        capture_output=True,
        text=True,
        check=True,
    )
    aot = subprocess.run([str(out_bin)], capture_output=True, text=True, check=True)
    return vm.stdout.strip(), jit.stdout.strip(), aot.stdout.strip()


def test_typed_and_untyped_recursion_parity(tmp_path: Path) -> None:
    src = """
def fib_untyped(n):
    if n < 2:
        return n
    return fib_untyped(n - 1) + fib_untyped(n - 2)

def fib_typed(n: int) -> int:
    if n < 2:
        return n
    return fib_typed(n - 1) + fib_typed(n - 2)

let a: int = fib_untyped(15)
let b: int = fib_typed(15)
print(a, b)
"""
    vm, jit, aot = _run_all_modes(tmp_path, "fib_parity", src)
    assert vm == jit == aot == "610 610"


def test_arithmetic_modulo_and_floats_parity(tmp_path: Path) -> None:
    src = """
let x: int = 5
let y: int = 2
let d: float = x / y
let m1: int = -7 % 3
let m2: int = 7 % -3
let p: int = 2 ** 10
print(d, m1, m2, p)
print(abs(-42), min(3, 9), max(3, 9), floor(2.9), ceil(2.1), sqrt(81))
"""
    vm, jit, aot = _run_all_modes(tmp_path, "arith_parity", src)
    assert vm == jit == aot == "2.5 2 -2 1024\n42 3 9 2 3 9"


def test_list_indexing_and_mutation_parity(tmp_path: Path) -> None:
    src = """
let xs = [10, 20, 30]
xs = list.push(xs, 40)
xs[1] = 99
xs[-1] = 77
let total: int = 0
for i in range(0, len(xs)):
    total = total + xs[i]
print(len(xs), xs[1], xs[-1], total)
"""
    vm, jit, aot = _run_all_modes(tmp_path, "list_parity", src)
    assert vm == jit == aot == "4 99 77 216"


def test_dynamic_script_graceful_fallback(tmp_path: Path) -> None:
    src = """
let m = {"name": "Mellow", "score": 100}
let total = money_add(money("0.10", "THB"), money("0.20", "THB"))
print(m["name"], m["score"], money_format(total))
"""
    script = tmp_path / "dynamic.mellow"
    out_bin = tmp_path / "dynamic_bin"
    script.write_text(src, encoding="utf-8")

    jit_fb = subprocess.run([MELLOW, "run", "--jit", str(script)], capture_output=True, text=True, check=True)
    subprocess.run([MELLOW, "build", str(script), "-o", str(out_bin)], capture_output=True, text=True, check=True)
    aot_fb = subprocess.run([str(out_bin)], capture_output=True, text=True, check=True)
    assert jit_fb.stdout.strip() == "Mellow 100 THB 0.30"
    assert aot_fb.stdout.strip() == "Mellow 100 THB 0.30"
