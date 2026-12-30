"""Adversarial stress test suite for Milestone 2: Universal C ABI FFI Dynamic Loading.

Challenging:
1. 8-argument functions with integer/float interleaving and precision.
2. Arity mismatches across all invocation forms (too few, too many, empty, >8 args).
3. Type mismatches (maps, lists, ints, None, booleans, invalid handles).
4. Boundary returns (64-bit int with bit 63 set, negative floats, NaN, infinity, null pointers/strings).
5. Zero crashes (no segfaults, no 0xC0000005 access violations) across all tests.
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
ADVERSARIAL_DLL_X64 = FIXTURES_DIR / "adversarial_abi_x86_64.dll"
ADVERSARIAL_DLL_ARM64 = FIXTURES_DIR / "adversarial_abi_arm64.dll"
BASE_TEST_DLL_X64 = FIXTURES_DIR / "test_c_abi_x86_64.dll"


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


class TestFfiAdversarial(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        assert MELLOW_EXE.is_file(), f"Mellow binary not found at {MELLOW_EXE}"
        assert ADVERSARIAL_DLL_X64.is_file(), f"Adversarial DLL x86_64 not found at {ADVERSARIAL_DLL_X64}"

    # --------------------------------------------------------------------------
    # Challenge Category 1: 8-Argument Functions with Integer/Float Interleaving
    # --------------------------------------------------------------------------

    def test_8_args_interleaved_int_return(self):
        """Verify 8-argument function with alternating i64 and f64 returning i64."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "sum_8_interleaved_i64", "i64", ["i64", "f64", "i64", "f64", "i64", "f64", "i64", "f64"])
let res = fn(1, 2.0, 3, 4.0, 5, 6.0, 7, 8.0)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash!")
        self.assertEqual(rc, 0, f"Unexpected error: {err}")
        self.assertIn("res: 36", out)

    def test_8_args_interleaved_float_return(self):
        """Verify 8-argument function with alternating f64 and i64 returning f64."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "sum_8_interleaved_f64", "f64", ["f64", "i64", "f64", "i64", "f64", "i64", "f64", "i64"])
let res = fn(1.5, 2, 3.5, 4, 5.5, 6, 7.5, 8)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash!")
        self.assertEqual(rc, 0, f"Unexpected error: {err}")
        self.assertIn("res: 38", out)

    def test_8_args_all_f64_doubles(self):
        """Verify 8 arguments that are all double-precision floats (f64)."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "sum_8_doubles", "f64", ["f64", "f64", "f64", "f64", "f64", "f64", "f64", "f64"])
let res = fn(1.1, 2.2, 3.3, 4.4, 5.5, 6.6, 7.7, 8.8)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash!")
        self.assertEqual(rc, 0, f"Unexpected error: {err}")
        self.assertIn("res: 39.6", out)

    def test_f32_float_calling_convention_accuracy(self):
        """Verify 32-bit single-precision float calling convention accuracy.
        NOTE: Exposes whether f32 parameters are passed accurately or corrupted."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{BASE_TEST_DLL_X64.as_posix()}")
let add = ffi.bind(lib, "add_f32", "f32", ["f32", "f32"])
let res = add(1.5, 2.5)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash!")
        self.assertEqual(rc, 0, f"Error: {err}")
        # Expected is 4.0; empirical finding shows it currently returns 0 due to float/double register mismatch
        float_accurate = ("res: 4" in out)
        self.assertTrue(float_accurate, f"Float32 calling convention failed: add_f32(1.5, 2.5) returned '{out.strip()}', expected 'res: 4'")

    def test_8_args_interleaved_f32_accuracy(self):
        """Verify 8-argument function with f32 float and integer interleaving."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "sum_8_interleaved_f32", "f32", ["f32", "i32", "f32", "i32", "f32", "i32", "f32", "i32"])
