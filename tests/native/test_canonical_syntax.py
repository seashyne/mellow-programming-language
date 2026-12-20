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


def test_canonical_quickstart_strict_and_native_parity(tmp_path: Path) -> None:
    src = ROOT / "examples" / "quickstart.mellow"
    chk = subprocess.run([MELLOW, "check", "--strict", str(src)], capture_output=True, text=True)
    assert chk.returncode == 0, chk.stderr + chk.stdout
    assert "canonical v3.5.0" in chk.stdout

    vm = subprocess.run([MELLOW, "run", str(src)], capture_output=True, text=True, check=True)
    assert vm.stdout.strip() == "104 1 220 1"

    if HAS_CRANELIFT and sys.platform == "linux":
        jit = subprocess.run([MELLOW, "run", "--jit-strict", str(src)], capture_output=True, text=True, check=True)
        assert jit.stdout.strip() == "104 1 220 1"
        out_bin = tmp_path / "quickstart_bin"
        subprocess.run([MELLOW, "build", "--aot-strict", str(src), "-o", str(out_bin)], check=True)
        aot = subprocess.run([str(out_bin)], capture_output=True, text=True, check=True)
        assert aot.stdout.strip() == "104 1 220 1"


def test_clean_end_blocks_survive_zero_indentation(tmp_path: Path) -> None:
    script = tmp_path / "flat.mellow"
    script.write_text(
        "# No indentation at all — still valid and passes --strict\n"
        "fn classify(x)\n"
        "if x > 0\n"
        "return 1\n"
        "elif x == 0\n"
        "return 0\n"
        "else\n"
        "return -1\n"
        "end\n"
        "end\n"
        "let total = 0\n"
        "for i in 0..=4\n"
        "total += i\n"
        "end\n"
        "print(classify(5), classify(0), classify(-2), total)\n",
        encoding="utf-8",
    )
    chk = subprocess.run([MELLOW, "check", "--strict", str(script)], capture_output=True, text=True)
    assert chk.returncode == 0, chk.stderr + chk.stdout
    run = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True, check=True)
    assert run.stdout.strip() == "1 0 -1 10"


def test_canonical_strings_do_not_false_positive(tmp_path: Path) -> None:
    script = tmp_path / "strings.mellow"
    script.write_text(
        '# Canonical comment\n'
        'let url = "https://example.com -- local var def nil then do end"\n'
        'let end_time = 10\n'
        'let for_count = 3\n'
        'let ok = url != none\n'
        'print(ok, end_time, for_count)\n',
        encoding="utf-8",
    )
    chk = subprocess.run([MELLOW, "check", "--strict", str(script)], capture_output=True, text=True)
    assert chk.returncode == 0, chk.stderr + chk.stdout


@pytest.mark.parametrize(
    "name,source,expected_msg",
    [
        ("local", "local x = 1\n", "use 'let' instead of 'local'"),
        ("var", "var x = 1\n", "use 'let' instead of 'var'"),
        ("keep", "keep x = 1\n", "use 'let' (or 'const') instead of 'keep'"),
        ("def", "def f():\n    return 1\n", "use 'fn' instead of 'def'"),
        ("export_def", "export def f():\n    return 1\n", "use 'export fn' instead of 'export def'"),
        ("function", "function f():\n    return 1\n", "use 'fn' instead of 'function'"),
        ("skill", "skill f():\n    return 1\n", "use 'fn' instead of 'skill'"),
        ("lambda", "let f = lambda x: x + 1\n", "use 'fn(x): ...' instead of 'lambda'"),
        ("dash_comment", "-- lua comment\nlet x = 1\n", "use '#' for comments instead of '--'"),
        ("slash_comment", "// c comment\nlet x = 1\n", "use '#' for comments instead of '//'"),
        ("tilde_eq", "print(1 ~= 2)\n", "use '!=' instead of '~='"),
        ("nil", "let x = nil\n", "use 'none' instead of 'nil'"),
        ("null", "let x = null\n", "use 'none' instead of 'null'"),
        ("elseif", "let x = 1\nif x == 0\n    print(0)\nelseif x == 1\n    print(1)\nend\n", "use 'elif' instead of 'elseif'"),
        ("check_also", "let x = 1\ncheck x == 1\n    print(1)\nend\n", "use 'if' instead of 'check'"),
        ("show", "show 1\n", "use 'print(...)' instead of 'show'"),
        ("throw", 'try\n    throw "e"\ncatch e\n    print(e)\nend\n', "use 'raise' instead of 'throw'"),
        ("put_into", "let xs = []\nput 1 into xs\n", "use 'list.push(xs, val)' instead of 'put ... into'"),
        ("colon_header", "if true:\n    print(1)\n", "omit ':' on block headers"),
        ("then_kw", "if true then\n    print(1)\nend\n", "omit 'then' in canonical v3.5.0"),
        ("do_kw", "for i in 0..3 do\n    print(i)\nend\n", "omit 'do' in canonical v3.5.0"),
        ("lua_for", "for i = 1, 3 do\n    print(i)\nend\n", "use 'for i in start..=stop ... end'"),
    ],
)
def test_strict_rejects_legacy_aliases_but_run_accepts(
    tmp_path: Path, name: str, source: str, expected_msg: str
) -> None:
    script = tmp_path / f"{name}.mellow"
    script.write_text(source, encoding="utf-8")
    chk = subprocess.run([MELLOW, "check", "--strict", str(script)], capture_output=True, text=True)
    assert chk.returncode != 0, f"Expected --strict to reject {name}"
    assert expected_msg in chk.stderr, f"Expected {expected_msg!r} in:\n{chk.stderr}"

    # Backward compatibility: `mellow run` still executes legacy syntax cleanly.
    run = subprocess.run([MELLOW, "run", str(script)], capture_output=True, text=True)
    assert run.returncode == 0, f"Expected legacy run compatibility for {name}:\n{run.stderr}"
