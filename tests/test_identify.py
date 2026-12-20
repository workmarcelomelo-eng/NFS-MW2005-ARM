import hashlib
import os
import struct
import subprocess
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "lift"))

from identify import identify  # noqa: E402


def make_fixture_pe(build_string: bytes = b"Oct 19 2005 12:00:00") -> bytes:
    """Build a minimal synthetic PE32 image (one .text section). Not the game."""
    e_lfanew = 0x80
    dos = bytearray(0x80)
    dos[0:2] = b"MZ"
    struct.pack_into("<I", dos, 0x3C, e_lfanew)

    coff = struct.pack(
        "<HHIIIHH",
        0x14C,        # Machine: i386
        1,            # NumberOfSections
        0x4B5A6C80,   # TimeDateStamp (arbitrary, fixed)
        0, 0,         # PointerToSymbolTable, NumberOfSymbols
        0xE0,         # SizeOfOptionalHeader
        0x0102,       # Characteristics
    )
    opt = bytearray(0xE0)
    struct.pack_into("<H", opt, 0, 0x10B)          # Magic PE32
    struct.pack_into("<I", opt, 16, 0x1000)        # AddressOfEntryPoint
    struct.pack_into("<I", opt, 28, 0x400000)      # ImageBase
    struct.pack_into("<I", opt, 32, 0x1000)        # SectionAlignment
    struct.pack_into("<I", opt, 36, 0x200)         # FileAlignment
    struct.pack_into("<I", opt, 56, 0x2000)        # SizeOfImage
    struct.pack_into("<I", opt, 60, 0x200)         # SizeOfHeaders
    struct.pack_into("<I", opt, 92, 0)             # NumberOfRvaAndSizes
    # NumberOfRvaAndSizes is at offset 92 in PE32; data directories follow.

    sect = bytearray(40)
    sect[0:8] = b".text\x00\x00\x00"
    struct.pack_into("<I", sect, 8, 0x100)         # VirtualSize
    struct.pack_into("<I", sect, 12, 0x1000)       # VirtualAddress
    struct.pack_into("<I", sect, 16, 0x200)        # SizeOfRawData
    struct.pack_into("<I", sect, 20, 0x200)        # PointerToRawData
    struct.pack_into("<I", sect, 36, 0x60000020)   # code, exec, read

    body = bytearray(0x200)
    body[0x10:0x10 + len(build_string)] = build_string

    headers = bytes(dos) + b"PE\x00\x00" + coff + bytes(opt) + bytes(sect)
    headers = headers.ljust(0x200, b"\x00")
    return headers + bytes(body)


def test_identify_reports_sha1_and_sections(tmp_path):
    p = tmp_path / "speed.exe"
    p.write_bytes(make_fixture_pe())
    info = identify(str(p))
    assert info["sha1"] == hashlib.sha1(p.read_bytes()).hexdigest()
    assert ".text" in info["sections"]
    assert info["size"] == p.stat().st_size
    assert info["build_string"] == "Oct 19 2005"
    assert info["supported"] is True
    assert info["pe_timestamp"] == 0x4B5A6C80


def test_identify_unknown_build_is_not_supported(tmp_path):
    p = tmp_path / "other.exe"
    p.write_bytes(make_fixture_pe(build_string=b"Jan 02 2003 08:00:00"))
    info = identify(str(p))
    assert info["build_string"] == "Jan 02 2003"
    assert info["supported"] is False


def test_identify_prefers_build_date_after_BUILDDATE_marker(tmp_path):
    # An unrelated date string appears first, as in the real speed.exe (Nov 21 2005).
    p = tmp_path / "speed.exe"
    p.write_bytes(make_fixture_pe(
        build_string=b"Nov 21 2005\x00BUILDDATE\x00\x00\x00Oct 19 2005\x00"))
    info = identify(str(p))
    assert info["build_string"] == "Oct 19 2005"
    assert info["supported"] is True
    assert info["build_string_candidates"] == ["Nov 21 2005", "Oct 19 2005"]


def test_identify_rejects_non_pe(tmp_path):
    p = tmp_path / "junk.bin"
    p.write_bytes(b"not a pe file" * 10)
    with pytest.raises(ValueError):
        identify(str(p))
