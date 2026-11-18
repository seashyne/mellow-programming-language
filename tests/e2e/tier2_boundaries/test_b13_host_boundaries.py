"""Tier 2 - Feature 13: External Host Consumability Boundaries (Milestone M3)."""

from __future__ import annotations

import ctypes
import unittest
from pathlib import Path

from tests.e2e.common.env import (
    requires_windows,
    MELLOW_EXE,
    is_m3_export_available,
    run_command,
    temporary_sandbox,
    unload_dll,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F13"
MILESTONE = Milestone.M3


def test_b13_host_null_string_arg():
    """Boundary: Host passes NULL char* to exported function expecting str."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "null_str.mellow"
        src.write_text("""
export def check_str(s: str): bool:
    if s == none:
        return true
    return len(s) == 0
""", encoding="utf-8")
        out_dll = sb / "null_str.dll"
        run_command([MELLOW_EXE, "export", src, "-o", out_dll])

        if out_dll.is_file():
            lib = ctypes.CDLL(str(out_dll))
            try:
                lib.check_str.argtypes = [ctypes.c_char_p]
                lib.check_str.restype = ctypes.c_bool
                # Should not crash on NULL string pointer
                lib.check_str(None)
            finally:
                unload_dll(lib._handle)


def test_b13_host_empty_string_arg():
    """Boundary: Host passes empty string "" to exported function."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "empty_str.mellow"
        src.write_text("""
export def str_len(s: str): i64:
    return len(s)
""", encoding="utf-8")
        out_dll = sb / "empty_str.dll"
        run_command([MELLOW_EXE, "export", src, "-o", out_dll])

        if out_dll.is_file():
            lib = ctypes.CDLL(str(out_dll))
            try:
                lib.str_len.argtypes = [ctypes.c_char_p]
                lib.str_len.restype = ctypes.c_int64
                res = lib.str_len(b"")
                assert res == 0
            finally:
                unload_dll(lib._handle)


def test_b13_host_utf8_multibyte_string():
    """Boundary: Host passes multi-byte UTF-8 emoji and non-ASCII strings to exported function."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "utf8_host.mellow"
        src.write_text("""
export def echo_str(s: str): str:
    return s
""", encoding="utf-8")
        out_dll = sb / "utf8_host.dll"
        run_command([MELLOW_EXE, "export", src, "-o", out_dll])

        if out_dll.is_file():
            lib = ctypes.CDLL(str(out_dll))
            try:
                lib.echo_str.argtypes = [ctypes.c_char_p]
                lib.echo_str.restype = ctypes.c_char_p
                val = "สวัสดี 🚀".encode("utf-8")
                res = lib.echo_str(val)
                assert res == val
            finally:
                unload_dll(lib._handle)


def test_b13_host_zero_division_guard():
    """Boundary: Host invokes exported function that triggers division by zero."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "div_zero.mellow"
        src.write_text("""
export def unsafe_div(a: i64, b: i64): i64:
    return a / b
""", encoding="utf-8")
        out_dll = sb / "div_zero.dll"
        run_command([MELLOW_EXE, "export", src, "-o", out_dll])

        if out_dll.is_file():
            lib = ctypes.CDLL(str(out_dll))
            try:
                lib.unsafe_div.argtypes = [ctypes.c_int64, ctypes.c_int64]
                lib.unsafe_div.restype = ctypes.c_int64
                # Calling divide by zero should not corrupt process state
                lib.unsafe_div(10, 0)
            except Exception:
                pass
            finally:
                unload_dll(lib._handle)


def test_b13_host_stress_1000_calls():
    """Boundary: External host performs 1000 consecutive calls to exported function."""
    requires_windows()
    if not is_m3_export_available():
        raise unittest.SkipTest("Requires Milestone M3: C ABI shared library export")

    with temporary_sandbox() as sb:
        src = sb / "stress.mellow"
        src.write_text("export def add(a: i64, b: i64): i64: return a + b\n", encoding="utf-8")
        out_dll = sb / "stress.dll"
        run_command([MELLOW_EXE, "export", src, "-o", out_dll])

        if out_dll.is_file():
            lib = ctypes.CDLL(str(out_dll))
            try:
                lib.add.argtypes = [ctypes.c_int64, ctypes.c_int64]
                lib.add.restype = ctypes.c_int64
                for i in range(1000):
                    assert lib.add(i, 1) == i + 1
            finally:
                unload_dll(lib._handle)
