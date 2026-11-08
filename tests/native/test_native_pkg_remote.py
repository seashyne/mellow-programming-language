"""Standalone C parity for the remote registry client.

The native package client talks HTTP/1.1 to the same registry server the
Python CLI uses. These cases serve a real registry on localhost and assert the
C CLI reports the package rows the server published, downloads and unpacks
.mpkg archives with its own inflate code, refuses archives the Python reader
would refuse, publishes archives the Python installer accepts, and keeps
registry identity - login, whoami, the default registry, logout - in the same
config file the Python client writes, with no Python involved in the client
itself.
"""

from __future__ import annotations

import hashlib
import io
import json
import os
import subprocess
import sys
import threading
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

from mellowlang.registry.server_groups.handler import Handler
from mellowlang.registry.server_groups.store import RegistryStore


def _run(
    binary: Path, cwd: Path, env: dict[str, str], *args: str
) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(binary), *args], capture_output=True, text=True, cwd=cwd, env=env, check=False
    )


def _env(tmp_path: Path, registry: str | None = None) -> dict[str, str]:
    env = os.environ.copy()
    for key in ("MELLOW_REGISTRY_URL", "MELLOW_PUBLISH_TOKEN", "MELLOW_REGISTRY_TOKEN"):
        env.pop(key, None)
    env["MELLOW_CONFIG_DIR"] = str(tmp_path / "config")
    env["MELLOW_HTTP_TIMEOUT"] = "5"
    if registry:
        env["MELLOW_REGISTRY_URL"] = registry
    return env


def _mpkg(entries: dict[str, str]) -> bytes:
    """Build the DEFLATE zip a registry serves for a published package."""
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, text in entries.items():
            archive.writestr(name, text)
    return buffer.getvalue()


def _package_entries(name: str, version: str, deps: dict[str, str] | None = None) -> dict[str, str]:
    lines = [f'name = "{name}"', f'version = "{version}"', 'entry = "src/main.mellow"',
             'authors = ["Remote Author"]']
    if deps:
        lines.append("[dependencies]")
        lines.extend(f'{dep} = "{spec}"' for dep, spec in deps.items())
    return {
        "mellow.toml": "\n".join(lines) + "\n",
        "mellow.pkg.json": json.dumps({"name": name, "version": version}),
        "src/main.mellow": f'print("{name} {version}")\n',
    }


def _serve(store: RegistryStore):
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    httpd.store = store  # type: ignore[attr-defined]
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{httpd.server_address[1]}"
    finally:
        httpd.shutdown()
        httpd.server_close()
        thread.join(timeout=5)


def _publish(store: RegistryStore, name: str, version: str, archive: bytes) -> None:
    token = next(iter(store.load_tokens()))
    manifest = {
        "name": name,
        "version": version,
        "entry": "src/main.mellow",
        "description": f"{name} published as an mpkg archive",
        "authors": ["Remote Author"],
        "license": "MIT",
    }
    published = store.publish(token, manifest, archive, None, f"{name}-{version}.mpkg")
    assert published["ok"], published


def _token_of(store: RegistryStore) -> str:
    """The bootstrap token the store ships with; it holds the publish scope."""
    return next(iter(store.load_tokens()))


def _archive_store(tmp_path: Path) -> RegistryStore:
    """A registry whose packages are real .mpkg archives, as publish writes them."""
    store = RegistryStore(tmp_path / "archive-registry")
    _publish(store, "remote-demo", "1.2.3", _mpkg(_package_entries("remote-demo", "1.2.3")))
    _publish(store, "remote-demo", "1.3.0", _mpkg(_package_entries("remote-demo", "1.3.0")))
    _publish(store, "child-pkg", "0.5.0", _mpkg(_package_entries("child-pkg", "0.5.0")))
    _publish(
        store,
        "parent-pkg",
        "0.2.0",
        _mpkg(_package_entries("parent-pkg", "0.2.0", {"child-pkg": "^0.5.0"})),
    )
    return store


@pytest.fixture()
def archive_registry(tmp_path: Path):
    store = _archive_store(tmp_path)
    for url in _serve(store):
        yield url, store


