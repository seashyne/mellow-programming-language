"""Regression tests for built-in security, precision, streaming, and server hardening."""

from __future__ import annotations

import http.server
import json
import os
import socket
import subprocess
import textwrap
import threading
import time
from pathlib import Path

import pytest


def _run(
    binary: Path,
    source: str,
    cwd: Path,
    *flags: str,
    env: dict[str, str] | None = None,
) -> subprocess.CompletedProcess[str]:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    merged_env = os.environ.copy()
    if env:
        merged_env.update(env)
    return subprocess.run(
        [str(binary), "run", *flags, str(script)],
        capture_output=True,
        text=True,
        cwd=cwd,
        env=merged_env,
        check=False,
        timeout=30,
    )


def test_ffi_env_opt_in_rejected_when_zero(native_binary: Path, tmp_path: Path) -> None:
    res = _run(
        native_binary,
        'let lib = ffi.load("nonexistent.so")\nprint("unreachable")\n',
        tmp_path,
        env={"MELLOW_ALLOW_FFI": "0"},
    )
    assert res.returncode == 1
    assert "SANDBOX: ffi is disabled" in res.stderr
    assert "unreachable" not in res.stdout


@pytest.mark.parametrize("bad_path", ["sub/../../secret.jsonl", "sub/..", "a/../b.csv", "a\\..\\b.csv"])
def test_data_blocks_nested_parent_traversal(
    native_binary: Path, tmp_path: Path, bad_path: str
) -> None:
    res = _run(
        native_binary,
        f'let s = data_open_jsonl({json.dumps(bad_path)}, 10)\nprint(s)\n',
        tmp_path,
    )
    assert res.returncode != 0
    assert 'fs: ".." traversal is blocked' in res.stderr


def test_data_blocks_nul_byte_and_allows_double_dots_in_name(
    native_binary: Path, tmp_path: Path
) -> None:
    good = tmp_path / "data..v2.jsonl"
    good.write_text('{"id": 1}\n', encoding="utf-8")
    res = _run(
        native_binary,
        """
        let s = data_open_jsonl("data..v2.jsonl", 10)
        let batch = data_next(s)
        print(len(batch))
        print(batch[0]["id"])
        """,
        tmp_path,
    )
    assert res.returncode == 0, res.stderr
    assert res.stdout.splitlines() == ["1", "1"]

    nul = _run(
        native_binary,
        'let s = data_open_jsonl("bad\\u0000.jsonl", 10)\nprint(s)\n',
        tmp_path,
    )
    assert nul.returncode != 0
    assert "invalid path" in nul.stderr


def test_data_streaming_handles_large_jsonl_and_csv_across_buffer_boundary(
    native_binary: Path, tmp_path: Path
) -> None:
    jsonl = tmp_path / "big.jsonl"
    with jsonl.open("wb") as f:
        for i in range(400):
            payload = {"i": i, "pad": "x" * 80}
            sep = b"\r\n" if i % 2 == 0 else b"\n"
            f.write(json.dumps(payload).encode("utf-8") + sep)
        f.write(b"\n")
    csv_file = tmp_path / "big.csv"
    with csv_file.open("wb") as f:
        f.write(b"name,note\r\n")
        for i in range(250):
            note = f'line {i} "quoted"\nsecond'
            escaped = note.replace('"', '""')
            f.write(f'row{i},"{escaped}{"y" * 60}"\r\n'.encode("utf-8"))

    res = _run(
        native_binary,
        """
        let js = data_open_jsonl("big.jsonl", 120)
        let total_j = 0
        let last_i = -1
        let b = data_next(js)
        while len(b) > 0:
            total_j = total_j + len(b)
            last_i = b[len(b) - 1]["i"]
            if len(b) < 120:
                break
            b = data_next(js)
        print(total_j)
        print(last_i)

        let cs = data_open_csv("big.csv", 100)
        let total_c = 0
        let first_name = ""
        let last_name = ""
        let cb = data_next(cs)
        while len(cb) > 0:
            if total_c == 0:
                first_name = cb[0]["name"]
            total_c = total_c + len(cb)
            last_name = cb[len(cb) - 1]["name"]
            if len(cb) < 100:
                break
            cb = data_next(cs)
        print(total_c)
        print(first_name)
        print(last_name)
        """,
        tmp_path,
    )
    assert res.returncode == 0, res.stderr
    assert res.stdout.splitlines() == ["400", "399", "250", "row0", "row249"]


