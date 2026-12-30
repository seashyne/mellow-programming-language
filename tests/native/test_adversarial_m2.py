"""Adversarial challenge test suite for Milestone 2:
FFI resource lifecycle, error handling, GC interactions, and dual-architecture PE headers.
"""

from __future__ import annotations

import os
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

import pytest

# The runner and fixture DLLs are Windows PE binaries; POSIX coverage lives in
# test_native_ffi_posix.py, which builds native .so fixtures on the fly.
pytestmark = pytest.mark.skipif(os.name != "nt", reason="Windows PE runner and DLL fixtures")

ROOT = Path(__file__).resolve().parent.parent.parent
MELLOW_EXE = ROOT / "bin" / "mellow.exe"
FIXTURES_DIR = ROOT / "tests" / "fixtures" / "ffi"
TEST_DLL_X64 = FIXTURES_DIR / "test_c_abi_x86_64.dll"
TEST_DLL_ARM64 = FIXTURES_DIR / "test_c_abi_arm64.dll"


def run_mellow(code: str, timeout: int = 15) -> tuple[int, str, str]:
    """Helper to run a snippet of Mellow code."""
    with tempfile.NamedTemporaryFile("w", suffix=".mellow", delete=False, encoding="utf-8") as f:
        f.write(code)
        f_path = Path(f.name)
    try:
        proc = subprocess.run(
            [str(MELLOW_EXE), "run", "--allow-ffi", str(f_path)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
        )
        return proc.returncode, proc.stdout, proc.stderr
    finally:
        f_path.unlink(missing_ok=True)


class TestAdversarialM2(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert MELLOW_EXE.is_file(), f"Mellow binary not found at {MELLOW_EXE}"
        assert TEST_DLL_X64.is_file(), f"x86_64 DLL fixture not found at {TEST_DLL_X64}"
        assert TEST_DLL_ARM64.is_file(), f"ARM64 DLL fixture not found at {TEST_DLL_ARM64}"

    # --------------------------------------------------------------------------
    # 1. Dual-Architecture PE Headers (x86_64 0x8664 & ARM64 0xAA64)
    # --------------------------------------------------------------------------
    def test_pe_machine_x86_64(self):
        """Verify x86_64 fixture has valid DOS signature, PE signature, and 0x8664 machine type."""
        data = TEST_DLL_X64.read_bytes()
        self.assertEqual(data[:2], b"MZ", "Missing DOS signature 'MZ'")
        pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
        pe_sig = data[pe_offset:pe_offset + 4]
        self.assertEqual(pe_sig, b"PE\0\0", "Missing PE signature")
        machine = struct.unpack_from("<H", data, pe_offset + 4)[0]
        self.assertEqual(machine, 0x8664, f"Expected IMAGE_FILE_MACHINE_AMD64 (0x8664), got 0x{machine:04X}")
        opt_magic = struct.unpack_from("<H", data, pe_offset + 24)[0]
        self.assertEqual(opt_magic, 0x020B, f"Expected PE32+ optional header magic 0x020B, got 0x{opt_magic:04X}")

    def test_pe_machine_arm64(self):
        """Verify ARM64 fixture has valid DOS signature, PE signature, and 0xAA64 machine type."""
        data = TEST_DLL_ARM64.read_bytes()
        self.assertEqual(data[:2], b"MZ", "Missing DOS signature 'MZ'")
        pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
        pe_sig = data[pe_offset:pe_offset + 4]
        self.assertEqual(pe_sig, b"PE\0\0", "Missing PE signature")
        machine = struct.unpack_from("<H", data, pe_offset + 4)[0]
        self.assertEqual(machine, 0xAA64, f"Expected IMAGE_FILE_MACHINE_ARM64 (0xAA64), got 0x{machine:04X}")
        opt_magic = struct.unpack_from("<H", data, pe_offset + 24)[0]
        self.assertEqual(opt_magic, 0x020B, f"Expected PE32+ optional header magic 0x020B, got 0x{opt_magic:04X}")

    def test_pe_exports_in_fixtures(self):
        """Verify export table contains expected symbols in both DLL fixtures."""
        expected_syms = {
            b"add_i64", b"add_f64", b"add_mixed", b"test_8_args",
            b"concat_strings", b"get_string_length", b"get_pointer",
            b"read_pointer_offset", b"test_bool", b"test_void", b"get_void_count"
        }
        for name, path in [("x86_64", TEST_DLL_X64), ("arm64", TEST_DLL_ARM64)]:
            data = path.read_bytes()
            for sym in expected_syms:
                self.assertIn(sym, data, f"Symbol {sym.decode()} missing from {name} DLL exports")

    # --------------------------------------------------------------------------
    # 2. Resource Lifecycle: Double-Close
    # --------------------------------------------------------------------------
    def test_double_close(self):
        """Calling ffi.close(lib) multiple times should not crash and should succeed safely."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let c1 = ffi.close(lib)
let c2 = ffi.close(lib)
let c3 = ffi.close(lib)
print("c1:", c1)
print("c2:", c2)
print("c3:", c3)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Double-close crashed with code {rc}: {err}")
        self.assertIn("c1: true", out)
        self.assertIn("c2: true", out)
        self.assertIn("c3: true", out)

    # --------------------------------------------------------------------------
    # 3. Resource Lifecycle: Calling Function After Library Closed
    # --------------------------------------------------------------------------
    def test_call_function_after_close_direct(self):
        """Calling a function after ffi.close(lib) via direct syntax add(...) must not crash with Access Violation."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let closed = ffi.close(lib)
let res = add(10, 20)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        # Must not crash with Windows Access Violation (0xC0000005 = 3221225477)
        self.assertNotEqual(rc, 3221225477, "Direct call after close crashed with Access Violation (0xC0000005)!")
        self.assertNotEqual(rc, -1073741819, "Direct call after close crashed with Access Violation (-1073741819)!")

    def test_call_function_after_close_explicit(self):
        """Calling via explicit ffi.call(func, ...) after ffi.close(lib) must not crash with Access Violation."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let closed = ffi.close(lib)
let res = ffi.call(add, 10, 20)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Explicit ffi.call after close crashed with Access Violation (0xC0000005)!")
        self.assertNotEqual(rc, -1073741819, "Explicit ffi.call after close crashed with Access Violation (-1073741819)!")

    def test_bind_after_close(self):
        """Attempting to bind a symbol from a closed library should produce diagnostic error without crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let c = ffi.close(lib)
let fn = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.bind: invalid library handle", err)
        self.assertNotEqual(rc, 3221225477)

    def test_close_function_handle_instead_of_lib(self):
        """Passing a function handle to ffi.close() should be rejected cleanly."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let ok = ffi.close(add)
print("ok:", ok)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.close: invalid library handle", err)
        self.assertNotEqual(rc, 3221225477)

    def test_close_invalid_primitives(self):
        """Passing primitives or none to ffi.close() should be rejected cleanly."""
        for bad_arg in ["123", '"str"', "none", "[]"]:
            code = f"""
use ffi as ffi
let ok = ffi.close({bad_arg})
"""
            rc, out, err = run_mellow(code)
            self.assertEqual(rc, 1, f"Expected error on ffi.close({bad_arg}), got rc={rc}")
            self.assertIn("ffi.close", err)
            self.assertNotEqual(rc, 3221225477)

    # --------------------------------------------------------------------------
    # 4. Invalid Paths, Corrupted Files, Directories
    # --------------------------------------------------------------------------
    def test_load_nonexistent_dll(self):
        """Loading non-existent DLL reports clean diagnostic without crash."""
        code = """
use ffi as ffi
let lib = ffi.load("non_existent_library_xyz_9999.dll")
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.load: failed to load", err)
        self.assertNotEqual(rc, 3221225477)

    def test_load_corrupted_file(self):
        """Loading corrupted (non-PE) file reports error cleanly without crash."""
        with tempfile.NamedTemporaryFile("w", suffix=".dll", delete=False) as f:
            f.write("Corrupted garbage header not a PE file\x00\xFF\xFE\xFD")
            f_path = Path(f.name)
        try:
            code = f"""
use ffi as ffi
let lib = ffi.load("{f_path.as_posix()}")
"""
            rc, out, err = run_mellow(code)
            self.assertEqual(rc, 1)
            self.assertIn("ffi.load: failed to load", err)
            self.assertNotEqual(rc, 3221225477)
        finally:
            f_path.unlink(missing_ok=True)

    def test_load_directory_as_dll(self):
        """Loading a directory path as DLL reports error cleanly without crash."""
        with tempfile.TemporaryDirectory() as td:
            td_path = Path(td)
            code = f"""
use ffi as ffi
let lib = ffi.load("{td_path.as_posix()}")
"""
            rc, out, err = run_mellow(code)
            self.assertEqual(rc, 1)
            self.assertIn("ffi.load: failed to load", err)
            self.assertNotEqual(rc, 3221225477)

    def test_load_empty_path(self):
        """Loading an empty path reports error cleanly."""
        code = """
use ffi as ffi
let lib = ffi.load("")
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.load: empty library path", err)

    def test_load_arm64_dll_on_x64_host(self):
        """Loading ARM64 DLL on x86_64 Windows produces clean OS error (193/bad format), no crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_ARM64.as_posix()}")
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.load: failed to load", err)
        self.assertNotEqual(rc, 3221225477)

    def test_load_zero_byte_file(self):
        """Loading a 0-byte file reports error cleanly without crash."""
        with tempfile.NamedTemporaryFile("wb", suffix=".dll", delete=False) as f:
            f.write(b"")
            f_path = Path(f.name)
        try:
            code = f"""
use ffi as ffi
let lib = ffi.load("{f_path.as_posix()}")
"""
            rc, out, err = run_mellow(code)
            self.assertEqual(rc, 1)
            self.assertIn("ffi.load: failed to load", err)
            self.assertNotEqual(rc, 3221225477)
        finally:
            f_path.unlink(missing_ok=True)

    # --------------------------------------------------------------------------
    # 5. Missing Symbols
    # --------------------------------------------------------------------------
    def test_bind_missing_symbol(self):
        """Binding to non-existent symbol produces diagnostic error without crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "non_existent_function_foo_bar_xyz", "i64", ["i64"])
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.bind: symbol 'non_existent_function_foo_bar_xyz' not found", err)
        self.assertNotEqual(rc, 3221225477)

    def test_bind_empty_symbol(self):
        """Binding with empty symbol string produces diagnostic error."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "", "i64", ["i64"])
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.bind: empty symbol name", err)

    # --------------------------------------------------------------------------
    # 6. GC Interactions and In-Flight Handles
    # --------------------------------------------------------------------------
    def test_gc_heavy_allocation_with_ffi_handles(self):
        """Trigger multiple GC cycles while FFI handles are in flight across loops."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])

let sum = 0
for i in range(0, 1000):
    let temp_list = [i, i * 2, i * 3, "string_allocation_" + str(i)]
    let res = add(temp_list[0], temp_list[1])
    sum = sum + res
print("gc_sum:", sum)
let ok = ffi.close(lib)
print("final_closed:", ok)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"GC stress failed with code {rc}: {err}")
        self.assertIn("gc_sum: 1498500", out)
        self.assertIn("final_closed: true", out)

    def test_gc_collect_with_active_ffi_handle(self):
        """Explicit gc.collect() must not collect or free active FFI handles held in local variables."""
        code = f"""
use ffi as ffi
use gc as gc
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
gc.collect()
let res = add(10, 20)
print("res:", res)
let ok = ffi.close(lib)
print("closed:", ok)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"GC collect broke active FFI handle: rc={rc}, err={err}")
        self.assertIn("res: 30", out)
        self.assertIn("closed: true", out)

    def test_repeated_load_bind_close_cycles(self):
        """Rapidly load, bind, call, and close 50 times in a loop without leaking handles or crashing."""
        code = f"""
use ffi as ffi
let total = 0
for i in range(0, 50):
    let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
    let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
    total = add(total, 1)
    let ok = ffi.close(lib)
print("cycle_total:", total)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Repeated load-bind-close cycles failed: {err}")
        self.assertIn("cycle_total: 50", out)

    def test_memory_stability_over_200_invocations(self):
        """Executing 200 FFI calls does not exhaust memory or crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let total = 0
for i in range(0, 200):
    total = add(total, 1)
print("total:", total)
let ok = ffi.close(lib)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Memory stability run failed: {err}")
        self.assertIn("total: 200", out)


if __name__ == "__main__":
    unittest.main()
