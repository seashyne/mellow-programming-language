"""Black-box acceptance & regression tests for AI Compact Mode Items 4 & 5."""

from __future__ import annotations

import json
from pathlib import Path
import subprocess
import sys

import pytest


def _run(binary: Path, *args: str, cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(binary), *args], capture_output=True, text=True, cwd=cwd, check=False)


def _encode_ai(binary: Path, src: Path, cwd: Path | None = None) -> str:
    res = _run(binary, "fmt", "--to-ai", str(src), cwd=cwd)
    assert res.returncode == 0, res.stderr
    return res.stdout


def _decode_human(binary: Path, src: Path, cwd: Path | None = None) -> str:
    res = _run(binary, "fmt", "--to-human", str(src), cwd=cwd)
    assert res.returncode == 0, res.stderr
    return res.stdout


def _has_cranelift(binary: Path) -> bool:
    if sys.platform != "linux":
        return False
    doc = _run(binary, "doctor")
    return doc.returncode == 0 and "cranelift_jit" in doc.stdout and "cranelift_aot" in doc.stdout


def _assert_exec_parity(
    binary: Path,
    script: Path,
    expected_stdout: str,
    *,
    cwd: Path | None = None,
    strict_native: bool = False,
) -> None:
    vm = _run(binary, "run", str(script), cwd=cwd)
    assert vm.returncode == 0, f"VM failed for {script}:\n{vm.stderr}"
    assert vm.stdout.strip() == expected_stdout

    if _has_cranelift(binary):
        jit_flag = "--jit-strict" if strict_native else "--jit"
        jit = _run(binary, "run", jit_flag, str(script), cwd=cwd)
        assert jit.returncode == 0, f"JIT ({jit_flag}) failed for {script}:\n{jit.stderr}"
        assert jit.stdout.strip() == expected_stdout

        aot_bin = script.with_suffix(".aot_bin")
        build_args = ["build", "--aot-strict", str(script), "-o", str(aot_bin)] if strict_native else [
            "build", str(script), "-o", str(aot_bin)
        ]
        built = _run(binary, *build_args, cwd=cwd)
        assert built.returncode == 0, f"AOT build failed for {script}:\n{built.stderr}"
        aot = subprocess.run([str(aot_bin)], capture_output=True, text=True, cwd=cwd, check=False)
        assert aot.returncode == 0, aot.stderr
        assert aot.stdout.strip() == expected_stdout


def _assert_roundtrip(
    binary: Path,
    tmp_path: Path,
    name: str,
    human_src: str,
    expected_stdout: str,
    *,
    strict_check: bool = True,
    strict_native: bool = False,
) -> tuple[str, str]:
    human_path = tmp_path / f"{name}.mellow"
    human_path.write_text(human_src, encoding="utf-8")

    ai_src = _encode_ai(binary, human_path, cwd=tmp_path)
    assert ai_src.startswith("@mai1\n")
    ai_path = tmp_path / f"{name}.mai"
    ai_path.write_text(ai_src, encoding="utf-8")

    dec_src = _decode_human(binary, ai_path, cwd=tmp_path)
    dec_path = tmp_path / f"{name}_rt.mellow"
    dec_path.write_text(dec_src, encoding="utf-8")

    if strict_check:
        for p in (human_path, ai_path, dec_path):
            chk = _run(binary, "check", "--strict", "--json", str(p), cwd=tmp_path)
            assert chk.returncode == 0, f"check --strict failed on {p}:\n{chk.stdout}\n{chk.stderr}"
            assert json.loads(chk.stdout)["ok"] is True

    for p in (human_path, ai_path, dec_path):
        _assert_exec_parity(binary, p, expected_stdout, cwd=tmp_path, strict_native=strict_native)

    return ai_src, dec_src


def _install_local_pkg(project: Path, name: str, body: str) -> None:
    pkg_dir = project / "mellow_packages" / "installed" / name / "current" / "package"
    (pkg_dir / "src").mkdir(parents=True, exist_ok=True)
    (pkg_dir / "manifest.json").write_text(
        json.dumps({"name": name, "version": "0.1.0", "entry": "src/main.mellow"}) + "\n",
        encoding="utf-8",
    )
    (pkg_dir / "src" / "main.mellow").write_text(body, encoding="utf-8")


def _lsp_encode(payload: dict) -> bytes:
    raw = json.dumps(payload).encode("utf-8")
    return f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii") + raw


