#!/usr/bin/env python3
"""Limit the client Progress Book catalog scan to the Arcane rows.

Ghidra root cause:
  FUN_005d1be0 builds Progress Book rows by scanning quest ids 9250..9299:
    mov esi, 0x2422
    ...
    inc esi
    cmp esi, 0x2454
    jnz ...

The stock range leaks unrelated quest.dat rows if those ids exist in the client
data table. Arcane only wants two rows, 9250 and 9251, so the loop end must be
9252 (0x2424). This patch changes only that immediate value. File size and code
layout stay unchanged.
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
import sys
from pathlib import Path

DEFAULT_EXE = Path(r"C:\Arcane\Arcane.exe")

PATCH_VA = 0x005D1C36
ORIG = bytes.fromhex("81fe54240000")     # cmp esi,0x2454
PATCHED = bytes.fromhex("81fe24240000")  # cmp esi,0x2424


def _u16(data: bytes, offset: int) -> int:
    return struct.unpack_from("<H", data, offset)[0]


def _u32(data: bytes, offset: int) -> int:
    return struct.unpack_from("<I", data, offset)[0]


def va_to_file_off(data: bytes, va: int) -> int:
    pe_offset = _u32(data, 0x3C)
    coff = pe_offset + 4
    section_count = _u16(data, coff + 2)
    optional_header_size = _u16(data, coff + 16)
    optional_header = coff + 20
    image_base = _u32(data, optional_header + 28)
    section_offset = optional_header + optional_header_size
    rva = va - image_base

    for index in range(section_count):
        offset = section_offset + index * 40
        virtual_size, virtual_address, raw_size, raw_ptr = struct.unpack_from("<IIII", data, offset + 8)
        if virtual_address <= rva < virtual_address + max(virtual_size, raw_size):
            return raw_ptr + (rva - virtual_address)

    raise ValueError(f"VA 0x{va:08X} is not inside a PE section")


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest().upper()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    parser.add_argument("--no-backup", action="store_true")
    parser.add_argument("--revert", action="store_true")
    args = parser.parse_args()

    if not args.exe.is_file():
        print(f"ERROR: client executable not found: {args.exe}", file=sys.stderr)
        return 2

    data = bytearray(args.exe.read_bytes())
    patch_off = va_to_file_off(data, PATCH_VA)
    current = bytes(data[patch_off:patch_off + len(ORIG)])

    print(f"target : {args.exe}")
    print(f"size   : {len(data)} bytes")
    print(f"sha256 : {sha256_hex(data)}")
    print(f"patch  : VA 0x{PATCH_VA:08X} file 0x{patch_off:08X} bytes={current.hex()}")

    if args.revert:
        if current == ORIG:
            print("Already reverted; nothing to do.")
            return 0
        if current != PATCHED:
            print(f"ERROR: unexpected bytes at patch site: {current.hex()}", file=sys.stderr)
            return 3
        data[patch_off:patch_off + len(PATCHED)] = ORIG
        args.exe.write_bytes(data)
        print(f"REVERTED. new sha256={sha256_hex(data)}")
        return 0

    if current == PATCHED:
        print("Already patched; nothing to do.")
        return 0
    if current != ORIG:
        print(f"ERROR: unexpected bytes at patch site: {current.hex()}", file=sys.stderr)
        return 3

    if not args.no_backup:
        backup = args.exe.with_suffix(args.exe.suffix + ".preprogressbook.bak")
        if not backup.exists():
            shutil.copy2(args.exe, backup)
            print(f"backup : {backup}")
        else:
            print(f"backup : {backup} (already exists, kept)")

    before_len = len(data)
    data[patch_off:patch_off + len(ORIG)] = PATCHED
    if len(data) != before_len:
        print("ERROR: size changed unexpectedly", file=sys.stderr)
        return 4

    args.exe.write_bytes(data)
    print("PATCHED.")
    print(f"  new sha256 = {sha256_hex(data)}")
    print("  NEXT: update manifests/client.toml fingerprint, rebuild SDK, deploy SDK DLLs, and refresh launcher manifest.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
