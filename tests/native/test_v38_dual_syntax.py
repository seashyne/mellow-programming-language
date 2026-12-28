from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin" / "mellow"


def _run_mellow(*args: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(BIN), *args], capture_output=True, text=True, check=False)


def test_function_canonical_and_fn_shorthand_both_pass_strict(tmp_path: Path) -> None:
    prog = tmp_path / "funcs.mellow"
    prog.write_text(
        "function add(a: int, b: int) -> int\n"
        "    return a + b\n"
        "end\n"
        "\n"
        "fn mul(a: int, b: int) -> int\n"
        "    return a * b\n"
        "end\n"
        "\n"
        "let double = fn(x): x * 2\n"
        "print(add(2, 3), mul(4, 5), double(7))\n",
        encoding="utf-8",
    )
    chk = _run_mellow("check", "--strict", str(prog))
    assert chk.returncode == 0, chk.stderr
    assert _run_mellow("fmt", "--check", str(prog)).returncode == 0
    res = _run_mellow("run", str(prog))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "5 20 14"


def test_dual_syntax_roundtrip_quickstart_and_size_reduction(tmp_path: Path) -> None:
    qs = ROOT / "examples" / "quickstart.mellow"
    human_src = qs.read_text(encoding="utf-8")

    enc = _run_mellow("fmt", "--to-ai", str(qs))
    assert enc.returncode == 0, enc.stderr
    ai_src = enc.stdout
    assert ai_src.startswith("@mai1\n")
    assert len(ai_src) < len(human_src) * 0.70

    ai_file = tmp_path / "quickstart.mai"
    ai_file.write_text(ai_src, encoding="utf-8")

    # Direct check, run, and Cranelift AOT build on `.mai`
    assert _run_mellow("check", "--strict", str(ai_file)).returncode == 0
    run_ai = _run_mellow("run", str(ai_file))
    assert run_ai.returncode == 0, run_ai.stderr
    assert run_ai.stdout.strip() == "104 1 220 1"

    if sys.platform == "linux" and "cranelift_aot" in _run_mellow("doctor").stdout:
        aot_bin = tmp_path / "qs_mai_bin"
        assert _run_mellow("build", "--aot-strict", str(ai_file), "-o", str(aot_bin)).returncode == 0
        assert subprocess.check_output([str(aot_bin)], text=True).strip() == "104 1 220 1"

    # Lossless decode back to Human Clean `end`
    dec = _run_mellow("fmt", "--to-human", str(ai_file))
    assert dec.returncode == 0, dec.stderr
    rt_file = tmp_path / "quickstart_rt.mellow"
    rt_file.write_text(dec.stdout, encoding="utf-8")
    assert "function add(" in dec.stdout
    assert _run_mellow("check", "--strict", str(rt_file)).returncode == 0
    run_rt = _run_mellow("run", str(rt_file))
    assert run_rt.returncode == 0, run_rt.stderr
    assert run_rt.stdout.strip() == "104 1 220 1"


def test_ai_compact_all_control_flow_and_map_literals(tmp_path: Path) -> None:
    ai_src = (
        "@mai1\n"
        "C LIMIT=5\n"
        "F classify(n:i)->s{?n<0{R \"neg\"}|n==0{R \"zero\"}:{R \"pos\"}}\n"
        "S Pair{k:s;v:i}\n"
        "E State{Ok=1;Err=2}\n"
        "F state_name(st:i)->s{M st{=State.Ok{R \"ok\"}=State.Err{R \"err\"}=_{R \"?\"}}}\n"
        "L cfg={\"env\":\"prod\",\"n\":LIMIT};L i=0;L acc=0\n"
        "@k in 0..LIMIT{?k==2{N};acc+=k}\n"
        "W i<2{i+=1}\n"
        "T{! \"boom\"}K e{P(e)}Z{P(\"done\")}\n"
        "P(classify(-1),classify(0),classify(3),state_name(State.Ok),cfg[\"env\"],acc,i)\n"
    )
    ai_file = tmp_path / "all.mai"
    ai_file.write_text(ai_src, encoding="utf-8")

    dec = _run_mellow("fmt", "--to-human", str(ai_file))
    assert dec.returncode == 0, dec.stderr
    run = _run_mellow("run", str(ai_file))
    assert run.returncode == 0, f"{run.stderr}\nDECODED:\n{dec.stdout}"
    lines = run.stdout.strip().splitlines()
    assert lines == ["boom", "done", "neg zero pos ok prod 8 2"]


def test_ai_roundtrip_preserves_lambda_body_vars_matching_type_names(tmp_path: Path) -> None:
    human = tmp_path / "lam.mellow"
    human.write_text(
        "const BASE = 10\n"
        "let hits = 0\n"
        "function make_linear(a: int)\n"
        "    return fn(b): fn(x): a * x + b\n"
        "end\n"
        "function hit(v: int) -> int\n"
        "    hits += 1\n"
        "    return v + BASE\n"
        "end\n"
        "let f = make_linear(3)(7)\n"
        "let g = fn(i: int): i * 2\n"
        "let h = lambda s: s + \"!\"\n"
        "print(hit(f(4)), hits, g(5), h(\"ok\"))\n",
        encoding="utf-8",
    )
    enc = _run_mellow("fmt", "--to-ai", str(human))
    assert enc.returncode == 0, enc.stderr
    ai_file = tmp_path / "lam.mai"
    ai_file.write_text(enc.stdout, encoding="utf-8")

    dec = _run_mellow("fmt", "--to-human", str(ai_file))
    assert dec.returncode == 0, dec.stderr
    rt_file = tmp_path / "lam_rt.mellow"
    rt_file.write_text(dec.stdout, encoding="utf-8")

    assert "any * x + b" not in dec.stdout
    for path in (human, ai_file, rt_file):
        res = _run_mellow("run", str(path))
        assert res.returncode == 0, f"{path}: {res.stderr}\n{dec.stdout}"
        assert res.stdout.strip() == "29 1 10 ok!"
