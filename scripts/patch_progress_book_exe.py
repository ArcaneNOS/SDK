#!/usr/bin/env python3
"""Limit the client Progress Book catalog scan to the Arcane rows.

Ghidra root cause:
  FUN_005cce6c is the Progress Book form constructor. Near the end it allocates
  the backing lists at form+0xcf4/form+0xcf8 and calls FUN_005d1be0 once.

  FUN_005d1be0 builds Progress Book rows by scanning quest ids 9250..9299:
    005D1BE8  mov esi, 0x2422
    ...
    005D1C35  inc esi
    005D1C36  cmp esi, 0x2454
    005D1C3C  jnz 0x005d1bed

The stock range leaks unrelated quest.dat rows if those ids exist in the client
data table. Arcane only wants rows 9250 and 9251, so the constructor scan end
must be 9252 (0x2424). This changes only the compare immediate.

The protected client also has a startup gate disguised as:
  "Error Language Mode.Restart Client -1 0"

That gate is:
  004EB716  cmp ebx,eax
  004EB718  je 0x004eb775

Changing the executable hash without making the success branch unconditional
causes players to fail at the login screen before the SDK can do anything. The
gate patch changes the existing short JE to a short JMP. Both edits are static,
file-size-preserving, and happen before runtime UI interaction.
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
import sys
from dataclasses import dataclass
from pathlib import Path


DEFAULT_EXE = Path(r"C:\Arcane\Arcane.exe")

PROGRESS_BOOK_BOUND_VA = 0x005D1C36
PROGRESS_BOOK_ORIG = bytes.fromhex("81fe54240000")     # cmp esi,0x2454
PROGRESS_BOOK_PATCHED = bytes.fromhex("81fe24240000")  # cmp esi,0x2424

LANGUAGE_MODE_CMP_VA = 0x004EB716
LANGUAGE_MODE_CMP_ORIG = bytes.fromhex("3bd8")         # cmp ebx,eax
LANGUAGE_MODE_GATE_VA = 0x004EB718
LANGUAGE_MODE_GATE_ORIG = bytes.fromhex("745b")        # je 0x004eb775
LANGUAGE_MODE_GATE_PATCHED = bytes.fromhex("eb5b")     # jmp 0x004eb775


@dataclass(frozen=True)
class PatchSite:
    name: str
    va: int
    orig: bytes
    patched: bytes


PATCH_SITES = (
    PatchSite(
        "progress-book constructor bound",
        PROGRESS_BOOK_BOUND_VA,
        PROGRESS_BOOK_ORIG,
        PROGRESS_BOOK_PATCHED,
    ),
    PatchSite(
        "startup language/tamper gate",
        LANGUAGE_MODE_GATE_VA,
        LANGUAGE_MODE_GATE_ORIG,
        LANGUAGE_MODE_GATE_PATCHED,
    ),
)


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


def _site_bytes(data: bytes, site: PatchSite) -> bytes:
    offset = va_to_file_off(data, site.va)
    return bytes(data[offset:offset + len(site.orig)])


def _patch_site(data: bytearray, site: PatchSite) -> bool:
    offset = va_to_file_off(data, site.va)
    current = bytes(data[offset:offset + len(site.orig)])
    if current == site.patched:
        return False
    if current != site.orig:
        raise RuntimeError(
            f"{site.name} mismatch at VA 0x{site.va:08X}: expected {site.orig.hex()}, got {current.hex()}"
        )
    data[offset:offset + len(site.orig)] = site.patched
    return True


def _revert_site(data: bytearray, site: PatchSite) -> bool:
    offset = va_to_file_off(data, site.va)
    current = bytes(data[offset:offset + len(site.orig)])
    if current == site.orig:
        return False
    if current != site.patched:
        raise RuntimeError(
            f"{site.name} mismatch at VA 0x{site.va:08X}: expected {site.patched.hex()}, got {current.hex()}"
        )
    data[offset:offset + len(site.orig)] = site.orig
    return True


def _validate_language_cmp(data: bytes) -> None:
    offset = va_to_file_off(data, LANGUAGE_MODE_CMP_VA)
    current = bytes(data[offset:offset + len(LANGUAGE_MODE_CMP_ORIG)])
    if current != LANGUAGE_MODE_CMP_ORIG:
        raise RuntimeError(
            f"startup gate cmp mismatch at VA 0x{LANGUAGE_MODE_CMP_VA:08X}: "
            f"expected {LANGUAGE_MODE_CMP_ORIG.hex()}, got {current.hex()}"
        )


def patch_exe(exe: Path, *, backup: bool = True) -> tuple[str, bool]:
    if not exe.is_file():
        raise FileNotFoundError(exe)

    data = bytearray(exe.read_bytes())
    _validate_language_cmp(data)
    before_len = len(data)
    changed = False

    for site in PATCH_SITES:
        changed |= _patch_site(data, site)

    if not changed:
        return sha256_hex(data), False

    if len(data) != before_len:
        raise RuntimeError("size changed unexpectedly")

    if backup:
        backup_path = exe.with_suffix(exe.suffix + ".preprogressbook.bak")
        if not backup_path.exists():
            shutil.copy2(exe, backup_path)

    exe.write_bytes(data)
    return sha256_hex(data), True


def revert_exe(exe: Path) -> tuple[str, bool]:
    if not exe.is_file():
        raise FileNotFoundError(exe)

    data = bytearray(exe.read_bytes())
    before_len = len(data)
    changed = False

    for site in reversed(PATCH_SITES):
        changed |= _revert_site(data, site)

    if len(data) != before_len:
        raise RuntimeError("size changed unexpectedly")

    if changed:
        exe.write_bytes(data)
    return sha256_hex(data), changed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    parser.add_argument("--no-backup", action="store_true")
    parser.add_argument("--revert", action="store_true")
    args = parser.parse_args()

    try:
        if not args.exe.is_file():
            print(f"ERROR: client executable not found: {args.exe}", file=sys.stderr)
            return 2

        data = args.exe.read_bytes()
        print(f"target : {args.exe}")
        print(f"size   : {len(data)} bytes")
        print(f"sha256 : {sha256_hex(data)}")
        for site in PATCH_SITES:
            patch_off = va_to_file_off(data, site.va)
            print(
                f"patch  : {site.name} VA 0x{site.va:08X} "
                f"file 0x{patch_off:08X} bytes={_site_bytes(data, site).hex()}"
            )

        if args.revert:
            digest, changed = revert_exe(args.exe)
            print("REVERTED." if changed else "Already reverted; nothing to do.")
            print(f"  new sha256 = {digest}")
            return 0

        digest, changed = patch_exe(args.exe, backup=not args.no_backup)
        print("PATCHED." if changed else "Already patched; nothing to do.")
        print(f"  new sha256 = {digest}")
        print("  NEXT: update manifests/client.toml fingerprint, rebuild SDK, deploy SDK DLLs,")
        print("        update LoginServer authorized hash, and refresh launcher manifest.")
        return 0
    except Exception as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
