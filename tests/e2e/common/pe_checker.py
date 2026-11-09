"""PE / COFF Binary Header Inspector for Windows x86_64 and ARM64 validation."""

from __future__ import annotations

import dataclasses
import struct
from pathlib import Path
from typing import List, Optional

# PE Constants
IMAGE_DOS_SIGNATURE = b"MZ"
IMAGE_NT_SIGNATURE = b"PE\x00\x00"

IMAGE_FILE_MACHINE_I386 = 0x014C
IMAGE_FILE_MACHINE_AMD64 = 0x8664
IMAGE_FILE_MACHINE_ARM64 = 0xAA64

IMAGE_FILE_EXECUTABLE_IMAGE = 0x0002
IMAGE_FILE_DLL = 0x2000

IMAGE_SUBSYSTEM_WINDOWS_GUI = 2
IMAGE_SUBSYSTEM_WINDOWS_CUI = 3


@dataclasses.dataclass
class PeInfo:
    is_valid_pe: bool
    machine_code: int
    machine_name: str
    is_dll: bool
    is_executable: bool
    subsystem: int
    subsystem_name: str
    section_count: int
    file_size_bytes: int
    error_message: str = ""


def inspect_pe(binary_path: Path | str) -> PeInfo:
    """Inspects a Windows PE file and extracts COFF and Optional Header metadata."""
    p = Path(binary_path)
    if not p.is_file():
        return PeInfo(
            is_valid_pe=False,
            machine_code=0,
            machine_name="NONE",
            is_dll=False,
            is_executable=False,
            subsystem=0,
            subsystem_name="UNKNOWN",
            section_count=0,
            file_size_bytes=0,
            error_message=f"File not found: {p}",
        )

    data = p.read_bytes()
    file_size = len(data)

    if file_size < 64:
        return PeInfo(
            is_valid_pe=False,
            machine_code=0,
            machine_name="NONE",
            is_dll=False,
            is_executable=False,
            subsystem=0,
            subsystem_name="UNKNOWN",
            section_count=0,
            file_size_bytes=file_size,
            error_message="File too small for DOS header",
        )

    if data[:2] != IMAGE_DOS_SIGNATURE:
        return PeInfo(
            is_valid_pe=False,
            machine_code=0,
            machine_name="NONE",
            is_dll=False,
            is_executable=False,
            subsystem=0,
            subsystem_name="UNKNOWN",
            section_count=0,
            file_size_bytes=file_size,
            error_message=f"Invalid DOS signature: {data[:2]!r}",
        )

    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_offset + 24 > file_size:
        return PeInfo(
            is_valid_pe=False,
            machine_code=0,
            machine_name="NONE",
            is_dll=False,
            is_executable=False,
            subsystem=0,
            subsystem_name="UNKNOWN",
            section_count=0,
            file_size_bytes=file_size,
            error_message=f"Invalid PE offset 0x{pe_offset:X} beyond file size",
        )

    pe_sig = data[pe_offset : pe_offset + 4]
    if pe_sig != IMAGE_NT_SIGNATURE:
        return PeInfo(
            is_valid_pe=False,
            machine_code=0,
            machine_name="NONE",
            is_dll=False,
            is_executable=False,
            subsystem=0,
            subsystem_name="UNKNOWN",
            section_count=0,
            file_size_bytes=file_size,
            error_message=f"Invalid NT signature: {pe_sig!r}",
        )

    coff_offset = pe_offset + 4
    machine, sections, _, _, _, opt_size, chars = struct.unpack_from("<HHIIIHH", data, coff_offset)

    machine_name = {
        IMAGE_FILE_MACHINE_AMD64: "x86_64",
        IMAGE_FILE_MACHINE_ARM64: "arm64",
        IMAGE_FILE_MACHINE_I386: "i386",
    }.get(machine, f"0x{machine:04X}")

    is_dll = bool(chars & IMAGE_FILE_DLL)
    is_exe = bool(chars & IMAGE_FILE_EXECUTABLE_IMAGE)

    subsystem = 0
    subsystem_name = "UNKNOWN"
    if opt_size >= 70:
        opt_offset = coff_offset + 20
        # In PE32+ (64-bit), Subsystem is at offset 68
        subsystem = struct.unpack_from("<H", data, opt_offset + 68)[0]
        subsystem_name = {
            IMAGE_SUBSYSTEM_WINDOWS_GUI: "GUI",
            IMAGE_SUBSYSTEM_WINDOWS_CUI: "CONSOLE",
        }.get(subsystem, f"0x{subsystem:04X}")

    return PeInfo(
        is_valid_pe=True,
        machine_code=machine,
        machine_name=machine_name,
        is_dll=is_dll,
        is_executable=is_exe,
        subsystem=subsystem,
        subsystem_name=subsystem_name,
        section_count=sections,
        file_size_bytes=file_size,
    )


def is_pe_machine_x86_64(path: Path | str) -> bool:
    info = inspect_pe(path)
    return info.is_valid_pe and info.machine_code == IMAGE_FILE_MACHINE_AMD64


def is_pe_machine_arm64(path: Path | str) -> bool:
    info = inspect_pe(path)
    return info.is_valid_pe and info.machine_code == IMAGE_FILE_MACHINE_ARM64


def has_embedded_marker(binary_path: Path | str, markers: List[bytes]) -> bool:
    """Check if the binary file contains any of the given magic markers/footers."""
    p = Path(binary_path)
    if not p.is_file():
        return False
    data = p.read_bytes()
    return any(m in data for m in markers)
