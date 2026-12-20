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
    vm = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True)
    assert vm.returncode == 0, f"VM failed:\n{vm.stderr}\n{vm.stdout}"
    out = vm.stdout.strip()
    if check_native and HAS_CRANELIFT and sys.platform == "linux":
        jit = subprocess.run(
            [MELLOW, "run", "--jit-strict", str(script)],
            capture_output=True,
            text=True,
        )
        assert jit.returncode == 0, f"JIT failed:\n{jit.stderr}\n{jit.stdout}"
        assert jit.stdout.strip() == out, f"JIT mismatch: {jit.stdout!r} != {out!r}"
        bin_path = tmp_path / f"{name}_bin"
        bld = subprocess.run(
            [MELLOW, "build", "--aot-strict", str(script), "-o", str(bin_path)],
            capture_output=True,
            text=True,
        )
        assert bld.returncode == 0, f"AOT build failed:\n{bld.stderr}\n{bld.stdout}"
        aot = subprocess.run([str(bin_path)], capture_output=True, text=True, check=True)
        assert aot.stdout.strip() == out, f"AOT mismatch: {aot.stdout!r} != {out!r}"
    return out


def _expect_fail(tmp_path: Path, name: str, source: str, fragment: str) -> None:
    script = tmp_path / f"{name}.mellow"
    script.write_text(source, encoding="utf-8")
    res = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True)
    assert res.returncode != 0, f"Expected failure containing {fragment!r}, got stdout={res.stdout!r}"
    combined = res.stderr + res.stdout
    assert fragment in combined, f"Expected {fragment!r} in error, got:\n{combined}"


def test_lua_blocks_end_then_do_and_structs(tmp_path: Path) -> None:
    src = """
-- Lua-style comments, blocks, and Python-style type hints
struct Vec2
    x: float
    y: float

    fn add(self, other: Vec2) -> Vec2
        return Vec2(self.x + other.x, self.y + other.y)
    end

    fn len_sq(self) -> float
        return self.x * self.x + self.y * self.y
    end
end

fn classify(n: int) -> int
    if n < 0 then
        return -1
    elseif n == 0 then
        return 0
    else
        return 1
    end
end

const SCALE: float = 2.0
local a: Vec2 = Vec2(1.0, 2.0)
local b: Vec2 = Vec2(2.0, 2.0)
print(a.add(b).len_sq() * SCALE, a.add(b).x, classify(-5), classify(0), classify(9))
"""
    assert _run_modes(tmp_path, "lua_blocks", src) == "50 3 -1 0 1"


def test_lua_numeric_for_and_dotdot_ranges(tmp_path: Path) -> None:
    src = """
local s1: int = 0
for i in 0..5 do
    s1 += i
end

local s2: int = 0
for i in 0..=5:
    s2 += i

local s3: int = 0
for i = 1, 5 do
    s3 += i
end

local s4: int = 0
for i = 10, 2, -2 do
    s4 += i
end

local w: int = 0
local k: int = 0
while k < 4 do
    w += k
    k += 1
end

print(s1, s2, s3, s4, w)
"""
    assert _run_modes(tmp_path, "lua_ranges", src) == "10 15 15 30 6"


def test_single_line_lua_and_hybrid_python(tmp_path: Path) -> None:
    src = """
fn sq(x: int) -> int return x * x end

fn pick(x: int) -> int
    local out: int = 0
    if x > 0 then out = sq(x) else out = -1 end
    return out
end

fn sum_hybrid(n: int) -> int
    local total: int = 0
    for i in 0..n:
        if i % 2 == 0:
            total += i
    return total
end

print(pick(4), pick(0), sum_hybrid(10))
"""
    assert _run_modes(tmp_path, "hybrid_lua_py", src) == "16 -1 20"


