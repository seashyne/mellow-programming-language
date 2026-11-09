"""Bundled Zig C compiler driver for cross-compiling test DLLs and host runners."""

from __future__ import annotations

import os
from pathlib import Path
from typing import List, Optional, Tuple

from .env import ZIG_EXE, run_command


def compile_shared_library(
    c_source: Path | str,
    output_dll: Path | str,
    target: str = "x86_64-windows",
    include_dirs: Optional[List[Path | str]] = None,
    extra_flags: Optional[List[str]] = None,
) -> Tuple[int, str, str]:
    """Compile C source into a shared library (.dll) targeting x86_64 or aarch64."""
    if not ZIG_EXE.is_file():
        return -1, "", f"Zig executable not found at {ZIG_EXE}"

    cmd = [
        ZIG_EXE,
        "cc",
        "-target",
        target,
        "-shared",
        "-O2",
        "-o",
        str(output_dll),
        str(c_source),
    ]

    if include_dirs:
        for inc in include_dirs:
            cmd.extend(["-I", str(inc)])

    if extra_flags:
        cmd.extend(extra_flags)

    rc, out, err, _ = run_command(cmd)
    return rc, out, err


def compile_executable(
    c_source: Path | str,
    output_exe: Path | str,
    target: str = "x86_64-windows",
    include_dirs: Optional[List[Path | str]] = None,
    link_libraries: Optional[List[Path | str]] = None,
    extra_flags: Optional[List[str]] = None,
) -> Tuple[int, str, str]:
    """Compile C source into a standalone executable (.exe)."""
    if not ZIG_EXE.is_file():
        return -1, "", f"Zig executable not found at {ZIG_EXE}"

    cmd = [
        ZIG_EXE,
        "cc",
        "-target",
        target,
        "-O2",
        "-o",
        str(output_exe),
        str(c_source),
    ]

    if include_dirs:
        for inc in include_dirs:
            cmd.extend(["-I", str(inc)])

    if link_libraries:
        for lib in link_libraries:
            cmd.append(str(lib))

    if extra_flags:
        cmd.extend(extra_flags)

    rc, out, err, _ = run_command(cmd)
    return rc, out, err


SAMPLE_C_DLL_SOURCE = """
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#ifdef _WIN32
  #define EXPORT __declspec(dllexport)
#else
  #define EXPORT __attribute__((visibility("default")))
#endif

EXPORT int64_t add_i64(int64_t a, int64_t b) {
    return a + b;
}

EXPORT double multiply_f64(double a, double b) {
    return a * b;
}

EXPORT bool is_positive_i32(int32_t val) {
    return val > 0;
}

EXPORT int64_t sum_8_ints(int64_t a, int64_t b, int64_t c, int64_t d,
                          int64_t e, int64_t f, int64_t g, int64_t h) {
    return a + b + c + d + e + f + g + h;
}

EXPORT const char* get_greeting(const char* name) {
    static char buf[256];
    snprintf(buf, sizeof(buf), "Hello, %s!", name ? name : "World");
    return buf;
}

static int g_token = 0x12345678;
EXPORT void* get_token_ptr(void) {
    return (void*)&g_token;
}

EXPORT int read_token(void* ptr) {
    if (!ptr) return -1;
    return *(int*)ptr;
}
"""


def create_sample_c_dll(
    output_dir: Path,
    name: str = "sample_interop",
    target: str = "x86_64-windows",
) -> Path:
    """Creates and compiles a comprehensive C DLL for FFI testing."""
    output_dir.mkdir(parents=True, exist_ok=True)
    c_file = output_dir / f"{name}.c"
    dll_file = output_dir / f"{name}.dll"
    c_file.write_text(SAMPLE_C_DLL_SOURCE, encoding="utf-8")

    rc, out, err = compile_shared_library(c_file, dll_file, target=target)
    if rc != 0:
        raise RuntimeError(f"Failed to compile sample C DLL for {target}: {err}\n{out}")
    return dll_file