def test_data_streaming_rejects_oversized_jsonl_record(
    native_binary: Path, tmp_path: Path
) -> None:
    huge = tmp_path / "huge.jsonl"
    huge.write_text('{"x":"' + ("a" * 1100000) + '"}\n', encoding="utf-8")
    res = _run(
        native_binary,
        """
        let s = data_open_jsonl("huge.jsonl", 10)
        let b = data_next(s)
        print(len(b))
        """,
        tmp_path,
    )
    assert res.returncode != 0
    assert "JSONL record too large" in res.stderr


@pytest.mark.parametrize("pragma_sql", ["PRAGMA user_version = 5", "PRAGMA wal_checkpoint(FULL)"])
def test_data_sqlite_query_blocks_mutating_pragmas(
    native_binary: Path, tmp_path: Path, pragma_sql: str
) -> None:
    res = _run(
        native_binary,
        f"""
        let db = data_sqlite_open(":memory:")
        print(data_sqlite_query(db, {json.dumps(pragma_sql)}))
        """,
        tmp_path,
        "--data-write",
    )
    assert res.returncode != 0
    assert "read-only PRAGMA" in res.stderr


def test_net_allowlist_enforces_url_boundary(native_binary: Path, tmp_path: Path) -> None:
    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            body = json.dumps({"ok": True}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format, *args):
            return

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    port = server.server_address[1]
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        origin = f"http://127.0.0.1:{port}"
        ok_res = _run(
            native_binary,
            f'let r = net_http_get("{origin}/ping")\nprint(r["ok"])\n',
            tmp_path,
            "--allow-net",
            f"--net-http-allow={origin}",
        )
        assert ok_res.returncode == 0, ok_res.stderr
        assert ok_res.stdout.strip() == "true"

        for bad_url in (
            f"{origin}0/ping",
            f"{origin}.evil.com/ping",
            f"{origin}@evil.com/ping",
        ):
            bad_res = _run(
                native_binary,
                f'let r = net_http_get("{bad_url}")\nprint(r)\n',
                tmp_path,
                "--allow-net",
                f"--net-http-allow={origin}",
            )
            assert bad_res.returncode != 0
            assert "url not allowlisted" in bad_res.stderr

        path_bad = _run(
            native_binary,
            f'let r = net_http_get("{origin}/api2")\nprint(r)\n',
            tmp_path,
            "--allow-net",
            f"--net-http-allow={origin}/api",
        )
        assert path_bad.returncode != 0
        assert "url not allowlisted" in path_bad.stderr
    finally:
        server.shutdown()
        server.server_close()


def test_money_exact_decimal_quantize_and_overflow(native_binary: Path, tmp_path: Path) -> None:
    res = _run(
        native_binary,
        """
        let big = money("999999999999.99", "THB")
        print(money_format(money_mul(big, "1.07")))
        print(money_format(money_mul(money("1.00", "THB"), "0.105")))
        print(money_format(money_mul(money("10.00", "THB"), 0.1)))
        print(money_format(money_div(money("10.00", "THB"), "3")))
        print(money_format(money_div(money("1.00", "THB"), "0.4")))
        print(money_format(money("-0.005", "USD")))
        print(money_format(money("-0.004", "USD")))
        let q0 = money_quantize(money("12.34", "THB"), "1")
        let q1 = money_quantize(money("12.34", "THB"), "0.1")
        let q3 = money_quantize(money("12.34", "THB"), "0.001")
        let q4 = money_quantize(money("12.34", "THB"), 4)
        print(money_format(q0))
        print(money_format(q1))
        print(money_format(q3))
        print(money_format(q4))
        print(money_format(money_add(q3, money("0.01", "THB"))))
        print(money_eq(money_quantize(money("1.50", "THB"), "0.1"), money("1.50", "THB")))
        """,
        tmp_path,
    )
    assert res.returncode == 0, res.stderr
    assert res.stdout.splitlines() == [
        "THB 1069999999999.99",
        "THB 0.11",
        "THB 1.00",
        "THB 3.33",
        "THB 2.50",
        "USD -0.01",
        "USD 0.00",
        "THB 12",
        "THB 12.3",
        "THB 12.340",
        "THB 12.3400",
        "THB 12.350",
        "true",
    ]

    overflow = _run(
        native_binary,
        'let x = money_add(money("92233720368547758.00", "USD"), money("1.00", "USD"))\nprint(x)\n',
        tmp_path,
    )
    assert overflow.returncode != 0

    bad_scale = _run(
        native_binary,
        'let x = money_quantize(money("1.00", "USD"), "0.05")\nprint(x)\n',
        tmp_path,
    )
    assert bad_scale.returncode != 0