let res = fn(1.0, 2, 3.0, 4, 5.0, 6, 7.0, 8)
print("res:", res)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash!")
        self.assertEqual(rc, 0, f"Error: {err}")
        # Expected is 36.0 (1+2+3+4+5+6+7+8); empirical finding shows it returns 20 because floats became 0
        float_accurate = ("res: 36" in out)
        self.assertTrue(float_accurate, f"8-arg f32 interleaving failed: returned '{out.strip()}', expected 'res: 36'")

    # --------------------------------------------------------------------------
    # Challenge Category 2: Arity Mismatches
    # --------------------------------------------------------------------------

    def test_arity_too_few_direct_call(self):
        """Verify direct invocation with too few arguments reports clear diagnostic without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn(10)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on too few args!")
        self.assertEqual(rc, 1)
        self.assertIn("expects 2 arguments, got 1", err)

    def test_arity_too_many_direct_call(self):
        """Verify direct invocation with too many arguments reports clear diagnostic without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn(10, 20, 30)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on too many args!")
        self.assertEqual(rc, 1)
        self.assertIn("expects 2 arguments, got 3", err)

    def test_arity_zero_args_direct_call(self):
        """Verify direct invocation with 0 arguments on 2-arg function."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn()
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on zero args!")
        self.assertEqual(rc, 1)
        self.assertIn("expects 2 arguments, got 0", err)

    def test_arity_ffi_call_varargs(self):
        """Verify ffi.call(fn, a, b, c) with too many args."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
ffi.call(fn, 10, 20, 30)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on ffi.call arity mismatch!")
        self.assertEqual(rc, 1)
        self.assertIn("expects 2 arguments, got 3", err)

    def test_arity_ffi_call_list(self):
        """Verify ffi.call(fn, [args...]) with list length mismatch."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
ffi.call(fn, [10])
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on ffi.call list arity mismatch!")
        self.assertEqual(rc, 1)
        self.assertIn("expects 2 arguments, got 1", err)

    def test_bind_more_than_8_args(self):
        """Verify ffi.bind rejecting >8 arguments safely."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i64"])
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on >8 args bind!")
        self.assertEqual(rc, 1)
        self.assertIn("maximum supported arguments is 8", err)

    # --------------------------------------------------------------------------
    # Challenge Category 3: Type Mismatches
    # --------------------------------------------------------------------------

    def test_type_mismatch_map_to_int(self):
        """Verify passing Map to integer parameter produces diagnostic error without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn({{"a": 1}}, 20)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing map to int!")
        self.assertEqual(rc, 1)
        self.assertIn("expects integer", err)

    def test_type_mismatch_list_to_int(self):
        """Verify passing List to integer parameter produces diagnostic error without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn([1, 2, 3], 20)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing list to int!")
        self.assertEqual(rc, 1)
        self.assertIn("expects integer", err)

    def test_type_mismatch_map_to_str(self):
        """Verify passing Map to string parameter produces diagnostic error without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "check_null_str", "i64", ["str"])
fn({{"key": "value"}})
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing map to str!")
        self.assertEqual(rc, 1)
        self.assertIn("expects string", err)

    def test_type_mismatch_map_to_ptr(self):
        """Verify passing Map to pointer parameter produces diagnostic error without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "check_null_ptr", "i64", ["ptr"])
fn({{"key": "value"}})
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing map to ptr!")
        self.assertEqual(rc, 1)
        self.assertIn("expects pointer", err)

    def test_none_to_string_and_pointer(self):
        """Verify passing none to string and pointer marshals as NULL pointer without crash."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn_ptr = ffi.bind(lib, "check_null_ptr", "i64", ["ptr"])
let fn_str = ffi.bind(lib, "check_null_str", "i64", ["str"])
print("null_ptr:", fn_ptr(none))
print("null_str:", fn_str(none))
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing none to ptr/str!")
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("null_ptr: 1", out)
        self.assertIn("null_str: 1", out)

    def test_none_to_int_parameter(self):
        """Verify passing none to int parameter produces clear diagnostic error without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn = ffi.bind(lib, "test_binary_op", "i64", ["i64", "i64"])
