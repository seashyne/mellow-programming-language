"""Standalone C parity for the native HTTP host bindings.

The native runtime reuses the package client's HTTP(S) transport for
`net_http_get` / `net_http_post`, with the same deny-by-default sandbox,
prefix allowlist, bearer token, JSON-object response, and byte quota as the
Python reference VM. WebSocket calls fail with an explicit message until the
native client lands.
"""

from __future__ import annotations

import asyncio
import contextlib
import io
import json
import os
import ssl
import subprocess
import textwrap
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

from mellowlang.compiler import Compiler
from mellowlang.vm import MellowVM, RunConfig


class _Handler(BaseHTTPRequestHandler):
    def _send(self, obj: object, code: int = 200) -> None:
        raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self) -> None:  # noqa: N802 - http.server API
        if self.path == "/big":
            self._send({"blob": "a" * 5000})
        elif self.path == "/missing":
            self._send({"error": "nope"}, 404)
        else:
            self._send(
                {
                    "ok": True,
                    "path": self.path,
                    "auth": self.headers.get("Authorization", ""),
                }
            )

    def do_POST(self) -> None:  # noqa: N802 - http.server API
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length)
        self._send(
            {
                "ok": True,
                "echo": json.loads(body.decode("utf-8")),
                "auth": self.headers.get("Authorization", ""),
            }
        )

    def log_message(self, *args: object) -> None:
        pass


@pytest.fixture(scope="module")
def http_server() -> str:
    server = ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
    server.daemon_threads = True
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_address[1]}/"
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=5)


@pytest.fixture(scope="module")
def ws_server() -> str:
    pytest.importorskip("websockets")
    from websockets.asyncio.server import serve

    loop = asyncio.new_event_loop()
    ready = threading.Event()
    holder: dict[str, object] = {}

    async def handler(ws: object) -> None:
        async for message in ws:  # type: ignore[attr-defined]
            if isinstance(message, bytes):
                await ws.send(b"echo:" + message)  # type: ignore[attr-defined]
            else:
                await ws.send("echo:" + message)  # type: ignore[attr-defined]

    def run() -> None:
        asyncio.set_event_loop(loop)

        async def main() -> None:
            stop = asyncio.Event()
            holder["stop"] = stop
            async with serve(handler, "127.0.0.1", 0) as server:
                holder["port"] = server.sockets[0].getsockname()[1]
                ready.set()
                await stop.wait()

        loop.run_until_complete(main())

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    assert ready.wait(5), "websocket server did not start"
    try:
        yield f"ws://127.0.0.1:{holder['port']}/"
    finally:
        stop = holder.get("stop")
        if stop is not None:
            loop.call_soon_threadsafe(stop.set)  # type: ignore[attr-defined]
        thread.join(timeout=5)
        loop.close()


@pytest.fixture(scope="module")
def wss_server(tmp_path_factory: pytest.TempPathFactory) -> str:
    if os.name != "nt":
        pytest.skip("native wss:// currently uses the WinHTTP WebSocket transport")
    pytest.importorskip("websockets")
    from websockets.asyncio.server import serve

    cert_dir = tmp_path_factory.mktemp("wss-cert")
    cert = cert_dir / "cert.pem"
    key = cert_dir / "key.pem"
    generated = subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "rsa:2048",
            "-keyout",
            str(key),
            "-out",
            str(cert),
            "-days",
            "1",
            "-nodes",
            "-subj",
            "/CN=localhost",
            "-addext",
            "subjectAltName=DNS:localhost,IP:127.0.0.1",
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    if generated.returncode != 0:
        pytest.skip("openssl is required for the local wss test")

    loop = asyncio.new_event_loop()
    ready = threading.Event()
    holder: dict[str, object] = {}

    async def handler(ws: object) -> None:
        async for message in ws:  # type: ignore[attr-defined]
            if isinstance(message, bytes):
                await ws.send(b"echo:" + message)  # type: ignore[attr-defined]
            else:
                await ws.send("echo:" + message)  # type: ignore[attr-defined]

    def run() -> None:
        asyncio.set_event_loop(loop)

        async def main() -> None:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(str(cert), str(key))
            stop = asyncio.Event()
            holder["stop"] = stop
            async with serve(handler, "127.0.0.1", 0, ssl=context) as server:
                holder["port"] = server.sockets[0].getsockname()[1]
                ready.set()
                await stop.wait()

        loop.run_until_complete(main())

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    assert ready.wait(5), "wss server did not start"
    try:
        yield f"wss://127.0.0.1:{holder['port']}/"
    finally:
        stop = holder.get("stop")
        if stop is not None:
            loop.call_soon_threadsafe(stop.set)  # type: ignore[attr-defined]
        thread.join(timeout=5)
        loop.close()