def test_ledger_many_metadata_keys_and_verify_overflow(
    native_binary: Path, tmp_path: Path
) -> None:
    keys = ", ".join(f'"k{i}": {i}' for i in range(80))
    res = _run(
        native_binary,
        f"""
        let book = ledger_create("THB")
        let posted = ledger_post(book, "tx-wide", [{{"account": "cash", "amount": "10.00"}}, {{"account": "rev", "amount": "-10.00"}}], "wide", {{{keys}}})
        let st = ledger_verify(posted)
        print(st["ok"])
        print(st["count"])
        """,
        tmp_path,
    )
    assert res.returncode == 0, res.stderr
    assert res.stdout.splitlines() == ["true", "1"]

    ov = _run(
        native_binary,
        """
        let book = ledger_create("USD")
        let bad = ledger_post(book, "tx-ov", [
            {"account": "a", "amount": "92233720368547758.00"},
            {"account": "b", "amount": "1.00"},
            {"account": "c", "amount": "-92233720368547759.00"}
        ], "overflow")
        print(bad)
        """,
        tmp_path,
    )
    assert ov.returncode != 0
    assert "overflow" in ov.stderr


def test_game_collide_aabb_rejects_negative_size(native_binary: Path, tmp_path: Path) -> None:
    res = _run(
        native_binary,
        """
        let a = game.entity_create("a", 0, 0, -5, 5)
        let b = game.entity_create("b", -2, 0, 5, 5)
        let c = game.entity_create("c", 0, 0, 5, 5)
        print(game.collide_aabb(a, b))
        print(game.collide_aabb(c, b))
        """,
        tmp_path,
    )
    assert res.returncode == 0, res.stderr
    assert res.stdout.splitlines() == ["false", "true"]


def test_server_handles_split_large_post_body(native_binary: Path, tmp_path: Path) -> None:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]

    app = tmp_path / "srv.mellow"
    app.write_text(
        textwrap.dedent(
            """
            use server as server
            let req = server.request()
            if req["path"] == "/echo":
                server.json({"len": len(req["body"]), "method": req["method"]})
            """
        ).lstrip("\n"),
        encoding="utf-8",
    )
    proc = subprocess.Popen(
        [str(native_binary), "server", "serve", str(app), "--host", "127.0.0.1", "--port", str(port)],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        # Wait until the server begins listening.
        deadline = time.time() + 5.0
        while time.time() < deadline:
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=0.5):
                    break
            except OSError:
                time.sleep(0.05)

        body = b"z" * 80000
        req_head = (
            f"POST /echo HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n"
            f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n"
        ).encode("ascii")
        with socket.create_connection(("127.0.0.1", port), timeout=5.0) as sock:
            sock.sendall(req_head)
            time.sleep(0.05)
            sock.sendall(body[:30000])
            time.sleep(0.05)
            sock.sendall(body[30000:])
            chunks = []
            while True:
                data = sock.recv(4096)
                if not data:
                    break
                chunks.append(data)
        resp = b"".join(chunks).decode("utf-8")
        assert resp.startswith("HTTP/1.1 200 OK\r\n"), resp[:200]
        payload = json.loads(resp.split("\r\n\r\n", 1)[1])
        assert payload == {"len": 80000, "method": "POST"}
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
