#!/usr/bin/env python3
r"""Fix the intermittent "Access violation at address FFFB0593" Alt+F4 crash.

Root cause (confirmed via live-process attach + capstone, see
memory altf4-packet-dispatch-crash): the client's packet/command sub-dispatcher
at VA 0x0077C32C dispatches on a *decrypted* command char:

    0x0077C342  cmp eax, 0x7C            ; eax = dispatch_char - 0x41
    0x0077C345  ja  0x0077C6D2           ; -> default handler (a bare `ret`)
    0x0077C34B  mov al, [eax + 0x77C358] ; index byte-table  (valid only 0..25 = A..Z)
    0x0077C351  jmp [eax*4 + 0x77C3D5]   ; handler jump table (only 29 entries, 0x00..0x1C)

The bounds check allows indices 0..124, but the index/jump tables are only valid
for A..Z. On Alt+F4 a partial packet decrypts to a stray char (observed 's'),
indexing past the table -> a bogus case (0xB9) -> jump-table read of code bytes
(0xFFFB0593) -> wild jmp -> crash.

The fix tightens the bound so any out-of-table char takes the existing safe
`ja default` (-> `ret`, i.e. ignore the packet), exactly the intended behaviour
for unhandled commands:

    cmp eax, 0x7C   ->   cmp eax, 0x19   (valid letter indices are 0..25 = 0x19)

One byte (the immediate at VA 0x0077C344: 0x7C -> 0x19). File size is unchanged;
only the SHA-256 changes, so client.toml [fingerprint].sha256, manifest.json, and
ARCANE_AUTHORIZED_CLIENT_HASHES must be updated and the SDK rebuilt afterwards.
The client has DYNAMICBASE off (always 0x00400000), so the VA is stable. This
patch stacks on any other exe patches (it is gated on the local instruction bytes,
not a whole-file hash).

Usage:
    python scripts/patch_packet_dispatch_crash_exe.py [--exe C:\Arcane\NostaleClientX.exe]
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

# `cmp eax, 0x7C ; ja rel32` at the dispatcher bounds check.
GATE_VA = 0x0077C342
EXPECT_ORIG = bytes.fromhex("83f87c0f87")   # cmp eax,0x7C ; ja ...
EXPECT_PATCHED = bytes.fromhex("83f8190f87")  # cmp eax,0x19 ; ja ...
IMM_OFFSET = 2  # the 0x7C immediate is the 3rd byte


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


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    ap.add_argument("--no-backup", action="store_true")
    ap.add_argument("--revert", action="store_true", help="restore the original byte")
    args = ap.parse_args()

    exe: Path = args.exe
    if not exe.is_file():
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    data = bytearray(exe.read_bytes())
    before = sha256_hex(data)
    gate_off = va_to_file_off(data, GATE_VA)
    imm_off = gate_off + IMM_OFFSET
    cur = bytes(data[gate_off:gate_off + 5])
    print(f"target      : {exe}")
    print(f"size        : {len(data)} bytes")
    print(f"sha256      : {before}")
    print(f"gate offset : 0x{gate_off:08X}  bytes={cur.hex()}  (imm @ 0x{imm_off:08X})")

    if args.revert:
        if cur != EXPECT_PATCHED:
            print("Not patched (or already reverted); nothing to do.")
            return 0
        data[imm_off] = 0x7C
        exe.write_bytes(data)
        print(f"REVERTED. new sha256={sha256_hex(data)}")
        return 0

    if cur == EXPECT_PATCHED:
        print("Already patched; nothing to do (idempotent).")
        return 0

    if cur != EXPECT_ORIG:
        print(
            f"ERROR: refusing to patch -- bytes at gate != {EXPECT_ORIG.hex()} "
            f"(got {cur.hex()}). Wrong client/offset.",
            file=sys.stderr,
        )
        return 3

    if not args.no_backup:
        bak = exe.with_suffix(exe.suffix + ".predispatchfix.bak")
        if not bak.exists():
            shutil.copy2(exe, bak)
            print(f"backup      : {bak}")
        else:
            print(f"backup      : {bak} (already exists, kept)")

    data[imm_off] = 0x19
    if len(data) != exe.stat().st_size:
        print("ERROR: size changed unexpectedly", file=sys.stderr)
        return 4
    exe.write_bytes(data)
    after = sha256_hex(data)
    print("PATCHED.")
    print(f"  imm @ file 0x{imm_off:08X}: 0x7C -> 0x19  (cmp eax,0x7C -> cmp eax,0x19)")
    print(f"  new sha256 = {after}")
    print("  NEXT: update client.toml [fingerprint].sha256, manifest.json DLL hash,")
    print("        ARCANE_AUTHORIZED_CLIENT_HASHES (.env), rebuild + redeploy the SDK DLL.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
