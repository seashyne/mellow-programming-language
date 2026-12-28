import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "bin" / "mellow"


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


def test_check_json_pass_compile_error_and_strict(tmp_path: Path) -> None:
    good = tmp_path / "good.mellow"
    good.write_text("function add(a: int, b: int) -> int\n    return a + b\nend\nprint(add(1, 2))\n", encoding="utf-8")
    r_ok = subprocess.run([str(BIN), "check", "--json", "--strict", str(good)], capture_output=True, text=True)
    assert r_ok.returncode == 0
    d_ok = json.loads(r_ok.stdout)
    assert d_ok["ok"] is True
    assert d_ok["diagnostics"] == []

    bad = tmp_path / "bad.mellow"
    bad.write_text("let a = 1\nprint(1 + (2 * 3)\n", encoding="utf-8")
    r_bad = subprocess.run([str(BIN), "check", "--json", str(bad)], capture_output=True, text=True)
    assert r_bad.returncode == 1
    d_bad = json.loads(r_bad.stdout)
    assert d_bad["ok"] is False
    assert d_bad["diagnostics"][0]["line"] == 2
    assert d_bad["diagnostics"][0]["severity"] == "error"

    legacy = tmp_path / "legacy.mellow"
    legacy.write_text("local x = 1\nprint(x)\n", encoding="utf-8")
    r_leg = subprocess.run([str(BIN), "check", "--json", "--strict", str(legacy)], capture_output=True, text=True)
    assert r_leg.returncode == 1
    d_leg = json.loads(r_leg.stdout)
    assert d_leg["ok"] is False
    assert any(d["source"] == "canonical" for d in d_leg["diagnostics"])


def test_native_lsp_stdio_diagnostics_format_and_completion() -> None:
    uri = "file:///tmp/sample.mellow"
    stream = b"".join([
        _lsp_encode({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}}),
        _lsp_encode({
            "jsonrpc": "2.0",
            "method": "textDocument/didOpen",
            "params": {"textDocument": {"uri": uri, "languageId": "mellow", "version": 1, "text": "def f(x):\n    return x\n"}},
        }),
        _lsp_encode({"jsonrpc": "2.0", "id": 2, "method": "textDocument/formatting", "params": {"textDocument": {"uri": uri}}}),
        _lsp_encode({"jsonrpc": "2.0", "id": 3, "method": "textDocument/completion", "params": {"textDocument": {"uri": uri}}}),
        _lsp_encode({
            "jsonrpc": "2.0",
            "method": "textDocument/didChange",
            "params": {"textDocument": {"uri": uri, "version": 2}, "contentChanges": [{"text": "print(1 + (2)\n"}]},
        }),
        _lsp_encode({"jsonrpc": "2.0", "id": 4, "method": "shutdown"}),
        _lsp_encode({"jsonrpc": "2.0", "method": "exit"}),
    ])
    proc = subprocess.run([str(BIN), "lsp"], input=stream, capture_output=True, check=False)
    assert proc.returncode == 0, proc.stderr
    msgs = _lsp_decode_all(proc.stdout)
    by_id = {m["id"]: m for m in msgs if "id" in m}
    assert by_id[1]["result"]["serverInfo"]["name"] == "mellow-lsp"
    assert "function f(x)" in by_id[2]["result"][0]["newText"]
    labels = {item["label"] for item in by_id[3]["result"]}
    assert {"function", "let", "const", "end", "push"}.issubset(labels)
    diags = [m for m in msgs if m.get("method") == "textDocument/publishDiagnostics"]
    assert len(diags) == 2
    assert any(d["severity"] == 2 for d in diags[0]["params"]["diagnostics"])
    assert any(d["severity"] == 1 for d in diags[1]["params"]["diagnostics"])


def test_builtin_test_runner_human_ai_and_json(tmp_path: Path) -> None:
    tdir = tmp_path / "suite"
    tdir.mkdir()
    (tdir / "test_math.mellow").write_text(
        "function test_pass_add()\n"
        "    print(\"noisy test output\")\n"
        "    assert.eq(2 + 3, 5)\n"
        "end\n"
        "function test_fail_boom()\n"
        "    raise \"expected boom\"\n"
        "end\n",
        encoding="utf-8",
    )
    (tdir / "ai_test.mai").write_text("@mai1\nF test_ai(){assert.eq(10 * 2,20)}\n", encoding="utf-8")

    r_txt = subprocess.run([str(BIN), "test", str(tdir)], capture_output=True, text=True)
    assert r_txt.returncode == 1
    assert "[PASS]" in r_txt.stdout
    assert "[FAIL]" in r_txt.stdout
    assert "2 passed, 1 failed" in r_txt.stdout

    r_json = subprocess.run([str(BIN), "test", "--json", str(tdir)], capture_output=True, text=True)
    assert r_json.returncode == 1
    data = json.loads(r_json.stdout)
    assert data["ok"] is False
    assert data["passed"] == 2
    assert data["failed"] == 1
