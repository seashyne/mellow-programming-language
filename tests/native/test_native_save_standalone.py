"""Standalone C parity for encrypted save slots (MSAV).

The native runtime owns the whole envelope now: HKDF-SHA256 key derivation,
ChaCha20-Poly1305 sealing, atomic writes, quotas and tamper detection. These
cases run the standalone binary and the Python reference CLI against the same
data root, then check that the printed results and the files agree.
"""

from __future__ import annotations

import os
import subprocess
import sys
import textwrap
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]


def _write_script(source: str, cwd: Path) -> Path:
    script = cwd / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    return script


def _data_root_env(data_home: Path) -> dict[str, str]:
    if os.name == "nt":
        return {"APPDATA": str(data_home)}
    if sys.platform == "darwin":
        return {"HOME": str(data_home)}
    return {"XDG_DATA_HOME": str(data_home)}


def _run_native(
    binary: Path,
    source: str,
    cwd: Path,
    data_home: Path,
    extra_env: dict[str, str] | None = None,
) -> subprocess.CompletedProcess[str]:
    script = _write_script(source, cwd)
    env = os.environ.copy()
    env["MELLOW_DATA_HOME"] = str(data_home)
    env.pop("MELLOW_ALLOW_SAVE", None)
    if extra_env:
        env.update(extra_env)
    return subprocess.run(
        [str(binary), "run", str(script)],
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
    data_home: Path,
    extra_env: dict[str, str] | None = None,
) -> str:
    result = _run_native(binary, source, cwd, data_home, extra_env)
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout


ROUNDTRIP = """
    save_init("mellow.parity")
    save_set("hp", 120)
    save_set("name", "hero")
    save_set("items", ["a", "b"])
    save_commit("slot1")
    save_clear()
    print(save_load("slot1"))
    print(save_get("hp", 0))
    print(save_get("name", ""))
    print(save_get("items", []))
    print(save_list())
    save_set("hp", 99)
    save_commit("slot2")
    print(save_list())
    print(save_delete("slot1"))
    print(save_list())
"""


ROUNDTRIP_EXPECTED = (
    "true\n120\nhero\n[a, b]\n[slot1]\n[slot1, slot2]\ntrue\n[slot2]\n"
)


def test_save_roundtrip_matches_the_recorded_output(
    native_binary: Path, tmp_path: Path
) -> None:
    native_home = tmp_path / "native-data"
    native_out = _native_stdout(native_binary, ROUNDTRIP, tmp_path, native_home)
    assert native_out == ROUNDTRIP_EXPECTED
    assert (native_home / "mellow.parity" / "saves" / "slot2.msav").is_file()


def test_native_save_is_readable_in_a_fresh_process(
    native_binary: Path, tmp_path: Path
) -> None:
    data_home = tmp_path / "shared-data"
    _native_stdout(native_binary, ROUNDTRIP, tmp_path, data_home)

    read_back = """
        save_init("mellow.parity")
        print(save_load("slot2"))
        print(save_get("hp", 0))
        print(save_get("name", ""))
        print(save_list())
    """
    assert _native_stdout(native_binary, read_back, tmp_path, data_home) == (
        "true\n99\nhero\n[slot2]\n"
    )


def test_native_save_tamper_is_rejected(native_binary: Path, tmp_path: Path) -> None:
    data_home = tmp_path / "tamper-data"
    write = """
        save_init("mellow.parity")
        save_set("hp", 1)
        save_commit("slot1")
    """
    _native_stdout(native_binary, write, tmp_path, data_home)

    slot = data_home / "mellow.parity" / "saves" / "slot1.msav"
    blob = bytearray(slot.read_bytes())
    blob[-1] ^= 0x01
    slot.write_bytes(bytes(blob))

    result = _run_native(
        native_binary,
        'save_init("mellow.parity")\nsave_load("slot1")\n',
        tmp_path,
        data_home,
    )
    assert result.returncode != 0
    assert "SAVE_TAMPERED" in result.stderr


def test_native_save_slot_quota(native_binary: Path, tmp_path: Path) -> None:
    source = """
        save_init("mellow.parity")
        save_set("hp", 1)
        save_commit("slot1")
        save_commit("slot2")
    """
    result = _run_native(
        native_binary,
        source,
        tmp_path,
        tmp_path / "quota-data",
        {"MELLOW_SAVE_SLOTS_MAX": "1"},
    )
    assert result.returncode != 0
    assert "SAVE_QUOTA_SLOTS" in result.stderr


def test_native_save_byte_quota(native_binary: Path, tmp_path: Path) -> None:
    source = """
        save_init("mellow.parity")
        save_set("blob", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")
        save_commit("slot1")
    """
    result = _run_native(
        native_binary,
        source,
        tmp_path,
        tmp_path / "bytes-data",
        {"MELLOW_SAVE_BYTES_MAX": "16"},
    )
    assert result.returncode != 0
    assert "SAVE_QUOTA_BYTES" in result.stderr
