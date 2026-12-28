from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin" / "mellow"


def _run_mellow(*args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(BIN), *args], capture_output=True, text=True, check=False)


def test_fmt_normalizes_legacy_and_zero_indent_to_canonical(tmp_path: Path) -> None:
    src = tmp_path / "messy.mellow"
    src.write_text(
        "-- legacy comment\n"
        "def greet(name: str) -> str:\n"
        "    local msg = nil // fallback\n"
        "    if name ~= '':\n"
        "        msg = name\n"
        "    else:\n"
        "        msg = 'world'\n"
        "    return msg\n"
        "\n"
        "local out = greet('mellow')\n"
        "show out\n",
        encoding="utf-8",
    )

    check_before = _run_mellow("fmt", "--check", str(src))
    assert check_before.returncode == 1
    assert "needs formatting" in check_before.stderr

    write_res = _run_mellow("fmt", "--write", str(src))
    assert write_res.returncode == 0, write_res.stderr

    formatted = src.read_text(encoding="utf-8")
    assert "function greet(name: str) -> str\n" in formatted
    assert "    let msg = none # fallback\n" in formatted
    assert "    if name != ''\n" in formatted
    assert "    else\n" in formatted
    assert "    end\n" in formatted
    assert "end\n" in formatted
    assert "print(out)\n" in formatted
    assert "--" not in formatted
    assert "//" not in formatted
    assert "~=" not in formatted

    assert _run_mellow("fmt", "--check", str(src)).returncode == 0
    strict = _run_mellow("check", "--strict", str(src))
    assert strict.returncode == 0, strict.stderr
    run_res = _run_mellow("run", str(src))
    assert run_res.returncode == 0, run_res.stderr
    assert run_res.stdout.strip() == "mellow"


def test_fmt_reindents_flat_clean_end_and_preserves_quickstart(tmp_path: Path) -> None:
    flat = tmp_path / "flat.mellow"
    flat.write_text(
        "fn sum_to(n: int) -> int\n"
        "let total = 0\n"
        "for i in 1..=n do\n"
        "if i > 0 then\n"
        "total += i\n"
        "end\n"
        "end\n"
        "return total\n"
        "end\n"
        "print(sum_to(5))\n",
        encoding="utf-8",
    )
    res = _run_mellow("fmt", str(flat))
    assert res.returncode == 0, res.stderr
    assert "    for i in 1..=n\n        if i > 0\n            total += i\n        end\n    end\n" in res.stdout

    qs = ROOT / "examples" / "quickstart.mellow"
    assert _run_mellow("fmt", "--check", str(qs)).returncode == 0


def test_caret_syntax_diagnostics_show_line_and_column(tmp_path: Path) -> None:
    bad = tmp_path / "bad.mellow"
    bad.write_text("let a = 1\nprint(1 + (2 * 3)\n", encoding="utf-8")
    res = _run_mellow("check", str(bad))
    assert res.returncode == 1
    assert ":2:" in res.stderr
    assert "syntax error:" in res.stderr
    assert "print(1 + (2 * 3)" in res.stderr
    assert "^" in res.stderr
    assert "|" in res.stderr


def test_list_and_str_method_syntax(tmp_path: Path) -> None:
    prog = tmp_path / "methods.mellow"
    prog.write_text(
        "let xs = [3, 1, 2]\n"
        "xs.push(4)\n"
        "xs.insert(0, 9)\n"
        "xs.remove(1)\n"
        "xs.sort()\n"
        "xs.reverse()\n"
        "xs.set(0, 42)\n"
        "let s = '  hello world  '\n"
        "let cleaned = s.trim().upper()\n"
        "let lit = '  hi  '.trim().upper()\n"
        "let ordered = [5, 2, 8].sorted().reversed()\n"
        "let has_w = s.contains('world')\n"
        "let has_42 = xs.contains(42)\n"
        "print(xs, xs.len(), xs.pop(), cleaned, lit, ordered, has_w, has_42)\n",
        encoding="utf-8",
    )
    strict = _run_mellow("check", "--strict", str(prog))
    assert strict.returncode == 0, strict.stderr
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    out = res.stdout.strip()
    assert "42" in out
    assert "HELLO WORLD" in out
    assert "HI" in out
    assert "[8, 5, 2]" in out
    assert "true true" in out


def test_const_list_rejects_mutating_method_call(tmp_path: Path) -> None:
    bad = tmp_path / "const_push.mellow"
    bad.write_text("const xs = [1, 2]\nxs.push(3)\n", encoding="utf-8")
    res = _run_mellow("check", str(bad))
    assert res.returncode == 1
    assert "const" in res.stderr
