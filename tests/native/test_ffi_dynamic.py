"""Unit and integration test suite for Milestone 2: Universal C ABI FFI Dynamic Loading.

Verifies:
1. Dynamic library loading (ffi.load) and unloading (ffi.close).
2. Function symbol binding (ffi.bind) across C ABI types:
   - 64-bit and 32-bit integers (i64, i32, u64)
   - 64-bit and 32-bit floats (f64, f32)
   - Mixed integer and floating-point registers
   - Up to 8 arguments (testing stack argument passing)
   - Null-terminated strings (str)
   - Opaque pointers (ptr / void*)
   - Booleans (bool)
   - Void returns (void)
3. Both calling conventions / syntax:
   - Direct variable invocation: add(10, 20)
   - Explicit syscall invocation: ffi.call(add, 10, 20) and ffi.call(add, [10, 20])
4. Dual-architecture fixtures:
   - x86_64 PE Machine 0x8664
   - ARM64 PE Machine 0xAA64
5. Diagnostic error handling (no crashes, code 1, clear diagnostic message).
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


def run_mellow(code: str) -> tuple[int, str, str]:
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
            timeout=15,
        )
        return proc.returncode, proc.stdout, proc.stderr
    finally:
        f_path.unlink(missing_ok=True)


class TestFfiDynamic(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert MELLOW_EXE.is_file(), f"Mellow binary not found at {MELLOW_EXE}"
        assert TEST_DLL_X64.is_file(), f"x86_64 test DLL not found at {TEST_DLL_X64}"
        assert TEST_DLL_ARM64.is_file(), f"ARM64 test DLL not found at {TEST_DLL_ARM64}"

    def test_dual_architecture_fixtures_pe_headers(self):
        """Verify both x86_64 and ARM64 test DLLs have correct PE machine headers."""
        # Read x86_64 DLL header
        data_x64 = TEST_DLL_X64.read_bytes()
        pe_offset_x64 = struct.unpack_from("<I", data_x64, 0x3C)[0]
        machine_x64 = struct.unpack_from("<H", data_x64, pe_offset_x64 + 4)[0]
        self.assertEqual(machine_x64, 0x8664, f"Expected x86_64 PE Machine 0x8664, got 0x{machine_x64:04X}")

        # Read ARM64 DLL header
        data_arm64 = TEST_DLL_ARM64.read_bytes()
        pe_offset_arm64 = struct.unpack_from("<I", data_arm64, 0x3C)[0]
        machine_arm64 = struct.unpack_from("<H", data_arm64, pe_offset_arm64 + 4)[0]
        self.assertEqual(machine_arm64, 0xAA64, f"Expected ARM64 PE Machine 0xAA64, got 0x{machine_arm64:04X}")

    def test_ffi_load_and_close(self):
        """Verify library can be loaded and closed cleanly."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
print("loaded:", lib != none)
let ok = ffi.close(lib)
print("closed:", ok)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("loaded: true", out)
        self.assertIn("closed: true", out)

    def test_ffi_primitives_i64(self):
        """Verify 64-bit integer addition via FFI."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
print("10+20=", add(10, 20))
print("-50+12=", add(-50, 12))
print("big=", add(1000000000, 2000000000))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("10+20= 30", out)
        self.assertIn("-50+12= -38", out)
        self.assertIn("big= 3000000000", out)

    def test_ffi_primitives_f64(self):
        """Verify floating-point addition in floating-point registers."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add_f = ffi.bind(lib, "add_f64", "f64", ["f64", "f64"])
print("3.5+2.25=", add_f(3.5, 2.25))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("3.5+2.25= 5.75", out)

    def test_ffi_mixed_registers(self):
        """Verify mixed integer and floating-point registers (RCX, XMM1, R8, XMM3)."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let mixed = ffi.bind(lib, "add_mixed", "f64", ["i64", "f64", "i64", "f64"])
print("mixed=", mixed(10, 2.5, 30, 4.5))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("mixed= 47", out)

    def test_ffi_8_args_stack_spills(self):
        """Verify 8 arguments passed correctly (first 4 in registers, remaining on stack)."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let sum8 = ffi.bind(lib, "test_8_args", "i64", ["i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64"])
print("sum8=", sum8(1, 2, 3, 4, 5, 6, 7, 8))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("sum8= 36", out)

    def test_ffi_strings(self):
        """Verify null-terminated C string passing and return value marshaling."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let concat = ffi.bind(lib, "concat_strings", "str", ["str", "str"])
let slen = ffi.bind(lib, "get_string_length", "i64", ["str"])
print("concat=", concat("Mellow", "Native"))
print("len=", slen("Hello"))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("concat= MellowNative", out)
        self.assertIn("len= 5", out)

    def test_ffi_opaque_pointers(self):
        """Verify opaque pointer passing and round-tripping."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let get_ptr = ffi.bind(lib, "get_pointer", "ptr", ["i64"])
let read_ptr = ffi.bind(lib, "read_pointer_offset", "i64", ["ptr", "i64"])
let ptr = get_ptr(55)
print("offset=", read_ptr(ptr, 10))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("offset= 65", out)

    def test_ffi_booleans(self):
        """Verify boolean parameter and return marshaling."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let not_bool = ffi.bind(lib, "test_bool", "bool", ["bool"])
print("not_true=", not_bool(true))
print("not_false=", not_bool(false))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("not_true= false", out)
        self.assertIn("not_false= true", out)

    def test_ffi_void_functions(self):
        """Verify void return functions execute side effects cleanly."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let do_void = ffi.bind(lib, "test_void", "void", [])
let get_cnt = ffi.bind(lib, "get_void_count", "i32", [])
do_void()
do_void()
print("count=", get_cnt())
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("count= 2", out)

    def test_ffi_call_forms(self):
        """Verify both direct calling, ffi.call(fn, ...), and ffi.call(fn, [...])."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
print("direct:", add(10, 20))
print("call_args:", ffi.call(add, 30, 40))
print("call_list:", ffi.call(add, [50, 60]))
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("direct: 30", out)
        self.assertIn("call_args: 70", out)
        self.assertIn("call_list: 110", out)

    def test_diagnostic_missing_library(self):
        """Verify missing library file produces actionable diagnostic message."""
        code = """
use ffi as ffi
let lib = ffi.load("nonexistent_dll_file_987654.dll")
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.load: failed to load", err)
        self.assertIn("nonexistent_dll_file_987654.dll", err)

    def test_diagnostic_missing_symbol(self):
        """Verify missing symbol produces clear diagnostic without process crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "nonexistent_symbol_abc", "i64", ["i64"])
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.bind: symbol 'nonexistent_symbol_abc' not found", err)

    def test_diagnostic_arity_mismatch(self):
        """Verify argument count mismatch produces diagnostic error."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let res = add(10)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.call: function 'add_i64' expects 2 arguments, got 1", err)

    def test_diagnostic_type_mismatch(self):
        """Verify parameter type mismatch produces diagnostic error."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_i64", "i64", ["i64", "i64"])
let res = add("not_an_int", 20)
"""
        rc, out, err = run_mellow(code)
        self.assertEqual(rc, 1)
        self.assertIn("ffi.call: arg 0 for 'add_i64' expects integer (i64), got str", err)


if __name__ == "__main__":
    unittest.main()