def test_shorthand1_import_encode_decode_and_run(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "import math as m\n"
        "use sys as system\n"
        "need io as out\n"
        "out.println(m.sqrt(16), type(system.cwd()))\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "imp", human, "4 str")
    assert "I math as m" in ai_src
    assert "I sys as system" in ai_src
    assert "I io as out" in ai_src
    assert "use " not in ai_src and "need " not in ai_src
    assert "import math as m" in dec_src
    assert "import sys as system" in dec_src
    assert "import io as out" in dec_src


def test_shorthand1_package_imports_and_colon_safety(native_binary: Path, tmp_path: Path) -> None:
    project = tmp_path / "pkgproj"
    project.mkdir()
    (project / "mellow.toml").write_text(
        'name = "pkgproj"\nversion = "0.1.0"\nentry = "src/main.mai"\n',
        encoding="utf-8",
    )
    _install_local_pkg(project, "demo-pkg", "def twice(x):\n    return x * 2\n")
    _install_local_pkg(project, "s", "def tag():\n    return \"s-ok\"\n")
    _install_local_pkg(project, "i", "def val():\n    return 77\n")

    quoted_human = (
        'import "pkg:demo-pkg" as p\n'
        "print(p.twice(9))\n"
    )
    ai_q, dec_q = _assert_roundtrip(native_binary, project, "quoted_pkg", quoted_human, "18", strict_check=False)
    assert 'I "pkg:demo-pkg" as p' in ai_q
    assert 'import "pkg:demo-pkg" as p' in dec_q

    unquoted_ai = project / "unquoted_pkg.mai"
    unquoted_ai.write_text(
        "@mai1\n"
        "I pkg:s as ms\n"
        "I pkg:i as mi\n"
        "P(ms.tag(),mi.val())\n",
        encoding="utf-8",
    )
    dec_u = _decode_human(native_binary, unquoted_ai, cwd=project)
    assert "import pkg:s as ms" in dec_u
    assert "import pkg:i as mi" in dec_u
    assert "pkg: str" not in dec_u and "pkg: int" not in dec_u
    _assert_exec_parity(native_binary, unquoted_ai, "s-ok 77", cwd=project)


def test_shorthand1_variable_I_and_mai1_compat(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "let I = 10\n"
        "I += 1\n"
        "print(I)\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "var_i", human, "11", strict_native=True)
    assert "L I=10" in ai_src
    assert "import " not in dec_src

    legacy_mai = tmp_path / "legacy_imp.mai"
    legacy_mai.write_text(
        "@mai1\n"
        "import math as m\n"
        "L I=10\n"
        "I+=1\n"
        "P(I,m.sqrt(25))\n",
        encoding="utf-8",
    )
    assert "import math as m" in _decode_human(native_binary, legacy_mai)
    _assert_exec_parity(native_binary, legacy_mai, "11 5")


def test_shorthand2_single_expr_functions_and_edge_cases(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "function dbl(x: int) -> int\n"
        "    return x * 2\n"
        "end\n"
        "function bump(x)\n"
        "    return x + 1\n"
        "end\n"
        "export fn scale(x: int) -> int\n"
        "    return x * 10\n"
        "end\n"
        "function mk(k: str, v: int) -> map\n"
        "    return {k: v}\n"
        "end\n"
        "function make_adder(a: int)\n"
        "    return fn(x): a + x\n"
        "end\n"
        "struct Box\n"
        "    x: int\n"
        "    function get(self) -> int\n"
        "        return self.x # getter\n"
        "    end\n"
        "    function add(self, y: int) -> int\n"
        "        return self.x + y\n"
        "    end\n"
        "end\n"
        "let m = mk(\"k\", 3)\n"
        "let add5 = make_adder(5)\n"
        "let b = Box(4)\n"
        "print(dbl(3), bump(3), scale(2), m[\"k\"], add5(7), b.get(), b.add(6))\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "single_expr", human, "6 4 20 3 12 4 10")
    assert "F dbl(x:i)->i=>x*2" in ai_src
    assert "F bump(x)=>x+1" in ai_src
    assert "EF scale(x:i)->i=>x*10" in ai_src
    assert "F mk(k:s,v:i)->mp=>{k:v}" in ai_src
    assert "F make_adder(a:i)=>(x)=>a+x" in ai_src
    assert "F get(self)->i=>self.x # getter\n" in ai_src
    assert "F add(self,y:i)->i=>self.x+y" in ai_src
    assert "function mk(k: str,v: int) -> map" in dec_src
    assert "return {k:v}" in dec_src


def test_shorthand2_non_foldable_fallback_and_mai1_compat(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "function multi(x: int) -> int\n"
        "    let y = x + 1\n"
        "    return y * 2\n"
        "end\n"
        "function bare() -> none\n"
        "    return\n"
        "end\n"
        "function hdr_cmt(x: int) -> int # hdr\n"
        "    return x + 3\n"
        "end\n"
        "function end_cmt(x: int) -> int\n"
        "    return x + 4\n"
        "end # done\n"
        "function multi_ret() -> list\n"
        "    return [\n"
        "        1, # one\n"
        "        2\n"
        "    ]\n"
        "end\n"
        "bare()\n"
        "print(multi(2), hdr_cmt(1), end_cmt(1), multi_ret()[1])\n"
    )
    ai_src, _ = _assert_roundtrip(native_binary, tmp_path, "nonfold", human, "6 4 5 2")
    assert "F multi(x:i)->i{L y=x+1;R y*2}" in ai_src
    assert "F bare()->n{R}" in ai_src
    assert "F hdr_cmt(x:i)->i{ # hdr" in ai_src
    assert "} # done" in ai_src

    legacy_mai = tmp_path / "legacy_fn.mai"
    legacy_mai.write_text(
        "@mai1\n"
        "F f(x:i)->i{R x*2}\n"
        "EF g(x:i)->i{R x+1}\n"
        "P(f(5),g(5))\n",
        encoding="utf-8",
    )
    _assert_exec_parity(native_binary, legacy_mai, "10 6", strict_native=True)


def test_shorthand3_inline_lambdas_roundtrip_and_guards(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "const K = 10\n"
        "struct Obj\n"
        "    v: int\n"
        "    function fn(self, x: int) -> int\n"
        "        return self.v + x\n"
        "    end\n"
        "end\n"
        "function make_linear(a: int)\n"
        "    return fn(b): fn(x): a * x + b\n"
        "end\n"
        "let f1 = fn(x): x * 2\n"
        "let f2 = skill(x): x * 3\n"
        "let f3 = lambda x: x + K\n"
        "let f4 = fn(i: int): i * 2\n"
        "let f5 = fn(): 42\n"
        "let obj = Obj(10)\n"
        "let m = {obj.fn(5): 1}\n"
        "print(f1(4), f2(4), f3(4), f4(5), f5(), make_linear(3)(7)(4), m[15])\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "lambdas", human, "8 12 14 10 42 19 1", strict_check=False)
    assert "L f1=(x)=>x*2" in ai_src
    assert "L f2=(x)=>x*3" in ai_src
    assert "L f3=(x)=>x+K" in ai_src
    assert "L f4=(i:i)=>i*2" in ai_src
    assert "L f5=()=>42" in ai_src
    assert "F make_linear(a:i)=>(b)=>(x)=>a*x+b" in ai_src
    assert "obj.fn(5)" in ai_src
    assert "fn(i: int): i*2" in dec_src
    assert "int * 2" not in dec_src

    legacy_mai = tmp_path / "legacy_lam.mai"
    legacy_mai.write_text(
        "@mai1\n"
        "L a=fn(x): x * 2\n"
        "L b=lambda x: x + 3\n"
        "P(a(6),b(6))\n",
        encoding="utf-8",
    )
    _assert_exec_parity(native_binary, legacy_mai, "12 9")


def test_shorthand4_inline_comments_everywhere(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "# standalone header\n"
        "let x = 1 # top inline\n"
        "struct Pair\n"
        "    a: int # first field\n"
        "    b: int # second field\n"
        "end # end struct\n"
        "if x > 0\n"
        "    x += 2\n"
        "end # after if\n"
        "let xs = [\n"
        "    10, # item [1] \"ok\"\n"
        "    20 # keep {braces}\n"
        "]\n"
        "let mp = {\n"
        "    \"k\": 30 # map comment [x]\n"
        "}\n"
        "let p = Pair(x, xs[0] + mp[\"k\"])\n"
        "print(p.a, p.b)\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "comments", human, "3 40")
    lines = ai_src.splitlines()
    assert "# standalone header" in lines
    assert any(l.startswith("L x=1") and "# top inline" in l for l in lines)
    assert any("a:i # first field" in l for l in lines)
    assert any("b:i" in l and "# second field" in l for l in lines)
    assert any("} # end struct" in l for l in lines)
    assert any("} # after if" in l for l in lines)
    assert any("# item [1] \"ok\"" in l for l in lines)
    assert any("# keep {braces}" in l for l in lines)
    assert any("# map comment [x]" in l for l in lines)

    for marker in ("# standalone header", "# top inline", "# first field", "# end struct", "# after if", "# item [1] \"ok\"", "# map comment [x]"):
        assert marker in dec_src

    # Unmatched quote + bracket inside bracket_depth > 0 comment must not corrupt AI decode state
    unmatched = tmp_path / "unmatched_cmt.mai"
    unmatched.write_text(
        "@mai1\n"
        "L xs=[\n"
        "1, # don't [break]\n"
        "2\n"
        "]\n"
        "L tail=9\n",
        encoding="utf-8",
    )
    dec_unmatched = _decode_human(native_binary, unmatched)
    assert "# don't [break]" in dec_unmatched
    assert "let tail=9" in dec_unmatched


def test_item4_spacing_guards_and_user_types(native_binary: Path, tmp_path: Path) -> None:
    human = (
        "struct Vec2\n"
        "    x: int\n"
        "    y: int\n"
        "end\n"
        "enum Mode\n"
        "    Fast = 1\n"
        "end\n"
        "function add_vec(a: Vec2, other: Vec2, m: Mode) -> Vec2\n"
        "    return Vec2(a.x + other.x + m, a.y + other.y)\n"
        "end\n"
        "let a = 5\n"
        "let xs = [2, 3]\n"
        "let ys = [1, *xs, 4]\n"
        "let v = add_vec(Vec2(1, 2), Vec2(3, 4), Mode.Fast)\n"
        "print(a - -1, 10 / 2, 2 ** 3, ys[1], v.x, v.y)\n"
    )
    ai_src, dec_src = _assert_roundtrip(native_binary, tmp_path, "spacing", human, "6 5 8 2 5 6")
    assert "a:Vec2,other:Vec2,m:Mode)->Vec2" in ai_src
    assert "a--1" not in ai_src
    assert "a - -1" in ai_src or "a- -1" in ai_src
    assert "10/2" in ai_src
    assert "2**3" in ai_src
    assert "a: Vec2,other: Vec2,m: Mode) -> Vec2" in dec_src
    assert "->  Vec2" not in dec_src

    # Pure typed struct+arithmetic subset also verifies Cranelift --jit-strict & --aot-strict
    strict_human = (
        "struct Vec2\n"
        "    x: int\n"
        "    y: int\n"
        "end\n"
        "function add_vec(a: Vec2, other: Vec2) -> Vec2\n"
        "    return Vec2(a.x + other.x, a.y + other.y)\n"
        "end\n"
        "let a = 5\n"
        "let v = add_vec(Vec2(1, 2), Vec2(3, 4))\n"
        "print(a - -1, 10 / 2, 2 ** 3, v.x, v.y)\n"
    )
    _assert_roundtrip(native_binary, tmp_path, "spacing_strict", strict_human, "6 5 8 4 6", strict_native=True)

    # Raise `! "msg"` guard + `//` comment guard
    try_human = (
        "let q = 10 / 2 // half\n"
        "try\n"
        "    raise \"boom\"\n"
        "catch e\n"
        "    print(e, q)\n"
        "end\n"
    )
    try_ai, _ = _assert_roundtrip(native_binary, tmp_path, "raise_guard", try_human, "boom 5", strict_check=False)
    assert '! "boom"' in try_ai
    assert "10/2 # half" in try_ai

    # Synthetic `/ /` and `* *` token-collision guards during `--to-ai`
    guard_probe = tmp_path / "guard_probe.mellow"
    guard_probe.write_text("let p = a / / b\nlet q = a * *b\n", encoding="utf-8")
    probe_ai = _encode_ai(native_binary, guard_probe, cwd=tmp_path)
    assert "//" not in probe_ai
    assert "**" not in probe_ai


def test_shorthands_check_test_runner_and_smap_diagnostics(native_binary: Path, tmp_path: Path) -> None:
    tdir = tmp_path / "ai_suite"
    tdir.mkdir()
    (tdir / "shorthand_test.mai").write_text(
        "@mai1\n"
        "F dbl(x:i)->i=>x*2 # inline fn cmt\n"
        "F test_shorthands(){\n"
        "I math as m\n"
        "L f=(x)=>x+1\n"
        "L xs=[\n"
        "1, # item [1] \"ok\"\n"
        "2\n"
        "]\n"
        "assert.eq(dbl(5)+f(2)+xs[1]+m.sqrt(9),18)\n"
        "}\n",
        encoding="utf-8",
    )
    t_res = _run(native_binary, "test", "--json", str(tdir))
    assert t_res.returncode == 0, f"{t_res.stdout}\n{t_res.stderr}"
    t_data = json.loads(t_res.stdout)
    assert t_data["ok"] is True
    assert t_data["passed"] == 1
    assert t_data["failed"] == 0

    # Line mapping after single-expr functions + inline comments + multi-line bracket expr
    bad_ai = tmp_path / "smap_shorthands.mai"
    bad_ai.write_text(
        "@mai1\n"                                   # line 1
        "F dbl(x:i)->i=>x*2 # single-expr\n"       # line 2
        "L f=(x)=>x+1 # lambda\n"                   # line 3
        "L xs=[\n"                                  # line 4
        "1, # item [1] \"ok\"\n"                    # line 5
        "2\n"                                       # line 6
        "] # closed\n"                              # line 7
        "P(1 + (2 * 3)\n",                          # line 8 (syntax error!)
        encoding="utf-8",
    )
    chk = _run(native_binary, "check", "--json", str(bad_ai))
    assert chk.returncode == 1
    chk_data = json.loads(chk.stdout)
    assert chk_data["ok"] is False
    assert chk_data["diagnostics"][0]["line"] == 8, chk_data

    lsp_in = _lsp_encode({
        "jsonrpc": "2.0",
        "method": "textDocument/didOpen",
        "params": {
            "textDocument": {
                "uri": bad_ai.as_uri(),
                "languageId": "mellow",
                "version": 1,
                "text": bad_ai.read_text(encoding="utf-8"),
            }
        },
    }) + _lsp_encode({"jsonrpc": "2.0", "method": "exit"})
    lsp_proc = subprocess.run([str(native_binary), "lsp"], input=lsp_in, capture_output=True, check=False)
    assert lsp_proc.returncode == 0, lsp_proc.stderr
    body_start = lsp_proc.stdout.find(b"\r\n\r\n") + 4
    diag_msg = json.loads(lsp_proc.stdout[body_start:].decode("utf-8"))
    assert diag_msg["params"]["diagnostics"][0]["range"]["start"]["line"] == 7, diag_msg


def test_regression_bracket_opening_inline_comment_and_to_ai_idempotency(
    native_binary: Path, tmp_path: Path
) -> None:
    for idx, cmt in enumerate(("# comment on opening line", "// slash comment", "-- dash comment")):
        src = (
            f"let xs = [ {cmt}\n"
            "    1,\n"
            "    2\n"
            "]\n"
            "print(xs[0], xs[1])\n"
        )
        hp = tmp_path / f"open_cmt_{idx}.mellow"
        hp.write_text(src, encoding="utf-8")
        ai_src = _encode_ai(native_binary, hp, cwd=tmp_path)
        ap = tmp_path / f"open_cmt_{idx}.mai"
        ap.write_text(ai_src, encoding="utf-8")
        chk = _run(native_binary, "check", "--strict", str(ap), cwd=tmp_path)
        assert chk.returncode == 0, f"{chk.stdout}\n{chk.stderr}\nAI:\n{ai_src}"
        _assert_exec_parity(native_binary, ap, "1 2", cwd=tmp_path)

    mai_src = (
        "@mai1\n"
        "L xs=[\n"
        "1, # item 1\n"
        "2 # item 2\n"
        "]\n"
        "P(xs[0],xs[1])\n"
    )
    p0 = tmp_path / "idem0.mai"
    p0.write_text(mai_src, encoding="utf-8")
    ai1 = _encode_ai(native_binary, p0, cwd=tmp_path)
    p1 = tmp_path / "idem1.mai"
    p1.write_text(ai1, encoding="utf-8")
    ai2 = _encode_ai(native_binary, p1, cwd=tmp_path)
    p2 = tmp_path / "idem2.mai"
    p2.write_text(ai2, encoding="utf-8")

    for encoded in (ai1, ai2):
        assert "# item 1" in encoded
        assert "# item 2" in encoded
    assert ai1 == ai2
    _assert_exec_parity(native_binary, p1, "1 2", cwd=tmp_path)
    _assert_exec_parity(native_binary, p2, "1 2", cwd=tmp_path)


def test_regression_multiline_arrow_fn_smap_line_mapping(native_binary: Path, tmp_path: Path) -> None:
    bad_ai = tmp_path / "multiline_arrow_smap.mai"
    bad_ai.write_text(
        "@mai1\n"         # line 1
        "F mk()->ls=>[\n"  # line 2
        "1,\n"            # line 3
        "2\n"             # line 4
        "]\n"             # line 5
        "P(1 + (2 * 3)\n", # line 6
        encoding="utf-8",
    )
    chk = _run(native_binary, "check", "--json", str(bad_ai))
    assert chk.returncode == 1
    data = json.loads(chk.stdout)
    assert data["ok"] is False
    assert data["diagnostics"][0]["line"] == 6, data
