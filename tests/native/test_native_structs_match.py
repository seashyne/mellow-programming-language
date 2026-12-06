from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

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


def test_struct_fields_methods_and_mutation(tmp_path: Path) -> None:
    src = """
struct Vec2:
    x: float
    y: float

    def len_sq(self) -> float:
        return self.x * self.x + self.y * self.y

    def add(self, other: Vec2) -> Vec2:
        return Vec2(self.x + other.x, self.y + other.y)

let a: Vec2 = Vec2(3.0, 4.0)
let b: Vec2 = Vec2(1.0, 2.0)
let c = a.add(b)
c.x += 2.0
c.y = c.y * 2.0
print(c.x, c.y, c.len_sq())
"""
    assert _run_modes(tmp_path, "struct_vec2", src) == "6 12 180"


def test_enum_and_match_patterns(tmp_path: Path) -> None:
    src = """
enum State:
    Idle
    Running
    Paused = 10
    Done

enum Color: Red, Green, Blue

def classify(st: int) -> int:
    match st:
        case State.Idle:
            return 100
        case State.Running | State.Paused:
            return 200
        case State.Done:
            return 300
        case _:
            return -1

print(classify(State.Idle), classify(State.Paused), classify(State.Done), classify(99))
print(State.Done, Color.Blue)
"""
    assert _run_modes(tmp_path, "enum_match", src) == "100 200 300 -1\n11 2"


def test_mixed_struct_in_vm(tmp_path: Path) -> None:
    src = """
struct Player:
    name: str
    hp: int

    def label(self) -> str:
        return self.name

let p: Player = Player("Mali", 100)
p.hp -= 25
print(p.label(), p.hp)
"""
    assert _run_modes(tmp_path, "mixed_struct", src, check_native=False) == "Mali 75"
