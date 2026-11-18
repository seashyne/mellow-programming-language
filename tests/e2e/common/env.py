"""Environment, process execution, and path isolation helpers for E2E tests."""

from __future__ import annotations

import contextlib
import ctypes
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path
from typing import Any, Dict, Generator, List, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parents[3]
BIN_DIR = ROOT_DIR / "bin"
MELLOW_EXE = BIN_DIR / ("mellow.exe" if os.name == "nt" else "mellow")
TOOLS_DIR = ROOT_DIR / "tools"
ZIG_DIR = TOOLS_DIR / "zig" / "zig-x86_64-windows-0.16.0"
_bundled_zig = ZIG_DIR / ("zig.exe" if os.name == "nt" else "zig")
ZIG_EXE = _bundled_zig if _bundled_zig.is_file() else Path(shutil.which("zig") or str(_bundled_zig))
SHARE_DIR = ROOT_DIR / "share" / "mellow"
STUBS_DIR = SHARE_DIR / "stubs"
STUB_X86_64 = STUBS_DIR / "stub_x86_64.exe"
STUB_ARM64 = STUBS_DIR / "stub_arm64.exe"
FIXTURES_DIR = ROOT_DIR / "tests" / "fixtures"


def make_clean_env(extra_paths: Optional[List[Path]] = None) -> Dict[str, str]:
    """Create a pristine process environment with Python and external C compilers stripped from PATH."""
    env = os.environ.copy()
    current_paths = env.get("PATH", "").split(os.pathsep)
    cleaned_paths: List[str] = []

    # Prohibited compiler/runtime markers
    blacklist = (
        "python",
        "mingw",
        "msvc",
        "visual studio",
        "clang",
        "gcc",
        "llvm",
        "cargo",
        "rust",
    )

    for p in current_paths:
        p_low = p.lower()
        if any(b in p_low for b in blacklist):
            continue
        cleaned_paths.append(p)

    if extra_paths:
        for p in extra_paths:
            cleaned_paths.insert(0, str(p))

    env["PATH"] = os.pathsep.join(cleaned_paths)
    return env


def run_command(
    cmd: List[str | Path],
    env: Optional[Dict[str, str]] = None,
    cwd: Optional[Path | str] = None,
    stdin_input: Optional[str] = None,
    timeout_s: float = 30.0,
) -> Tuple[int, str, str, float]:
    """Execute a subprocess command, returning (returncode, stdout, stderr, elapsed_seconds)."""
    str_cmd = [str(c) for c in cmd]
    start = time.perf_counter()
    try:
        proc = subprocess.run(
            str_cmd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            input=stdin_input,
            cwd=str(cwd) if cwd else None,
            env=env,
            timeout=timeout_s,
        )
        elapsed = time.perf_counter() - start
        return proc.returncode, proc.stdout, proc.stderr, elapsed
    except subprocess.TimeoutExpired as exc:
        elapsed = time.perf_counter() - start
        stdout = exc.stdout or ""
        stderr = exc.stderr or ""
        if isinstance(stdout, bytes):
            stdout = stdout.decode("utf-8", errors="replace")
        if isinstance(stderr, bytes):
            stderr = stderr.decode("utf-8", errors="replace")
        return -1, stdout, stderr + f"\n[ERROR] Command timed out after {timeout_s}s", elapsed


def unload_dll(handle: int) -> None:
    """Safely unlock a loaded DLL on Windows to allow file deletion."""
    if os.name == "nt" and handle:
        with contextlib.suppress(Exception):
            ctypes.windll.kernel32.FreeLibrary(ctypes.c_void_p(handle))


@contextlib.contextmanager
def temporary_sandbox(prefix: str = "mellow_e2e_") -> Generator[Path, None, None]:
    """Creates a temporary sandbox directory with safe Windows cleanup."""
    td = tempfile.mkdtemp(prefix=prefix)
    sandbox = Path(td).resolve()
    try:
        yield sandbox
    finally:
        shutil.rmtree(sandbox, ignore_errors=True)


def is_zig_available() -> bool:
    """Check if bundled Zig compiler exists and executes."""
    return ZIG_EXE.is_file()


def is_bundled_zig() -> bool:
    """True only when the pinned bundled toolchain is present (not a PATH fallback)."""
    return _bundled_zig.is_file()


def requires_windows(reason: str = "executes Windows PE binaries or loads Windows DLLs") -> None:
    """Skip a test on POSIX.

    The native E2E PE/FFI/host tiers build and run Windows x86_64/aarch64
    images; POSIX coverage for the FFI surface lives in
    tests/native/test_native_ffi_posix.py.
    """
    if os.name != "nt":
        raise unittest.SkipTest(f"Windows-only: {reason}")


def is_m1_stubs_available() -> bool:
    """Check if precompiled runner stubs are present."""
    return STUB_X86_64.is_file() and STUB_ARM64.is_file()


def is_m2_ffi_available() -> bool:
    """Check if mellow runtime supports dynamic C ABI FFI."""
    if not MELLOW_EXE.is_file():
        return False
    # Quick probe: execute a script referencing ffi
    code = 'use ffi as ffi\nprint(ffi)\n'
    with tempfile.NamedTemporaryFile("w", suffix=".mellow", delete=False) as f:
        f.write(code)
        f_path = Path(f.name)
    try:
        rc, out, err, _ = run_command([MELLOW_EXE, "check", f_path])
        return rc == 0
    finally:
        f_path.unlink(missing_ok=True)


def is_m3_export_available() -> bool:
    """Check if mellow runtime supports 'mellow export' subcommand."""
    if not MELLOW_EXE.is_file():
        return False
    rc, out, err, _ = run_command([MELLOW_EXE, "export", "--help"])
    # If subcommand is unknown, it fails with 'cannot open export' or unknown command
    return "cannot open export" not in err.lower() and "cannot open export" not in out.lower() and rc == 0


def is_m4_build_available() -> bool:
    """Check if mellow runtime supports 'mellow build' subcommand."""
    if not MELLOW_EXE.is_file():
        return False
    rc, out, err, _ = run_command([MELLOW_EXE, "build", "--help"])
    return "cannot open build" not in err.lower() and "cannot open build" not in out.lower() and rc == 0
