"""POSIX FFI coverage: load/bind/call native shared objects built on the fly.

The Windows PE fixture suites (test_ffi_dynamic, test_ffi_adversarial,
test_adversarial_m2) cover this surface on Windows; this module keeps POSIX
honest without checked-in binaries.
"""

from __future__ import annotations

import os
import shutil
import subprocess
import textwrap
from pathlib import Path

import pytest

pytestmark = pytest.mark.skipif(os.name == "nt", reason="covered by the Windows PE fixture suites")

C_SOURCE = """
#include <stdint.h>
#include <string.h>

int64_t add_i64(int64_t a, int64_t b) { return a + b; }
double mul_f64(double a, double b) { return a * b; }
int64_t str_len(const char *s) { return s ? (int64_t)strlen(s) : -1; }
"""


def _compiler() -> list[str] | None:
    for name in ("cc", "gcc", "clang"):
        path = shutil.which(name)
        if path:
            return [path]
    zig = shutil.which("zig")
    if zig:
        return [zig, "cc"]
    return None


@pytest.fixture(scope="module")
def ffi_library(tmp_path_factory: pytest.TempPathFactory) -> Path:
    compiler = _compiler()
    if not compiler:
        pytest.skip("C compiler is not available")
    build = tmp_path_factory.mktemp("mellow-ffi-posix")
    source = build / "ffi_probe.c"
    source.write_text(C_SOURCE, encoding="utf-8")
    library = build / "ffi_probe.so"
    built = subprocess.run(
        [*compiler, "-std=c99", "-shared", "-fPIC", "-O2", "-o", str(library), str(source)],
        capture_output=True,
        text=True,
        check=False,
    )
    assert built.returncode == 0, built.stderr
    return library


def _run(
    native_binary: Path,
    source: str,
    tmp_path: Path,
    *,
    allow_ffi: bool = True,
) -> tuple[int, str, str]:
    script = tmp_path / "case.mellow"
    script.write_text(textwrap.dedent(source).lstrip("\n"), encoding="utf-8")
    cmd = [str(native_binary), "run"]
    if allow_ffi:
        cmd.append("--allow-ffi")
    cmd.append(str(script))
    result = subprocess.run(
        cmd,
        capture_output=True,
        text=True,
        cwd=tmp_path,
        check=False,
        timeout=30,
    )
    return result.returncode, result.stdout, result.stderr


def test_ffi_denied_by_default(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f'let lib = ffi.load("{ffi_library}")\nprint("unreachable")\n',
        tmp_path,
        allow_ffi=False,
    )
    assert rc == 1
    assert "SANDBOX: ffi is disabled" in err
    assert "unreachable" not in out


def test_load_bind_call_i64(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
        print(add(20, 22))
        ffi.close(lib)
        """,
        tmp_path,
    )
    assert rc == 0, err
    assert out.strip() == "42"


def test_f64_calling_convention(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let mul = ffi.bind(lib, "mul_f64", "f64", ["f64", "f64"])
        print(mul(1.5, 4.0))
        ffi.close(lib)
        """,
        tmp_path,
    )
    assert rc == 0, err
    assert float(out.strip()) == pytest.approx(6.0)


def test_string_argument(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let slen = ffi.bind(lib, "str_len", "i64", ["str"])
        print(slen("mellow"))
        ffi.close(lib)
        """,
        tmp_path,
    )
    assert rc == 0, err
    assert out.strip() == "6"


def test_explicit_ffi_call_form(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
        print(ffi.call(add, 1, 2))
        print(ffi.call(add, [3, 4]))
        ffi.close(lib)
        """,
        tmp_path,
    )
    assert rc == 0, err
    assert out.split() == ["3", "7"]


def test_missing_library_diagnostic(native_binary: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        'let lib = ffi.load("/nonexistent/mellow_ffi_probe.so")\nprint("unreachable")\n',
        tmp_path,
    )
    assert rc == 1
    assert "ffi.load: failed to load" in err
    assert "unreachable" not in out


def test_missing_symbol_diagnostic(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let f = ffi.bind(lib, "no_such_symbol", "i64", [])
        print("unreachable")
        """,
        tmp_path,
    )
    assert rc == 1
    assert "ffi.bind: symbol 'no_such_symbol' not found" in err
    assert "unreachable" not in out


def test_call_after_close_diagnostic(native_binary: Path, ffi_library: Path, tmp_path: Path) -> None:
    rc, out, err = _run(
        native_binary,
        f"""
        let lib = ffi.load("{ffi_library}")
        let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
        ffi.close(lib)
        print(add(1, 2))
        """,
        tmp_path,
    )
    assert rc == 1
    assert "library is closed" in err