def _write_script(source: str, cwd: Path) -> Path:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    return script


def _run_native(
    binary: Path,
    source: str,
    cwd: Path,
    *args: str,
    extra_env: dict[str, str] | None = None,
) -> subprocess.CompletedProcess[str]:
    script = _write_script(source, cwd)
    env = os.environ.copy()
    env.pop("MELLOW_ALLOW_NET", None)
    env.pop("MELLOW_NET_HTTP_ALLOW", None)
    if extra_env:
        env.update(extra_env)
    return subprocess.run(
        [str(binary), "run", str(script), *args],
        capture_output=True,
        text=True,
        cwd=cwd,
        env=env,
        check=False,
    )


def _native_stdout(
    binary: Path,
    source: str,
    cwd: Path,
    *args: str,
    extra_env: dict[str, str] | None = None,
) -> str:
    result = _run_native(binary, source, cwd, *args, extra_env=extra_env)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


def _run_python(
    source: str,
    cwd: Path,
    *,
    allow_net: bool = True,
    net_http_allow: str | None = None,
    net_ws_allow: str | None = None,
    net_max_bytes: int | None = None,
) -> str:
    program = Compiler().compile(
        textwrap.dedent(source).lstrip("\n"), filename="<native-net>"
    )
    vm = MellowVM()
    output = io.StringIO()
    previous = os.getcwd()
    os.chdir(cwd)
    try:
        with contextlib.redirect_stdout(output):
            vm.run(
                program,
                config=RunConfig(
                    engine="py",
                    allow_net=allow_net,
                    net_http_allow=net_http_allow,
                    net_ws_allow=net_ws_allow,
                    net_max_bytes=net_max_bytes,
                ),
            )
    finally:
        os.chdir(previous)
    return output.getvalue()


def _python_error(source: str, cwd: Path, **config: object) -> str:
    with pytest.raises(Exception) as excinfo:
        _run_python(source, cwd, **config)
    return str(excinfo.value)


