import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin" / "mellow"


def _run_mellow(*args: str, env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run([str(BIN), *args], capture_output=True, text=True, env=env, check=False)


def _lsp_encode(payload: dict) -> bytes:
    raw = json.dumps(payload).encode("utf-8")
    return f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii") + raw


def _lsp_decode_all(data: bytes) -> list[dict]:
    msgs: list[dict] = []
    pos = 0
    while pos < len(data):
        hdr_end = data.find(b"\r\n\r\n", pos)
        if hdr_end < 0:
            break
        hdr = data[pos:hdr_end].decode("ascii", errors="ignore")
        clen = 0
        for line in hdr.splitlines():
            if line.lower().startswith("content-length:"):
                clen = int(line.split(":", 1)[1].strip())
        body_start = hdr_end + 4
        body = data[body_start : body_start + clen]
        if len(body) < clen:
            break
        msgs.append(json.loads(body.decode("utf-8")))
        pos = body_start + clen
    return msgs


def test_functional_list_methods_human_and_mai(tmp_path: Path) -> None:
    human = tmp_path / "hof.mellow"
    human.write_text(
        "function sq(x: int) -> int\n"
        "    return x * x\n"
        "end\n"
        "function compute(rate: float) -> float\n"
        "    let prices = [50.0, 120.0, 200.0, 80.0, 300.0]\n"
        "    return prices.filter(fn(x): x > 100.0).map(fn(x): x * rate).sum()\n"
        "end\n"
        "let nums = [1, 2, 3, 4, 5]\n"
        "let s1 = nums.map(sq).filter(fn(x): x > 5).sum()\n"
        "let prod = nums.fold(1, fn(acc, x): acc * x)\n"
        "let red = list.reduce(list.map(list.filter(nums, fn(x): x % 2 == 1), fn(x): x * 10), 0, fn(a, b): a + b)\n"
        "let empty_sum = [].sum()\n"
        "let empty_fsum = [].sum(2.5)\n"
        "print(s1, prod, red, empty_sum, empty_fsum, compute(1.5))\n",
        encoding="utf-8",
    )
    res = _run_mellow("run", str(human))
    assert res.returncode == 0, res.stderr
    assert res.stdout.strip() == "50 120 90 0 2.5 930"

    mai = tmp_path / "hof.mai"
    mai.write_text(
        "@mai1\n"
        "L xs=[1,2,3,4,5,6]\n"
        "L k=3\n"
        "L total=xs.filter((x)=>x%2==0).map((x)=>x*k).sum()\n"
        "L tag=xs.fold(\"v\",(a,x)=>a+\"-\"+str(x))\n"
        "P(total,tag)\n",
        encoding="utf-8",
    )
    res_mai = _run_mellow("run", str(mai))
    assert res_mai.returncode == 0, res_mai.stderr
    assert res_mai.stdout.strip() == "36 v-1-2-3-4-5-6"


def test_lsp_hover_and_definition_human_and_mai() -> None:
    uri_h = "file:///tmp/nav.mellow"
    src_h = (
        "struct Vec2\n"
        "    x: float\n"
        "    y: float\n"
        "end\n"
        "function add_tax(price: float) -> float\n"
        "    return price * 1.07\n"
        "end\n"
        "let xs = [1, 2, 3]\n"
        "print(add_tax(100.0), xs.map(fn(v): v * 2).sum())\n"
    )
    uri_m = "file:///tmp/nav.mai"
    src_m = (
        "@mai1\n"
        "S Box{w:i;h:i}\n"
        "F area(b:Box)->i=>b.w*b.h\n"
        "L b=Box(3,4);P(area(b))\n"
    )
    stream = b"".join([
        _lsp_encode({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}}),
        _lsp_encode({
            "jsonrpc": "2.0",
            "method": "textDocument/didOpen",
            "params": {"textDocument": {"uri": uri_h, "languageId": "mellow", "version": 1, "text": src_h}},
        }),
        # Definition + Hover on `add_tax` call on line 8 (`print(add_tax(...)`)
        _lsp_encode({
            "jsonrpc": "2.0",
            "id": 2,
            "method": "textDocument/definition",
            "params": {"textDocument": {"uri": uri_h}, "position": {"line": 8, "character": 8}},
        }),
        _lsp_encode({
            "jsonrpc": "2.0",
            "id": 3,
            "method": "textDocument/hover",
            "params": {"textDocument": {"uri": uri_h}, "position": {"line": 8, "character": 8}},
        }),
        # Hover on builtin `.map` on line 8 (`xs.map(...)`, col 26)
        _lsp_encode({
            "jsonrpc": "2.0",
            "id": 4,
            "method": "textDocument/hover",
            "params": {"textDocument": {"uri": uri_h}, "position": {"line": 8, "character": 26}},
        }),
        # Open `.mai` doc and test definition + hover on `area` at line 3 (`L b=Box(3,4);P(area(b))`, col 16)
        _lsp_encode({
            "jsonrpc": "2.0",
            "method": "textDocument/didOpen",
            "params": {"textDocument": {"uri": uri_m, "languageId": "mellow", "version": 1, "text": src_m}},
        }),
        _lsp_encode({
            "jsonrpc": "2.0",
            "id": 5,
            "method": "textDocument/definition",
            "params": {"textDocument": {"uri": uri_m}, "position": {"line": 3, "character": 16}},
        }),
        _lsp_encode({
            "jsonrpc": "2.0",
            "id": 6,
            "method": "textDocument/hover",
            "params": {"textDocument": {"uri": uri_m}, "position": {"line": 3, "character": 16}},
        }),
        _lsp_encode({"jsonrpc": "2.0", "id": 7, "method": "shutdown"}),
        _lsp_encode({"jsonrpc": "2.0", "method": "exit"}),
    ])
    proc = subprocess.run([str(BIN), "lsp"], input=stream, capture_output=True, check=False)
    assert proc.returncode == 0, proc.stderr
    msgs = {m["id"]: m for m in _lsp_decode_all(proc.stdout) if "id" in m}

    caps = msgs[1]["result"]["capabilities"]
    assert caps["hoverProvider"] is True
    assert caps["definitionProvider"] is True

    assert msgs[2]["result"]["range"]["start"] == {"line": 4, "character": 9}
    assert "function add_tax(price: float) -> float" in msgs[3]["result"]["contents"]["value"]
    assert "list.map" in msgs[4]["result"]["contents"]["value"]

    assert msgs[5]["result"]["range"]["start"] == {"line": 2, "character": 2}
    assert "function area(b: Box) -> int" in msgs[6]["result"]["contents"]["value"]