fn(none, 20)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash when passing none to int!")
        self.assertEqual(rc, 1)
        self.assertIn("expects integer", err)

    def test_invalid_handles_robustness(self):
        """Verify calling ffi functions with invalid / non-native handles produces diagnostics."""
        code = """
use ffi as ffi
let bad = 42
ffi.bind(bad, "foo", "i64", [])
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on invalid handle to bind!")
        self.assertEqual(rc, 1)
        self.assertIn("argument 1 must be a valid library handle", err)

    # --------------------------------------------------------------------------
    # Challenge Category 4: Boundary Returns
    # --------------------------------------------------------------------------

    def test_boundary_returns_int64_bit63(self):
        """Verify 64-bit integer returns with bit 63 set (INT64_MIN, UINT64_MAX, 0x8000000000000000)."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn_u64_max = ffi.bind(lib, "get_u64_max", "u64", [])
let fn_u64_bit63 = ffi.bind(lib, "get_u64_bit63", "u64", [])
let fn_i64_min = ffi.bind(lib, "get_i64_min", "i64", [])
let fn_i64_max = ffi.bind(lib, "get_i64_max", "i64", [])
let fn_echo_u64 = ffi.bind(lib, "echo_u64", "u64", ["u64"])

print("u64_max:", fn_u64_max())
print("u64_bit63:", fn_u64_bit63())
print("i64_min:", fn_i64_min())
print("i64_max:", fn_i64_max())
print("echo_u64:", fn_echo_u64(fn_u64_max()))
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on bit 63 integers!")
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("u64_max: -1", out)
        self.assertIn("u64_bit63: -9223372036854775808", out)
        self.assertIn("i64_min: -9223372036854775808", out)
        self.assertIn("i64_max: 9223372036854775807", out)
        self.assertIn("echo_u64: -1", out)

    def test_boundary_returns_negative_float_nan_inf(self):
        """Verify negative floats, NaN, and positive/negative infinity returns."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn_neg_d = ffi.bind(lib, "get_neg_double", "f64", [])
let fn_nan_d = ffi.bind(lib, "get_nan_double", "f64", [])
let fn_pos_inf = ffi.bind(lib, "get_pos_inf_double", "f64", [])
let fn_neg_inf = ffi.bind(lib, "get_neg_inf_double", "f64", [])
let fn_is_nan = ffi.bind(lib, "is_nan_f64", "bool", ["f64"])
let fn_is_inf = ffi.bind(lib, "is_inf_f64", "bool", ["f64"])

let nan_v = fn_nan_d()
let pos_inf_v = fn_pos_inf()
let neg_inf_v = fn_neg_inf()

print("neg_d:", fn_neg_d())
print("nan:", nan_v)
print("is_nan:", fn_is_nan(nan_v))
print("pos_inf:", pos_inf_v)
print("is_pos_inf:", fn_is_inf(pos_inf_v))
print("neg_inf:", neg_inf_v)
print("is_neg_inf:", fn_is_inf(neg_inf_v))
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on float boundaries!")
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("nan: nan", out)
        self.assertIn("is_nan: true", out)
        self.assertIn("pos_inf: inf", out)
        self.assertIn("is_pos_inf: true", out)
        self.assertIn("neg_inf: -inf", out)
        self.assertIn("is_neg_inf: true", out)

    def test_null_return_values(self):
        """Verify C functions returning NULL for ptr and str return 'none' in Mellow without crashing."""
        code = f"""
use ffi as ffi
let lib = ffi.load("{ADVERSARIAL_DLL_X64.as_posix()}")
let fn_null_str = ffi.bind(lib, "return_null_str", "str", [])
let fn_null_ptr = ffi.bind(lib, "return_null_ptr", "ptr", [])
print("null_str:", fn_null_str() == none)
print("null_ptr:", fn_null_ptr() == none)
"""
        rc, out, err = run_mellow(code)
        self.assertNotEqual(rc, 3221225477, "Access Violation crash on NULL return!")
        self.assertEqual(rc, 0, f"Error: {err}")
        self.assertIn("null_str: true", out)
        self.assertIn("null_ptr: true", out)


if __name__ == "__main__":
    unittest.main()
