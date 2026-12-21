from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin" / "mellow"


def _run_mellow(*args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(BIN), *args], capture_output=True, text=True, check=False)


def test_top_level_const_and_global_let_in_functions(tmp_path: Path) -> None:
    prog = tmp_path / "globals.mellow"
    prog.write_text(
        "const FLAG_ENABLED = 1 << 0\n"
        "const FLAG_RETRY = 1 << 2\n"
        "const MASK = (FLAG_ENABLED | FLAG_RETRY)\n"
        "let counter = 10\n"
        "\n"
        "fn check_flags(flags: int) -> bool\n"
        "    return (flags & MASK) == MASK\n"
        "end\n"
        "\n"
        "fn bump(delta: int) -> int\n"
        "    counter += delta\n"
        "    return counter\n"
        "end\n"
        "\n"
        "print(check_flags(5), check_flags(1), bump(7), counter)\n",
        encoding="utf-8",
    )
    assert _run_mellow("check", "--strict", str(prog)).returncode == 0
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "true false 17 17"


def test_lexical_closure_capture_and_nesting(tmp_path: Path) -> None:
    prog = tmp_path / "closures.mellow"
    prog.write_text(
        "fn make_adder(n: int)\n"
        "    return fn(x): x + n\n"
        "end\n"
        "\n"
        "fn make_linear(a: int)\n"
        "    return fn(b): fn(x): a * x + b\n"
        "end\n"
        "\n"
        "let add5 = make_adder(5)\n"
        "let add100 = make_adder(100)\n"
        "let f = make_linear(3)(7)\n"
        "print(add5(10), add100(23), f(4))\n",
        encoding="utf-8",
    )
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "15 123 19"


def test_fmt_preserves_multiline_brackets(tmp_path: Path) -> None:
    prog = tmp_path / "multi.mellow"
    prog.write_text(
        "let cmds = [\n"
        "    \"deploy\",\n"
        "    \"backup\",\n"
        "    \"sync\"\n"
        "]\n"
        "let cfg = {\n"
        "    \"env\": \"prod\",\n"
        "    \"retries\": 3\n"
        "}\n"
        "print(cmds.len(), cfg[\"retries\"])\n",
        encoding="utf-8",
    )
    chk = _run_mellow("fmt", "--check", str(prog))
    assert chk.returncode == 0, _run_mellow("fmt", str(prog)).stdout
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "3 3"


def test_int_and_float_builtin_aliases(tmp_path: Path) -> None:
    prog = tmp_path / "casts.mellow"
    prog.write_text('print(int("42") + 8, float("3.5") * 2.0)\n', encoding="utf-8")
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "50 7"
