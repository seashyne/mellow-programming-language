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


def test_parallel_assign_swap_and_unpack(tmp_path: Path) -> None:
    src = """
let a, b = 10, 20
a, b = b, a
let pair = [7, 9]
let x, y = pair
print(a, b, x, y)
"""
    assert _run_modes(tmp_path, "parallel", src) == "20 10 7 9"


def test_for_enumerate_and_list_comprehension(tmp_path: Path) -> None:
    src = """
let squares = [x * x for x in range(1, 6)]
let evens = [v for v in squares if v % 2 == 0]
let weighted: int = 0
for i, v in enumerate(evens):
    weighted = weighted + (i + 1) * v
print(len(squares), len(evens), weighted)
"""
    assert _run_modes(tmp_path, "comp_enum", src) == "5 2 36"


def test_string_slice(tmp_path: Path) -> None:
    src = """
let s = "MellowLang"
print(s[0:6], s[6:], s[:4], s[-4:])
"""
    assert _run_modes(tmp_path, "str_slice", src, check_native=False) == "Mellow Lang Mell Lang"
