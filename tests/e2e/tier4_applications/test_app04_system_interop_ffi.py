"""Tier 4 - Application 04: Mellow Interop with External Native System C Dynamic Library."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.assertions import assert_exit_code, assert_stdout_contains
from tests.e2e.common.c_compiler import compile_shared_library
from tests.e2e.common.env import MELLOW_EXE, is_m2_ffi_available, run_command, temporary_sandbox, requires_windows
from tests.e2e.common.models import Milestone

FEATURE_ID = "APP04"
MILESTONE = Milestone.M2


def test_app04_native_crypto_math_interop_pipeline():
    """Verify full end-to-end Mellow workflow dynamically binding a C crypto/math library."""
    requires_windows()
    if not is_m2_ffi_available():
        raise unittest.SkipTest("Requires Milestone M2: FFI dynamic library loading")

    with temporary_sandbox() as sb:
        # Create external C crypto-hash library
        c_src = sb / "fast_hash.c"
        c_src.write_text("""
#include <stdint.h>
#include <string.h>

__declspec(dllexport) uint64_t fnv1a_64(const char* str) {
    if (!str) return 0;
    uint64_t hash = 14695981039346656037ULL;
    while (*str) {
        hash ^= (uint64_t)(unsigned char)(*str++);
        hash *= 1099511628211ULL;
    }
    return hash;
}

__declspec(dllexport) int64_t diff_hash(uint64_t h1, uint64_t h2) {
    return (int64_t)(h1 ^ h2);
}
""", encoding="utf-8")
        out_dll = sb / "fast_hash.dll"
        rc_c, _, err_c = compile_shared_library(c_src, out_dll, target="x86_64-windows")
        assert_exit_code(rc_c, 0, f"Compilation failed: {err_c}")

        # Author Mellow application consuming library
        script = sb / "hasher_app.mellow"
        script.write_text(f"""
use ffi as ffi
let lib = ffi.load("{out_dll.as_posix()}")
let fnv = ffi.bind(lib, "fnv1a_64", "u64", ["string"])
let diff = ffi.bind(lib, "diff_hash", "i64", ["u64", "u64"])

let h1 = fnv("mellow-native-v1")
let h2 = fnv("mellow-native-v2")
let d = diff(h1, h2)

print("H1_NONZERO=" + (h1 != 0))
print("H2_NONZERO=" + (h2 != 0))
print("DIFF_NONZERO=" + (d != 0))
""", encoding="utf-8")

        rc_run, out_run, err_run, _ = run_command([MELLOW_EXE, script])
        assert_exit_code(rc_run, 0, f"Script failed: {err_run}")
        assert_stdout_contains(out_run, "H1_NONZERO=true")
        assert_stdout_contains(out_run, "H2_NONZERO=true")
        assert_stdout_contains(out_run, "DIFF_NONZERO=true")
