"""Tier 2 - Feature 03: Bundled Toolchain Boundaries & Erroneous Inputs (Milestone M1)."""

from __future__ import annotations

import unittest
from pathlib import Path

from tests.e2e.common.c_compiler import compile_executable, compile_shared_library
from tests.e2e.common.env import (
    ZIG_EXE,
    is_zig_available,
    run_command,
    temporary_sandbox,
)
from tests.e2e.common.models import Milestone

FEATURE_ID = "F03"
MILESTONE = Milestone.M1


def test_b03_compile_empty_c_file():
    """Boundary: Compiling an empty 0-byte C file into DLL succeeds or reports clean empty compilation."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        empty_c = sb / "empty.c"
        empty_c.write_text("", encoding="utf-8")
        out_dll = sb / "empty.dll"

        rc, _, err = compile_shared_library(empty_c, out_dll, target="x86_64-windows")
        # Empty C file compilation should either produce DLL or fail with standard compiler warning
        assert rc in (0, 1)


def test_b03_compile_invalid_c_syntax():
    """Boundary: C source with severe syntax errors fails compilation with diagnostic in stderr."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        bad_c = sb / "bad.c"
        bad_c.write_text("int main( { return broken syntax; }\n", encoding="utf-8")
        out_exe = sb / "bad.exe"

        rc, _, err = compile_executable(bad_c, out_exe)
        assert rc != 0, "Expected non-zero exit code on C syntax error"
        assert "error" in err.lower() or "error" in out_exe.name


def test_b03_compile_unsupported_target():
    """Boundary: Passing invalid target architecture flag reports unknown target cleanly."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        src = sb / "src.c"
        src.write_text("int main() { return 0; }\n", encoding="utf-8")
        rc, out, err, _ = run_command([ZIG_EXE, "cc", "-target", "nonexistent_arch_os", src])
        assert rc != 0, "Expected compiler failure on invalid target flag"


def test_b03_compile_missing_header_include():
    """Boundary: C source including a non-existent header file fails with missing file error."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        src = sb / "missing_hdr.c"
        src.write_text('#include <non_existent_header_12345.h>\nint main() { return 0; }\n', encoding="utf-8")
        out_exe = sb / "missing_hdr.exe"

        rc, _, err = compile_executable(src, out_exe)
        assert rc != 0, "Expected error on missing include header"
        assert "non_existent_header" in err.lower()


def test_b03_compile_zero_length_output_path():
    """Boundary: Compiling with invalid output path fails cleanly."""
    if not is_zig_available():
        raise unittest.SkipTest("Bundled Zig toolchain not found")

    with temporary_sandbox() as sb:
        src = sb / "src.c"
        src.write_text("int main() { return 0; }\n", encoding="utf-8")
        rc, _, err, _ = run_command([ZIG_EXE, "cc", "-o", "Z:\\invalid_nonexistent_vol\\app.exe", src])
        assert rc != 0, "Expected compiler failure on invalid output path"