@pytest.fixture()
def registry_url(tmp_path: Path) -> str:
    store = RegistryStore(tmp_path / "registry-data")
    token = next(iter(store.load_tokens()))
    manifest = {
        "name": "remote-demo",
        "version": "1.2.3",
        "entry": "src/main.mellow",
        "description": "Remote demo package",
        "authors": ["Remote Author"],
        "license": "MIT",
    }
    published = store.publish(token, manifest, b"PK\x03\x04remote-demo", None, "remote-demo-1.2.3.mpkg")
    assert published["ok"], published
    manifest["version"] = "1.3.0"
    published = store.publish(token, manifest, b"PK\x03\x04remote-demo-next", None, "remote-demo-1.3.0.mpkg")
    assert published["ok"], published

    yield from _serve(store)


def test_remote_search_reads_registry_rows(native_binary: Path, tmp_path: Path, registry_url: str) -> None:
    work = tmp_path / "work"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path), "pkg", "search", "remote", "--registry", registry_url)
    assert result.returncode == 0, result.stderr
    assert "Found 1 package(s) for 'remote'" in result.stdout
    assert f"Registry: {registry_url}" in result.stdout
    assert "- remote-demo  latest=1.3.0  creator=Remote Author" in result.stdout
    assert "versions=1.2.3,1.3.0" in result.stdout
    assert "Remote demo package" in result.stdout


def test_remote_info_merges_latest_and_requested_version(
    native_binary: Path, tmp_path: Path, registry_url: str
) -> None:
    work = tmp_path / "work"
    work.mkdir()
    env = _env(tmp_path, registry=registry_url)
    latest = _run(native_binary, work, env, "pkg", "info", "remote-demo")
    assert latest.returncode == 0, latest.stderr
    assert "name       : remote-demo" in latest.stdout
    assert "latest     : 1.3.0" in latest.stdout
    assert "versions   : 1.2.3, 1.3.0" in latest.stdout
    assert "creator    : Remote Author" in latest.stdout
    assert f"registry   : {registry_url}" in latest.stdout

    pinned = _run(native_binary, work, env, "pkg", "info", "remote-demo@1.2.3")
    assert pinned.returncode == 0, pinned.stderr
    assert "latest     : 1.2.3" in pinned.stdout


def test_local_registry_wins_before_the_remote_lookup(native_binary: Path, tmp_path: Path) -> None:
    work = tmp_path / "work"
    (work / "localpkg" / "src").mkdir(parents=True)
    (work / "localpkg" / "mellow.toml").write_text(
        'name = "localpkg"\nversion = "0.1.0"\nauthors = ["Local Author"]\n', encoding="utf-8"
    )
    (work / "localpkg" / "src" / "main.mellow").write_text('print("local")\n', encoding="utf-8")
    env = _env(tmp_path)
    published = _run(native_binary, work, env, "pkg", "publish", "localpkg")
    assert published.returncode == 0, published.stderr

    unreachable = "http://127.0.0.1:1"
    info = _run(native_binary, work, env, "pkg", "info", "localpkg", "--registry", unreachable)
    assert info.returncode == 0, info.stderr
    assert "name       : localpkg" in info.stdout
    assert "creator    : Local Author" in info.stdout


def test_unreachable_registry_reports_an_error(native_binary: Path, tmp_path: Path) -> None:
    work = tmp_path / "work"
    work.mkdir()
    env = _env(tmp_path, registry="http://127.0.0.1:1")
    env["MELLOW_HTTP_TIMEOUT"] = "1"
    result = _run(native_binary, work, env, "pkg", "search", "anything")
    assert result.returncode != 0
    assert result.stderr.strip()