def test_mai_column_source_map_and_package_import_mapping(tmp_path: Path) -> None:
    # 1. Column-accurate compile diagnostic on packed `;`-separated `.mai` line
    packed_err = tmp_path / "packed_err.mai"
    packed_err.write_text("@mai1\nL a=10;L b=20;P(a+unknown_xyz)\n", encoding="utf-8")
    chk = _run_mellow("check", "--json", str(packed_err))
    assert chk.returncode == 1
    d = json.loads(chk.stdout)
    assert d["diagnostics"][0]["line"] == 2
    assert d["diagnostics"][0]["col"] >= 15, d

    # 2. Column-accurate runtime error on packed `.mai` line
    packed_rt = tmp_path / "packed_rt.mai"
    packed_rt.write_text("@mai1\nL a=10;L b=a/0;P(b)\n", encoding="utf-8")
    rt = _run_mellow("run", str(packed_rt))
    assert rt.returncode == 1
    assert f"{packed_rt}:2:8:" in rt.stderr, rt.stderr

    # 3. Source map stays active even when `.mai` imports an installed package
    pkg_home = ROOT / "tests" / "fixtures" / "mellow_packages"
    env = dict(os.environ)
    env["MELLOW_HOME"] = str(pkg_home)
    imp_err = tmp_path / "with_pkg.mai"
    imp_err.write_text(
        "@mai1\n"
        "I \"pkg:core-print\" as cp\n"
        "L x=1;L y=x+bad_ident\n",
        encoding="utf-8",
    )
    chk_imp = _run_mellow("check", "--json", str(imp_err), env=env)
    assert chk_imp.returncode == 1
    d_imp = json.loads(chk_imp.stdout)
    assert d_imp["diagnostics"][0]["line"] == 3, d_imp
    assert d_imp["diagnostics"][0]["col"] >= 7, d_imp


def test_textmate_grammar_includes_mai_and_hof_methods() -> None:
    tm_path = ROOT / "vscode-extension" / "syntaxes" / "mellowlang.tmLanguage.json"
    data = json.loads(tm_path.read_text(encoding="utf-8"))
    repo = data["repository"]
    assert "ai_compact" in repo
    assert "methods" in repo
    methods_match = repo["methods"]["patterns"][0]["match"]
    for m in ("map", "filter", "fold", "reduce", "sum"):
        assert m in methods_match