def test_lua_match_try_repeat_and_nil_tilde_eq(tmp_path: Path) -> None:
    src = """
enum Status
    Ok = 1
    Err = 2
end

fn handle(s: int) -> int
    match s
        case Status.Ok
            return 10
        case Status.Err
            return 20
        else
            return 0
    end
end

local n = 0
repeat
    n += 1
until n >= 3

local caught = "none"
try
    if 1 ~= 2 then raise "boom" end
catch e
    caught = e
end

local nothing = nil
print(handle(Status.Ok), handle(Status.Err), handle(99), n, caught, nothing == none, 1 ~= 2, 2 ~= 2)
"""
    assert _run_modes(tmp_path, "lua_match_try", src, check_native=False) == "10 20 0 3 boom true true false"


def test_parser_bug_fixes_and_chaining(tmp_path: Path) -> None:
    src = """
struct Vec2
    x: float
    y: float
end

fn make_vec(x: float, y: float) -> Vec2
    return Vec2(x, y)
end

local stop_flag = 10
local break_count = 20
local continue_flag = 30
local return_val = 40
local nums = [2 * 3, 4 * 5, 1 + 2]
print(stop_flag, break_count, continue_flag, return_val, nums[0], nums[1], nums[2], make_vec(5.0, 9.0).y)
"""
    assert _run_modes(tmp_path, "bug_fixes_chain", src) == "10 20 30 40 6 20 3 9"


def test_nested_struct_field_chaining_vm(tmp_path: Path) -> None:
    src = """
struct Vec2
    x: float
    y: float
end

struct Rect
    origin: Vec2
    w: float
end

local r: Rect = Rect(Vec2(7.0, 8.0), 12.0)
print(r.origin.x, r.origin.y, r.w)
"""
    assert _run_modes(tmp_path, "nested_struct_chain", src, check_native=False) == "7 8 12"


def test_bitwise_ternary_and_compound_index(tmp_path: Path) -> None:
    src = """
local a: int = 12
local b: int = 10
local bw1: int = a & b
local bw2: int = a | b
local bw3: int = a ^ b
local bw4: int = ~0
local bw5: int = 1 << 5
local bw6: int = 64 >> 2
local t1: int = 100 if a > b else 200
local t2: int = 1 if a < b else (2 if a == b else 3)

local arr = [10, 20, 30]
arr[0] += 5
arr[1] |= 3
arr[2] <<= 1

print(bw1, bw2, bw3, bw4, bw5, bw6, t1, t2, arr[0], arr[1], arr[2])
"""
    assert _run_modes(tmp_path, "bitwise_ternary", src) == "8 14 6 -1 32 16 100 3 15 23 60"


def test_mod_const_magic_parity(tmp_path: Path) -> None:
    src = """
local a: int = -7
local b: int = 123456789012
local c: int = -1
local d: int = -5
local e: int = 99
print(a % 3, b % 1000000007, c % 1000000007, d % 8, e % 1, 7 % 3)
"""
    assert _run_modes(tmp_path, "mod_const_parity", src) == "2 456788151 1000000006 3 0 1"


def test_membership_in_and_not_in(tmp_path: Path) -> None:
    src = """
let xs = [10, 20, 30]
let s = "hello mellow"
let m = {"lang": "mellow", "v": 3}
print(20 in xs, 99 in xs, 99 not in xs, "mel" in s, "xyz" not in s, "lang" in m, "nope" not in m)
"""
    assert _run_modes(tmp_path, "membership", src, check_native=False) == "true false true true true true true"


def test_const_and_typecheck_and_block_errors(tmp_path: Path) -> None:
    _expect_fail(tmp_path, "const_reassign", "const PI = 3.14\nPI = 4.0\n", "const")
    _expect_fail(tmp_path, "const_compound", "const N = 1\nN += 2\n", "const")
    _expect_fail(tmp_path, "type_mismatch_int", 'let x: int = "hello"\n', "type mismatch")
    _expect_fail(tmp_path, "type_mismatch_ret", 'fn bad() -> int\n    return "oops"\nend\n', "return type mismatch")
    _expect_fail(tmp_path, "unclosed_end", "fn broken()\n    print(1)\n", "unclosed block")
    _expect_fail(tmp_path, "stray_end", "print(1)\nend\n", "unexpected 'end'")