class _RedirectingHandler(BaseHTTPRequestHandler):
    """Redirect search to a chunked JSON body behind a decoy header."""

    protocol_version = "HTTP/1.1"
    body: bytes = b"{}"

    def log_message(self, *args: object) -> None:
        return

    def _send(self, status: int, extra: dict[str, str], body: bytes, chunked: bool) -> None:
        self.send_response(status)
        for key, value in extra.items():
            self.send_header(key, value)
        if chunked:
            self.send_header("Transfer-Encoding", "chunked")
        else:
            self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        if chunked:
            for start in range(0, len(body), 7):
                piece = body[start : start + 7]
                self.wfile.write(b"%x\r\n%s\r\n" % (len(piece), piece))
            self.wfile.write(b"0\r\n\r\n")
        else:
            self.wfile.write(body)
        self.close_connection = True

    def do_GET(self) -> None:  # noqa: N802
        if self.path.startswith("/api/v1/packages/search"):
            self._send(
                302,
                {"Content-Location": "/decoy", "Location": f"http://127.0.0.1:{self.server.server_address[1]}/real"},
                b"redirecting",
                chunked=False,
            )
            return
        if self.path == "/real":
            self._send(200, {"Content-Type": "application/json"}, self.body, chunked=True)
            return
        self._send(404, {"Content-Type": "text/plain"}, b"not found", chunked=False)


@pytest.fixture()
def redirecting_registry_url(tmp_path: Path) -> str:
    item = {
        "name": "redirect-demo",
        "latest": "9.9.9",
        "creator": "Redirect Author",
        "description": "Reached through a redirect",
        "versions": ["9.9.8", "9.9.9"],
    }
    _RedirectingHandler.body = json.dumps({"ok": True, "items": [item]}).encode("utf-8")
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), _RedirectingHandler)
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{httpd.server_address[1]}"
    finally:
        httpd.shutdown()
        httpd.server_close()
        thread.join(timeout=5)


def test_redirect_and_chunked_response_are_parsed(
    native_binary: Path, tmp_path: Path, redirecting_registry_url: str
) -> None:
    work = tmp_path / "work"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path), "pkg", "search", "redirect",
                  "--registry", redirecting_registry_url)
    assert result.returncode == 0, result.stderr
    assert "Found 1 package(s) for 'redirect'" in result.stdout
    assert "- redirect-demo  latest=9.9.9  creator=Redirect Author" in result.stdout
    assert "versions=9.9.8,9.9.9" in result.stdout
    assert "Reached through a redirect" in result.stdout


def _installed_current(work: Path, name: str) -> Path:
    return work / "mellow_packages" / "installed" / name / "current"


