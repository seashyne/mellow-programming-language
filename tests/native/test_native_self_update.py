from __future__ import annotations

import hashlib
import http.server
import io
import os
import shutil
import stat
import subprocess
import sys
import tarfile
import threading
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


def _make_release_tarball(version: str, target: str, bin_bytes: bytes) -> tuple[bytes, str]:
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as tf:
        info = tarfile.TarInfo(name=f"mellow-{version}-{target}/bin/mellow")
        info.size = len(bin_bytes)
        info.mode = 0o755
        tf.addfile(info, io.BytesIO(bin_bytes))
    raw = buf.getvalue()
    return raw, hashlib.sha256(raw).hexdigest()


class _MockReleaseServer:
    def __init__(self, routes: dict[str, bytes]) -> None:
        self.routes = routes
        routes_ref = self.routes

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self) -> None:
                data = routes_ref.get(self.path)
                if data is None:
                    self.send_response(404)
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def log_message(self, fmt: str, *args: object) -> None:
                pass

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.server.server_address[1]
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)

    def __enter__(self) -> str:
        self.thread.start()
        return f"http://127.0.0.1:{self.port}"

    def __exit__(self, *args: object) -> None:
        self.server.shutdown()
        self.server.server_close()


def test_update_help() -> None:
    res = subprocess.run([MELLOW, "update", "--help"], capture_output=True, text=True, check=True)
    assert "Mellow Self-Updater" in res.stdout
    assert "--check" in res.stdout
    assert "--rollback" in res.stdout


@pytest.mark.skipif(sys.platform != "linux", reason="Linux ELF self-replace test")
def test_self_update_check_verify_install_and_rollback(tmp_path: Path) -> None:
    # Stage an isolated copy of the real mellow binary so we can safely self-replace it.
    live_dir = tmp_path / "bin"
    live_dir.mkdir()
    live_bin = live_dir / "mellow"
    shutil.copy2(MELLOW, live_bin)
    live_bin.chmod(live_bin.stat().st_mode | stat.S_IXUSR)

    fake_new_bin = b"#!/bin/sh\necho 'Mellow Programming Language 9.9.9 (Updated)'\n"
    tar_bytes, good_sha = _make_release_tarball("9.9.9", "linux-x64", fake_new_bin)
    asset = "mellow-9.9.9-linux-x64.tar.gz"
    sums_asset = "mellow-9.9.9-linux-x64.SHA256SUMS"

    routes: dict[str, bytes] = {
        "/releases/latest": b'{"tag_name": "v9.9.9"}',
        f"/releases/download/v9.9.9/{asset}": tar_bytes,
        f"/releases/download/v9.9.9/{sums_asset}": f"{good_sha}  {asset}\n".encode(),
    }

    with _MockReleaseServer(routes) as base_url:
        # 1. --check reports update available without modifying binary
        chk = subprocess.run(
            [str(live_bin), "update", "--check", "--url", base_url],
            capture_output=True,
            text=True,
            check=True,
        )
        assert "Update available" in chk.stdout
        assert "v9.9.9" in chk.stdout

        # 2. Tampered SHA-256 is rejected and leaves original binary intact
        routes[f"/releases/download/v9.9.9/{sums_asset}"] = f"{'0' * 64}  {asset}\n".encode()
        bad = subprocess.run(
            [str(live_bin), "update", "--url", base_url],
            capture_output=True,
            text=True,
        )
        assert bad.returncode != 0
        assert "SHA-256 mismatch" in bad.stderr

        # 3. Restore valid checksum and perform live self-update
        routes[f"/releases/download/v9.9.9/{sums_asset}"] = f"{good_sha}  {asset}\n".encode()
        upd = subprocess.run(
            [str(live_bin), "update", "--url", base_url],
            capture_output=True,
            text=True,
            check=True,
        )
        assert "Verified SHA-256" in upd.stdout
        assert "Updated Mellow" in upd.stdout
        assert (live_dir / "mellow.bak").exists()

        # Verify updated binary is live
        ver = subprocess.run([str(live_bin), "--version"], capture_output=True, text=True, check=True)
        assert "9.9.9 (Updated)" in ver.stdout

        # 4. Rollback using backup restores original real binary
        orig_ver = subprocess.run([str(live_dir / "mellow.bak"), "--version"], capture_output=True, text=True, check=True)
        assert "3.11.0" in orig_ver.stdout
        # Test --rollback directly from the real mellow binary pointed at a fresh copy
        live_bin2 = live_dir / "mellow2"
        shutil.copy2(MELLOW, live_bin2)
        live_bin2.chmod(0o755)
        shutil.copy2(live_bin, live_dir / "mellow2.bak")
        rb = subprocess.run([str(live_bin2), "update", "--rollback"], capture_output=True, text=True, check=True)
        assert "Rolled back" in rb.stdout
        ver2 = subprocess.run([str(live_bin2), "--version"], capture_output=True, text=True, check=True)
        assert "9.9.9 (Updated)" in ver2.stdout

        # 5. --check when already up to date
        routes["/releases/latest"] = b'{"tag_name": "v3.11.0"}'
        same = subprocess.run(
            [MELLOW, "update", "--check", "--url", base_url],
            capture_output=True,
            text=True,
            check=True,
        )
        assert "already up to date" in same.stdout