def test_http_get_matches_python(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    source = f"""
        let r = net_http_get("{http_server}hello", "tok123")
        print(get json.encode(r))
    """
    native = _native_stdout(
        native_binary, source, tmp_path, "--allow-net", f"--net-http-allow={http_server}"
    )
    python = _run_python(source, tmp_path, net_http_allow=http_server)
    assert native == python
    assert "Bearer tok123" in native


def test_http_post_matches_python(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    source = f"""
        let p = net_http_post("{http_server}echo", {{"a": 1, "b": "x"}}, "tok456")
        print(get json.encode(p))
    """
    native = _native_stdout(
        native_binary, source, tmp_path, "--allow-net", f"--net-http-allow={http_server}"
    )
    python = _run_python(source, tmp_path, net_http_allow=http_server)
    assert native == python
    assert "Bearer tok456" in native


def test_http_sandbox_denied_by_default(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    source = f'net_http_get("{http_server}hello")\n'
    result = _run_native(native_binary, source, tmp_path)
    assert result.returncode != 0
    assert "SANDBOX: net is disabled" in result.stderr

    message = _python_error(source, tmp_path, allow_net=False)
    assert "SANDBOX" in message and "net is disabled" in message


def test_http_allowlist_is_enforced(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    source = f'net_http_get("{http_server}hello")\n'
    result = _run_native(
        native_binary,
        source,
        tmp_path,
        "--allow-net",
        "--net-http-allow=https://example.com/",
    )
    assert result.returncode != 0
    assert "url not allowlisted" in result.stderr

    message = _python_error(source, tmp_path, net_http_allow="https://example.com/")
    assert "url not allowlisted" in message


def test_http_status_and_byte_quota(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    missing = f'net_http_get("{http_server}missing")\n'
    result = _run_native(
        native_binary, missing, tmp_path, "--allow-net", f"--net-http-allow={http_server}"
    )
    assert result.returncode != 0
    assert "NET_HTTP_STATUS: 404" in result.stderr

    big = f'net_http_get("{http_server}big")\n'
    result = _run_native(
        native_binary,
        big,
        tmp_path,
        "--allow-net",
        f"--net-http-allow={http_server}",
        "--net-max-bytes=100",
    )
    assert result.returncode != 0
    assert "NET_QUOTA_BYTES: response too large" in result.stderr


def test_http_env_configuration(
    native_binary: Path, tmp_path: Path, http_server: str
) -> None:
    source = f"""
        let r = net_http_get("{http_server}hello")
        print(get json.encode(r))
    """
    native = _native_stdout(
        native_binary,
        source,
        tmp_path,
        extra_env={"MELLOW_ALLOW_NET": "1", "MELLOW_NET_HTTP_ALLOW": http_server},
    )
    assert '"ok": true' in native


def test_ws_echo_matches_python(
    native_binary: Path, tmp_path: Path, ws_server: str
) -> None:
    source = f"""
        let cid = net_ws_connect("{ws_server}")
        print(get json.encode(net_ws_send(cid, "hello")))
        print(get json.encode(net_ws_recv(cid, 2.0)))
        print(get json.encode(net_ws_close(cid)))
    """
    native = _native_stdout(
        native_binary, source, tmp_path, "--allow-net", f"--net-ws-allow={ws_server}"
    )
    python = _run_python(source, tmp_path, net_ws_allow=ws_server)
    assert native == python
    assert "echo:hello" in native


def test_ws_json_payload_matches_python(
    native_binary: Path, tmp_path: Path, ws_server: str
) -> None:
    source = f"""
        let cid = net_ws_connect("{ws_server}")
        print(get json.encode(net_ws_send(cid, {{"a": 1, "b": "x"}})))
        print(get json.encode(net_ws_recv(cid, 2.0)))
        print(get json.encode(net_ws_close(cid)))
    """
    native = _native_stdout(
        native_binary, source, tmp_path, "--allow-net", f"--net-ws-allow={ws_server}"
    )
    python = _run_python(source, tmp_path, net_ws_allow=ws_server)
    assert native == python
    assert json.loads(native.splitlines()[1]) == 'echo:{"a":1,"b":"x"}'


def test_ws_state_and_close(
    native_binary: Path, tmp_path: Path, ws_server: str
) -> None:
    source = f"""
        let cid = net_ws_connect("{ws_server}")
        let s = net_ws_state(cid)
        print(get json.encode(s["ok"]))
        print(get json.encode(s["connected"]))
        print(get json.encode(net_ws_close(cid)))
        let after = net_ws_state(cid)
        print(get json.encode(after["ok"]))
        print(get json.encode(after["connected"]))
    """
    assert _native_stdout(
        native_binary, source, tmp_path, "--allow-net", f"--net-ws-allow={ws_server}"
    ) == "true\ntrue\ntrue\ntrue\nfalse\n"


def test_ws_sandbox_is_denied_by_default(
    native_binary: Path, tmp_path: Path, ws_server: str
) -> None:
    source = f'net_ws_connect("{ws_server}")\n'
    result = _run_native(native_binary, source, tmp_path)
    assert result.returncode != 0
    assert "SANDBOX: net is disabled" in result.stderr

    message = _python_error(source, tmp_path, allow_net=False)
    assert "SANDBOX" in message and "net is disabled" in message


def test_wss_echo_with_loopback_insecure(
    native_binary: Path, tmp_path: Path, wss_server: str
) -> None:
    source = f"""
        let cid = net_ws_connect("{wss_server}")
        print(get json.encode(net_ws_send(cid, "secure")))
        print(get json.encode(net_ws_recv(cid, 3.0)))
        print(get json.encode(net_ws_close(cid)))
    """
    result = _run_native(
        native_binary,
        source,
        tmp_path,
        "--allow-net",
        f"--net-ws-allow={wss_server}",
        extra_env={"MELLOW_WS_INSECURE": "1"},
    )
    assert result.returncode == 0, result.stderr
    assert json.loads(result.stdout.splitlines()[1]) == "echo:secure"


def test_wss_rejects_untrusted_certificate(
    native_binary: Path, tmp_path: Path, wss_server: str
) -> None:
    source = f'net_ws_connect("{wss_server}")\n'
    result = _run_native(
        native_binary,
        source,
        tmp_path,
        "--allow-net",
        f"--net-ws-allow={wss_server}",
    )
    assert result.returncode != 0
    assert "NET_WS_HANDSHAKE" in result.stderr or "NET_WS_TLS" in result.stderr
