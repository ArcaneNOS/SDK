#!/usr/bin/env python3
"""Statically patch the NosTale client to hide hardcore-raid and Celestial Spire
catacomb rows from the Family Missions window.

The family-mission window's row builder is ``FUN_00648770``: it iterates the
family mission list (``form+0x110``), reads each entry's mission vnum
(``mov dx, word[entry]`` at VA 0x6487DB), and -- filtered by the selected tab --
calls the single "add row" sink ``FUN_00649368``. Gating by vnum at this one
loop removes the targeted rows on every tab regardless of how the list was
filled. (Server-side these missions are already inert; this is the client-side
display removal.)

This installs a small x86-32 detour into the zeroed CODE slack at VA 0x00576C88
(94 bytes of unreferenced CODE slack) and redirects the
``mov eax,[0x0078D924]`` at the loop body (VA 0x006487DE, exactly 5 bytes) into
the cave. The cave range-checks the vnum in DX and jumps to the loop-continue
(0x006488CB) for the targeted missions, otherwise runs the displaced instruction
and returns to 0x006487E3.

Targeted vnum ranges (from srcs/WingsAPI.Game/Families/FamilyMissionVnums.cs):
  * hardcore raids   9092-9129 (0x2384-0x23A9) and 9146 (0x23BA)
  * Celestial Spire catacombs 9167-9188 (0x23CF-0x23E4)
Kept: Nezarun/Crusher Nezarun (9189/9190) and all normal raids/missions.

The patch is in-place (file size unchanged); only the SHA-256 changes, so the
SDK manifest must be regenerated afterwards (refresh-client-manifest.ps1 /
generate_client_manifest.py) and the SDK rebuilt + redeployed. The client has
DYNAMICBASE off and always loads at 0x00400000, so the cave's absolute addresses
are stable. This patch touches a different region than the login-language patch
(scripts/patch_login_language_exe.py) and composes with it in either order.

Usage:
    python scripts/patch_family_missions_exe.py [--exe C:\\Arcane\\NostaleClientX.exe]
                                                [--no-backup] [--revert]
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
import sys
from pathlib import Path

DEFAULT_EXE = Path(r"C:\Arcane\NostaleClientX.exe")

# Detour site: the `mov eax,[0x0078D924]` at the family-mission loop body (VA 0x006487DE).
HOOK_VA = 0x006487DE
HOOK_ORIG = bytes.fromhex("a124d97800")        # mov eax,[0x0078d924]
HOOK_PATCHED = bytes.fromhex("e9a5e4f2ff")     # jmp 0x00576c88 (the cave)

# Code cave: VA 0x00576C88 == file offset 0x00176088 (in 94 bytes of unreferenced CODE slack).
CAVE_VA = 0x00576C88
CAVE_FILE_OFF = 0x00176088
# cmp dx,9092; jb keep; cmp dx,9129; jbe skip; cmp dx,9146; je skip;
# cmp dx,9167; jb keep; cmp dx,9188; jbe skip;
# keep: mov eax,[0x0078d924]; jmp 0x006487e3 ; skip: jmp 0x006488cb (loop-continue)
CAVE_BLOB = bytes.fromhex(
    "6681fa8423721c6681faa923761f6681faba2374186681facf2372076681fae4"
    "23760aa124d97800e92e1b0d00e9111c0d00"
)
assert len(CAVE_BLOB) == 0x32, len(CAVE_BLOB)


def va_to_file_off(data: bytes, va: int) -> int:
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    coff = e_lfanew + 4
    num_sections, = struct.unpack_from("<H", data, coff + 2)
    opt_size, = struct.unpack_from("<H", data, coff + 16)
    image_base = struct.unpack_from("<I", data, coff + 20 + 28)[0]
    sec_off = coff + 20 + opt_size
    rva = va - image_base
    for i in range(num_sections):
        b = sec_off + i * 40
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, b + 8)
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            return rawptr + (rva - vaddr)
    raise ValueError(f"VA 0x{va:08X} not in any section")


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest().upper()


def is_patched(data: bytes, hook_off: int) -> bool:
    return (
        data[hook_off:hook_off + 5] == HOOK_PATCHED
        and data[CAVE_FILE_OFF:CAVE_FILE_OFF + len(CAVE_BLOB)] == CAVE_BLOB
    )


def apply_patch(data: bytearray, hook_off: int) -> None:
    data[CAVE_FILE_OFF:CAVE_FILE_OFF + len(CAVE_BLOB)] = CAVE_BLOB
    data[hook_off:hook_off + 5] = HOOK_PATCHED


def revert_patch(data: bytearray, hook_off: int) -> None:
    data[hook_off:hook_off + 5] = HOOK_ORIG
    data[CAVE_FILE_OFF:CAVE_FILE_OFF + len(CAVE_BLOB)] = b"\x00" * len(CAVE_BLOB)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    ap.add_argument("--no-backup", action="store_true")
    ap.add_argument("--revert", action="store_true", help="restore the original bytes")
    args = ap.parse_args()

    exe: Path = args.exe
    if not exe.is_file():
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    data = bytearray(exe.read_bytes())
    before = sha256_hex(data)
    hook_off = va_to_file_off(data, HOOK_VA)
    print(f"target      : {exe}")
    print(f"size        : {len(data)} bytes")
    print(f"sha256      : {before}")
    print(f"hook offset : 0x{hook_off:08X}  bytes={data[hook_off:hook_off + 5].hex()}")

    if args.revert:
        if not is_patched(data, hook_off):
            print("Not patched (or already reverted); nothing to do.")
            return 0
        revert_patch(data, hook_off)
        exe.write_bytes(data)
        print(f"REVERTED. new sha256={sha256_hex(data)}")
        return 0

    if is_patched(data, hook_off):
        print("Already patched; nothing to do (idempotent).")
        return 0

    # Sanity-gate before mutating: detour site must be the untouched instruction
    # and the cave must be empty slack (composable with the login-language patch).
    problems = []
    if data[hook_off:hook_off + 5] != HOOK_ORIG:
        problems.append(f"hook bytes != {HOOK_ORIG.hex()} (got {data[hook_off:hook_off + 5].hex()})")
    slack = data[CAVE_FILE_OFF:CAVE_FILE_OFF + len(CAVE_BLOB)]
    if any(slack):
        problems.append("cave slack region is not zero")
    if problems:
        print("ERROR: refusing to patch -- unexpected client:", file=sys.stderr)
        for p in problems:
            print(f"  - {p}", file=sys.stderr)
        return 3

    if not args.no_backup:
        bak = exe.with_suffix(exe.suffix + ".prefammissions.bak")
        if not bak.exists():
            shutil.copy2(exe, bak)
            print(f"backup      : {bak}")
        else:
            print(f"backup      : {bak} (already exists, kept)")

    apply_patch(data, hook_off)
    if len(data) != len(exe.read_bytes()):
        print("ERROR: size changed unexpectedly", file=sys.stderr)
        return 4
    exe.write_bytes(data)
    print("PATCHED.")
    print(f"  cave @ file 0x{CAVE_FILE_OFF:08X} (VA 0x{CAVE_VA:08X}), {len(CAVE_BLOB)} bytes")
    print(f"  hook @ file 0x{hook_off:08X}: {HOOK_ORIG.hex()} -> {HOOK_PATCHED.hex()}")
    print(f"  new sha256 = {sha256_hex(data)}")
    print("  NEXT: regenerate the SDK manifest for this exe, then rebuild + redeploy the SDK.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