def test_install_unpacks_the_remote_archive_and_locks_its_digest(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "install", "remote-demo", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert "package installed: remote-demo@1.3.0" in result.stdout
    assert "entry   : src/main.mellow" in result.stdout
    assert "creator : Remote Author" in result.stdout

    current = _installed_current(work, "remote-demo")
    package = current / "package"
    assert (package / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("remote-demo 1.3.0")\n'
    assert (package / "mellow.pkg.json").read_text(encoding="utf-8") == json.dumps(
        {"name": "remote-demo", "version": "1.3.0"}
    )
    assert 'version = "1.3.0"' in (package / "mellow.toml").read_text(encoding="utf-8")

    served = (store.packages_dir / "remote-demo" / "1.3.0" / "remote-demo-1.3.0.mpkg").read_bytes()
    assert (current / "package.mpkg").read_bytes() == served
    manifest = json.loads((current / "manifest.json").read_text(encoding="utf-8"))
    assert (manifest["name"], manifest["version"]) == ("remote-demo", "1.3.0")
    assert manifest["entry"] == "src/main.mellow"

    cached = tmp_path / "config" / "cache" / "packages" / "remote-demo" / "1.3.0.mpkg"
    assert cached.read_bytes() == served

    lock = json.loads((work / "mellow.lock").read_text(encoding="utf-8"))
    assert lock["registry"] == registry
    assert lock["packages"]["remote-demo"]["sha256"] == hashlib.sha256(served).hexdigest()


def test_install_honours_a_pinned_remote_version_and_reuses_the_cache(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    env = _env(tmp_path, registry=registry)
    result = _run(native_binary, work, env, "pkg", "install", "remote-demo@1.2.3",
                  "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert "package installed: remote-demo@1.2.3" in result.stdout

    package = _installed_current(work, "remote-demo") / "package"
    assert (package / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("remote-demo 1.2.3")\n'

    served = (store.packages_dir / "remote-demo" / "1.2.3" / "remote-demo-1.2.3.mpkg").read_bytes()
    cached = tmp_path / "config" / "cache" / "packages" / "remote-demo" / "1.2.3.mpkg"
    assert cached.read_bytes() == served
    # A second install reads the cache: the archive never leaves its file again.
    (store.packages_dir / "remote-demo" / "1.2.3" / "remote-demo-1.2.3.mpkg").unlink()
    again = _run(native_binary, work, env, "pkg", "install", "remote-demo@1.2.3",
                 "--project-dir", str(work))
    assert again.returncode == 0, again.stderr
    assert "package installed: remote-demo@1.2.3" in again.stdout


def test_add_resolves_a_dependency_that_only_exists_remotely(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "proj"
    (work / "src").mkdir(parents=True)
    (work / "mellow.toml").write_text(
        'name = "consumer"\nversion = "0.1.0"\nentry = "src/main.mellow"\n', encoding="utf-8"
    )
    (work / "src" / "main.mellow").write_text('print("consumer")\n', encoding="utf-8")

    result = _run(native_binary, work, _env(tmp_path), "pkg", "add", "remote-demo",
                  "--project-dir", str(work), "--registry", registry)
    assert result.returncode == 0, result.stderr
    assert "dependency added: remote-demo (^1.3.0)" in result.stdout
    assert 'remote-demo = "^1.3.0"' in (work / "mellow.toml").read_text(encoding="utf-8")

    served = (store.packages_dir / "remote-demo" / "1.3.0" / "remote-demo-1.3.0.mpkg").read_bytes()
    lock = json.loads((work / "mellow.lock").read_text(encoding="utf-8"))
    assert lock["registry"] == registry
    assert lock["packages"]["remote-demo"]["sha256"] == hashlib.sha256(served).hexdigest()
    assert (
        _installed_current(work, "remote-demo") / "package" / "src" / "main.mellow"
    ).read_text(encoding="utf-8") == 'print("remote-demo 1.3.0")\n'


def test_install_pulls_a_remote_dependency(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, _store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "install", "parent-pkg", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert "package installed: parent-pkg@0.2.0" in result.stdout
    assert (
        _installed_current(work, "child-pkg") / "package" / "src" / "main.mellow"
    ).read_text(encoding="utf-8") == 'print("child-pkg 0.5.0")\n'

    listed = _run(native_binary, work, _env(tmp_path, registry=registry), "pkg", "list")
    assert listed.returncode == 0, listed.stderr
    assert [line.split(" by ")[0] for line in listed.stdout.strip().splitlines()] == [
        "- child-pkg@0.5.0",
        "- parent-pkg@0.2.0",
    ]


def test_install_refuses_an_archive_that_escapes_its_folder(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    entries = _package_entries("escape-pkg", "0.1.0")
    entries["../outside.txt"] = "should never reach disk\n"
    _publish(store, "escape-pkg", "0.1.0", _mpkg(entries))

    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path),
                  "pkg", "install", "escape-pkg", "--project-dir", str(work), "--registry", registry)
    assert result.returncode != 0
    assert "unsafe archive entry: ../outside.txt" in result.stderr
    assert not (work / "outside.txt").exists()
    assert not (work / "mellow_packages" / "installed" / "escape-pkg").exists()


def test_install_reports_a_digest_the_registry_cannot_back(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    path = store.packages_dir / "remote-demo" / "1.3.0" / "remote-demo-1.3.0.mpkg"
    path.write_bytes(path.read_bytes() + b"tampered")

    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "install", "remote-demo", "--project-dir", str(work))
    assert result.returncode != 0
    assert "package checksum mismatch" in result.stderr
    assert not _installed_current(work, "remote-demo").exists()


def _config(tmp_path: Path) -> dict:
    return json.loads((tmp_path / "config" / "config.json").read_text(encoding="utf-8"))


def test_login_stores_the_token_whoami_then_reads(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "work"
    work.mkdir()

    missing = _run(native_binary, work, _env(tmp_path), "pkg", "whoami", "--registry", registry)
    assert missing.returncode == 2
    assert missing.stdout == f"error: not logged in for registry {registry}\n"

    logged_in = _run(native_binary, work, _env(tmp_path),
                     "pkg", "login", "--username", "admin", "--password", "admin",
                     "--registry", registry)
    assert logged_in.returncode == 0, logged_in.stdout
    assert logged_in.stdout == f"[OK] logged in as admin -> {registry}\n"
    saved = _config(tmp_path)
    token = saved["auth"][registry]
    assert token in store.load_tokens()

    # The token now comes from the config file alone - no --registry, no env.
    again = _run(native_binary, work, _env(tmp_path, registry=registry), "pkg", "whoami")
    assert again.returncode == 0, again.stdout
    assert again.stdout == "username: admin\nscopes  : publish, read\n"


def test_login_with_a_token_probes_the_registry_before_saving(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "work"
    work.mkdir()
    env = _env(tmp_path)

    bad = _run(native_binary, work, env, "pkg", "login", "--token", "no-such-token",
               "--registry", registry)
    assert bad.returncode == 2
    assert bad.stdout.startswith("error: invalid token")
    assert "hint: Verify the token exists in the registry" in bad.stdout
    assert not (tmp_path / "config" / "config.json").exists()

    token = next(iter(store.load_tokens()))
    good = _run(native_binary, work, env, "pkg", "login", "--token", token,
                "--registry", registry)
    assert good.returncode == 0, good.stdout
    assert good.stdout == f"[OK] logged in as admin -> {registry}\n"
    assert _config(tmp_path)["auth"][registry] == token


def test_registry_and_logout_rewrite_the_config_the_client_reads(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    env = _env(tmp_path)

    # The trailing slash is stripped, and nothing else in the file is lost.
    configured = _run(native_binary, work, env, "pkg", "registry", f"{registry}/")
    assert configured.returncode == 0, configured.stdout
    assert configured.stdout == f"[OK] default registry: {registry}\n"
    assert _config(tmp_path)["registry"] == registry

    # That is now the registry the install path resolves against, with no flag.
    installed = _run(native_binary, work, _env(tmp_path),
                     "pkg", "install", "remote-demo", "--project-dir", str(work))
    assert installed.returncode == 0, installed.stderr
    assert "package installed: remote-demo@1.3.0" in installed.stdout

    token = next(iter(store.load_tokens()))
    logged_in = _run(native_binary, work, env, "pkg", "login", "--token", token)
    assert logged_in.returncode == 0, logged_in.stdout
    assert logged_in.stdout == f"[OK] logged in as admin -> {registry}\n"
    assert _config(tmp_path)["auth"][registry] == token

    out = _run(native_binary, work, env, "pkg", "logout")
    assert out.returncode == 0, out.stdout
    assert out.stdout == f"[OK] logged out from {registry}\n"
    assert _config(tmp_path)["auth"] == {}

    after = _run(native_binary, work, env, "pkg", "whoami")
    assert after.returncode == 2
    assert after.stdout == f"error: not logged in for registry {registry}\n"


def test_config_writes_preserve_keys_the_client_does_not_use(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "work"
    work.mkdir()
    env = _env(tmp_path)
    config = tmp_path / "config"
    config.mkdir()
    (config / "config.json").write_text(
        json.dumps(
            {
                "registry": registry,
                "auth": {},
                "default_scope": "public",
                "trusted_authors": ["Remote Author"],
                "publish": {"scope": "public", "signing_key": "keys/dev.pem"},
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )

    token = next(iter(store.load_tokens()))
    logged_in = _run(native_binary, work, env, "pkg", "login", "--token", token)
    assert logged_in.returncode == 0, logged_in.stdout
    saved = _config(tmp_path)
    assert saved["trusted_authors"] == ["Remote Author"]
    assert saved["publish"] == {"scope": "public", "signing_key": "keys/dev.pem"}
    assert saved["auth"] == {registry: token}

    out = _run(native_binary, work, env, "pkg", "logout")
    assert out.returncode == 0, out.stdout
    saved = _config(tmp_path)
    assert saved["auth"] == {}
    assert saved["trusted_authors"] == ["Remote Author"]
    assert saved["publish"]["signing_key"] == "keys/dev.pem"


def _source_package(directory: Path, name: str, version: str) -> Path:
    """A publishable tree: manifest, entry, the documents, and a lock to drop.

    Every file is written as bytes so the tree holds LF endings on any host -
    the archive carries them verbatim, the same way Python's zipfile does.
    """
    def write(relative: str, text: str) -> None:
        target = directory / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(text.encode("utf-8"))

    write(
        "mellow.toml",
        "\n".join(
            [
                f'name = "{name}"',
                f'version = "{version}"',
                'entry = "src/main.mellow"',
                'authors = ["Publish Author"]',
                'description = "Published straight from the C client"',
                'license = "MIT"',
            ]
        )
        + "\n",
    )
    write("mellow.pkg.json", json.dumps({"name": name, "version": version}))
    write("src/main.mellow", f'print("{name} {version}")\n')
    write("README.md", f"# {name}\n\nwritten by the C client\n")
    write("CHANGELOG.md", f"{version} - first native publish\n")
    write("mellow.lock", '{"packages": {}}\n')
    return directory


def _stored(store: RegistryStore, name: str, version: str) -> Path:
    return store.packages_dir / name / version / "package.mpkg"


def test_publish_uploads_an_archive_the_registry_stores_verbatim(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "publish-demo", "publish-demo", "0.4.0")
    env = _env(tmp_path)

    # The token comes from the config file, so login and publish compose.
    logged_in = _run(native_binary, src, env, "pkg", "login", "--token", _token_of(store),
                     "--registry", registry)
    assert logged_in.returncode == 0, logged_in.stdout

    result = _run(native_binary, tmp_path, env, "pkg", "publish", str(src),
                  "--online", "--registry", registry)
    assert result.returncode == 0, result.stderr
    assert "package published: publish-demo@0.4.0" in result.stdout
    assert "creator : Publish Author" in result.stdout
    assert result.stdout.strip().endswith(registry)

    served = _stored(store, "publish-demo", "0.4.0").read_bytes()
    with zipfile.ZipFile(io.BytesIO(served)) as archive:
        assert archive.testzip() is None
        names = set(archive.namelist())
        with archive.open("src/main.mellow") as handle:
            assert handle.read() == b'print("publish-demo 0.4.0")\n'
    assert {"mellow.toml", "mellow.pkg.json", "src/main.mellow", "README.md"} <= names
    assert "mellow.lock" not in names

    # The digest the C client computed is the one the registry kept.
    meta = json.loads((_stored(store, "publish-demo", "0.4.0").parent / "meta.json").read_text("utf-8"))
    assert meta["sha256"] == hashlib.sha256(served).hexdigest()
    assert meta["filename"] == "package.mpkg"


def test_the_python_client_installs_what_the_native_client_published(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "interop-demo", "interop-demo", "1.0.0")
    env = _env(tmp_path)
    published = _run(native_binary, tmp_path, env, "pkg", "publish", str(src), "--online",
                     "--registry", registry, "--token", _token_of(store))
    assert published.returncode == 0, published.stderr

    native_work = tmp_path / "native-proj"
    native_work.mkdir()
    installed = _run(native_binary, native_work, _env(tmp_path, registry=registry),
                     "pkg", "install", "interop-demo", "--project-dir", str(native_work))
    assert installed.returncode == 0, installed.stderr
    assert "package installed: interop-demo@1.0.0" in installed.stdout

    python_work = tmp_path / "python-proj"
    python_work.mkdir()
    py_env = os.environ.copy()
    py_env["MELLOW_CONFIG_DIR"] = str(tmp_path / "python-config")
    for key in ("MELLOW_REGISTRY_URL", "MELLOW_PUBLISH_TOKEN", "MELLOW_REGISTRY_TOKEN"):
        py_env.pop(key, None)
    result = subprocess.run(
        [sys.executable, "-m", "mellowlang", "pkg", "install", "interop-demo", "--online",
         "--registry", registry, "--project-dir", str(python_work)],
        capture_output=True, text=True, cwd=python_work, env=py_env, check=False,
    )
    assert result.returncode == 0, f"{result.stdout}\n{result.stderr}"
    package = _installed_current(python_work, "interop-demo") / "package"
    assert (package / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("interop-demo 1.0.0")\n'
    assert (package / "mellow.toml").read_text(encoding="utf-8").startswith('name = "interop-demo"')


def test_publish_carries_the_documents_into_the_manifest_the_server_keeps(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "documented", "documented", "0.1.0")
    result = _run(native_binary, tmp_path, _env(tmp_path), "pkg", "publish", str(src), "--online",
                  "--registry", registry, "--token", _token_of(store))
    assert result.returncode == 0, result.stderr

    meta = json.loads((_stored(store, "documented", "0.1.0").parent / "meta.json").read_text("utf-8"))
    assert meta["manifest"]["readme"] == (src / "README.md").read_text(encoding="utf-8")
    assert meta["manifest"]["changelog"] == (src / "CHANGELOG.md").read_text(encoding="utf-8")


def test_publish_refuses_a_token_the_registry_does_not_know(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "rejected", "rejected", "0.1.0")
    result = _run(native_binary, tmp_path, _env(tmp_path), "pkg", "publish", str(src), "--online",
                  "--registry", registry, "--token", "no-such-token")
    assert result.returncode == 2
    assert "invalid token" in result.stderr
    assert not _stored(store, "rejected", "0.1.0").exists()


def test_publish_without_a_token_says_how_to_get_one(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "unauthored", "unauthored", "0.1.0")
    result = _run(native_binary, tmp_path, _env(tmp_path), "pkg", "publish", str(src), "--online",
                  "--registry", registry)
    assert result.returncode == 2
    assert f"missing publish token for registry {registry}" in result.stderr
    assert "hint: use `mellow login --token <token>` or set MELLOW_PUBLISH_TOKEN" in result.stderr
    assert not _stored(store, "unauthored", "0.1.0").exists()


def test_publish_refuses_a_namespace_another_account_owns(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    src = _source_package(tmp_path / "scoped", "@other/scoped", "0.1.0")
    result = _run(native_binary, tmp_path, _env(tmp_path), "pkg", "publish", str(src), "--online",
                  "--registry", registry, "--token", _token_of(store))
    assert result.returncode == 2
    assert "namespace ownership mismatch: @other" in result.stderr
    assert "hint: logged in as admin" in result.stderr
    assert "scoped" not in store.load_index().get("packages", {})


def _install_pinned(
    native_binary: Path, tmp_path: Path, work: Path, registry: str, name: str, version: str
) -> None:
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "install", f"{name}@{version}", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr


def _lock(work: Path) -> dict:
    return json.loads((work / "mellow.lock").read_text(encoding="utf-8"))


def test_update_check_reports_a_newer_version_without_touching_the_tree(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, _store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    _install_pinned(native_binary, tmp_path, work, registry, "remote-demo", "1.2.3")
    manifest_before = (_installed_current(work, "remote-demo") / "manifest.json").read_bytes()
    lock_before = (work / "mellow.lock").read_bytes()

    check = _run(native_binary, work, _env(tmp_path, registry=registry),
                 "pkg", "update", "--check", "--project-dir", str(work))
    assert check.returncode == 0, check.stderr
    assert check.stdout == (
        "[OK] update check: 1 update(s) available\n"
        "- [UPDATE] remote-demo 1.2.3 -> 1.3.0\n"
    )
    assert (_installed_current(work, "remote-demo") / "manifest.json").read_bytes() == manifest_before
    assert (work / "mellow.lock").read_bytes() == lock_before


def test_update_installs_the_latest_version_and_relocks_its_digest(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    _install_pinned(native_binary, tmp_path, work, registry, "remote-demo", "1.2.3")

    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "update", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert result.stdout == (
        "- planned: remote-demo 1.2.3 -> 1.3.0\n"
        "[OK] dependencies updated: 1\n"
        "- remote-demo@1.3.0\n"
        f"lockfile: {(work / 'mellow.lock').as_posix()}\n"
    )

    package = _installed_current(work, "remote-demo") / "package"
    assert (package / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("remote-demo 1.3.0")\n'
    served = (store.packages_dir / "remote-demo" / "1.3.0" / "remote-demo-1.3.0.mpkg").read_bytes()
    lock = _lock(work)
    assert lock["packages"]["remote-demo"]["version"] == "1.3.0"
    assert lock["packages"]["remote-demo"]["sha256"] == hashlib.sha256(served).hexdigest()

    # The next check finds nothing left to do.
    again = _run(native_binary, work, _env(tmp_path, registry=registry),
                 "pkg", "update", "--check", "--project-dir", str(work))
    assert again.returncode == 0, again.stderr
    assert again.stdout == (
        "[OK] update check: 0 update(s) available\n"
        "- [OK] remote-demo 1.3.0 -> 1.3.0\n"
    )


def test_a_named_update_leaves_other_packages_alone(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, store = archive_registry
    _publish(store, "child-pkg", "0.6.0", _mpkg(_package_entries("child-pkg", "0.6.0")))
    work = tmp_path / "proj"
    work.mkdir()
    _install_pinned(native_binary, tmp_path, work, registry, "remote-demo", "1.2.3")
    _install_pinned(native_binary, tmp_path, work, registry, "child-pkg", "0.5.0")

    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "update", "remote-demo", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert "- planned: remote-demo 1.2.3 -> 1.3.0" in result.stdout
    assert "child-pkg" not in result.stdout

    child = _installed_current(work, "child-pkg") / "package"
    assert (child / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("child-pkg 0.5.0")\n'
    assert _lock(work)["packages"]["child-pkg"]["version"] == "0.5.0"
    assert _lock(work)["packages"]["remote-demo"]["version"] == "1.3.0"


def test_update_check_reports_a_registry_miss_as_no_update(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, _store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "update", "absent-pkg", "--check", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert result.stdout == (
        "[OK] update check: 0 update(s) available\n"
        "- [OK] absent-pkg - -> -\n"
    )


def test_update_with_nothing_to_do_still_reports_the_lockfile(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, _store = archive_registry
    work = tmp_path / "proj"
    work.mkdir()
    result = _run(native_binary, work, _env(tmp_path, registry=registry),
                  "pkg", "update", "--project-dir", str(work))
    assert result.returncode == 0, result.stderr
    assert result.stdout == (
        "[OK] dependencies updated: 0\n"
        f"lockfile: {(work / 'mellow.lock').as_posix()}\n"
    )


def _python_env(tmp_path: Path) -> dict[str, str]:
    env = os.environ.copy()
    for key in ("MELLOW_REGISTRY_URL", "MELLOW_PUBLISH_TOKEN", "MELLOW_REGISTRY_TOKEN"):
        env.pop(key, None)
    env["MELLOW_CONFIG_DIR"] = str(tmp_path / "python-config")
    return env


def test_the_python_planner_and_the_native_planner_read_each_others_trees(
    native_binary: Path, tmp_path: Path, archive_registry: tuple[str, RegistryStore]
) -> None:
    registry, _store = archive_registry

    # A tree the native client installed: Python sees the same pending update.
    native_tree = tmp_path / "native-tree"
    native_tree.mkdir()
    _install_pinned(native_binary, tmp_path, native_tree, registry, "remote-demo", "1.2.3")
    python_check = subprocess.run(
        [sys.executable, "-m", "mellowlang", "pkg", "update", "--check",
         "--registry", registry, "--project-dir", str(native_tree)],
        capture_output=True, text=True, cwd=native_tree, env=_python_env(tmp_path), check=False,
    )
    assert python_check.returncode == 0, f"{python_check.stdout}\n{python_check.stderr}"
    assert "[OK] update check: 1 update(s) available" in python_check.stdout
    assert "- [UPDATE] remote-demo 1.2.3 -> 1.3.0" in python_check.stdout

    # A tree the Python client installed: the native update replaces it in place.
    python_tree = tmp_path / "python-tree"
    python_tree.mkdir()
    installed = subprocess.run(
        [sys.executable, "-m", "mellowlang", "pkg", "install", "remote-demo@1.2.3", "--online",
         "--registry", registry, "--project-dir", str(python_tree)],
        capture_output=True, text=True, cwd=python_tree, env=_python_env(tmp_path), check=False,
    )
    assert installed.returncode == 0, f"{installed.stdout}\n{installed.stderr}"

    applied = _run(native_binary, python_tree, _env(tmp_path, registry=registry),
                   "pkg", "update", "--project-dir", str(python_tree))
    assert applied.returncode == 0, applied.stderr
    assert "- remote-demo@1.3.0" in applied.stdout
    package = _installed_current(python_tree, "remote-demo") / "package"
    assert (package / "src" / "main.mellow").read_text(encoding="utf-8") == 'print("remote-demo 1.3.0")\n'
    assert _lock(python_tree)["packages"]["remote-demo"]["version"] == "1.3.0"
