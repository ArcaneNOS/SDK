#!/usr/bin/env python3
"""Patch the static NosTale client login/channel host string.

Ghidra evidence for the target client:
  FUN_004eade8 -> FUN_004ead14 -> FUN_004dabec -> inet_addr(host)
  FUN_004dac14 then writes that IPv4 value into sockaddr and calls connect().

The host array pointer at VA 0x0078E69C points to entries that all reference
the same C string at VA 0x004B45E4 in the Arcane client. This script changes
that string in-place. The replacement must fit in the old string slot.
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
from pathlib import Path


DEFAULT_EXE = Path(r"C:\Arcane\NostaleClientX.exe")
HOST_STRING_VA = 0x004B45E4
DEFAULT_HOST = "127.0.0.1"


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest().lower()


def va_to_file_offset(data: bytes, va: int) -> int:
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    number_of_sections = struct.unpack_from("<H", data, e_lfanew + 6)[0]
    optional_header_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
    optional_header = e_lfanew + 24
    image_base = struct.unpack_from("<I", data, optional_header + 28)[0]
    section_table = optional_header + optional_header_size
    rva = va - image_base

    for index in range(number_of_sections):
        section = section_table + index * 40
        virtual_size, virtual_address, raw_size, raw_ptr = struct.unpack_from(
            "<IIII", data, section + 8
        )
        span = max(virtual_size, raw_size)
        if virtual_address <= rva < virtual_address + span:
            return raw_ptr + (rva - virtual_address)

    raise ValueError(f"VA 0x{va:08X} is not inside a PE section")


def read_c_string(data: bytes, offset: int, max_len: int = 64) -> bytes:
    end = data.find(b"\0", offset, offset + max_len)
    if end < 0:
        end = offset + max_len
    return data[offset:end]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    parser.add_argument("--host", default=DEFAULT_HOST)
    parser.add_argument("--no-backup", action="store_true")
    args = parser.parse_args()

    exe = args.exe
    if not exe.is_file():
        raise SystemExit(f"Missing executable: {exe}")

    data = bytearray(exe.read_bytes())
    offset = va_to_file_offset(data, HOST_STRING_VA)
    old = read_c_string(data, offset)
    new = args.host.encode("ascii")
    if not old:
        raise SystemExit(f"No existing C string at VA 0x{HOST_STRING_VA:08X}")
    if len(new) > len(old):
        raise SystemExit(
            f"Replacement host {args.host!r} is longer than existing slot {old!r}"
        )

    before = sha256_hex(data)
    if old == new:
        print(f"target : {exe}")
        print(f"host   : {args.host} already patched")
        print(f"sha256 : {before}")
        return 0

    if not args.no_backup:
        backup = exe.with_suffix(exe.suffix + f".before-host-{before[:12]}.bak")
        if not backup.exists():
            shutil.copy2(exe, backup)
            print(f"backup : {backup}")

    data[offset : offset + len(old)] = new + (b"\0" * (len(old) - len(new)))
    exe.write_bytes(data)
    after = sha256_hex(data)

    print(f"target : {exe}")
    print(f"va     : 0x{HOST_STRING_VA:08X}")
    print(f"offset : 0x{offset:08X}")
    print(f"old    : {old.decode('ascii', errors='replace')}")
    print(f"new    : {args.host}")
    print(f"before : {before}")
    print(f"after  : {after}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
