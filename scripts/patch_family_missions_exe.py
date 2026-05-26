#!/usr/bin/env python3
"""Statically patch the NosTale client to hide hardcore-raid and Celestial Spire
catacomb rows from the Family Missions AND Family Achievements windows.

Both lists are built from the shared family catalog (vnums 9000-9199, sorted,
looked up via FUN_004d551c). Each catalog defn has: vnum @[0], mission/achievement
flag @[0xC] (0=mission, 1=achievement), category @[0xE], sub-type @[0x10],
required level @[0x14]. Discriminators (verified from a live catalog dump):
  * hardcore raid missions   : flag=0, e(0xE)=1, sub(0x10)=9  (+sub 10/11/12 boss)
  * catacomb missions        : flag=0, e=2                     (+e=1 sub 13/14)
  * hardcore/catacomb achiev. : flag=1, e>=3 (client-only vnums 9115-9135,
                                9147-9166, 9175-9182; server-legit are e<=2)

Two in-place x86 detours (file size unchanged), each into zeroed CODE slack:

  MISSIONS  -- gate the row builder FUN_00648770 by mission vnum. Hook the
  `mov eax,[0x0078D924]` at VA 0x006487DE into a cave @ 0x00576C88 that skips
  the loop body (-> 0x006488CB) when DX (vnum) is in the hardcore (9092-9129,
  9146) or catacomb (9167-9188) ranges.

  ACHIEVEMENTS -- gate the achievements population FUN_00649490. Hook the
  `cmp word[ebx+0xC],1` at VA 0x006494B4 into a cave @ 0x0077C372 that keeps the
  entry only when flag==1 AND category(e) < 3, else jumps to the loop-continue
  (-> 0x00649512), dropping every hardcore/catacomb achievement.

The client has DYNAMICBASE off (base 0x00400000), so addresses are stable. Only
the SHA-256 changes -> regenerate the SDK manifest FINGERPRINT (do NOT regenerate
symbols) and rebuild + redeploy. Composes with the login-language patch.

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
from dataclasses import dataclass
from pathlib import Path

DEFAULT_EXE = Path(r"C:\Arcane\NostaleClientX.exe")


@dataclass(frozen=True)
class Detour:
    name: str
    hook_va: int
    hook_orig: bytes
    hook_patched: bytes
    cave_va: int
    cave_file_off: int
    cave_blob: bytes


DETOURS = [
    # MISSIONS: FUN_00648770 row builder, vnum gate. Skips (hides) family-mission
    # rows by vnum. Hidden set: 9007 (Chicken King), 9079-9129 (extra boss raids
    # 9079-9091 + hardcore 9092-9129), 9146 (hardcore), 9167-9190 (catacomb
    # 9167-9188 + Nezarun/Crusher Nezarun 9189-9190). Kept: Cuby/Ginseng/Castra/
    # Giant Spider/Giant Slade/Robber Gang/Kertos/Valakus/Grenigas 9008-9016,
    # plus rainbow/instant/act4 missions.
    #   cmp dx,9007; je skip; cmp dx,9079; jb keep; cmp dx,9129; jbe skip;
    #   cmp dx,9146; je skip; cmp dx,9167; jb keep; cmp dx,9190; jbe skip;
    #   keep: mov eax,[0x78d924]; jmp 0x6487e3; skip: jmp 0x6488cb
    #   (verified with capstone)
    Detour(
        name="missions",
        hook_va=0x006487DE,
        hook_orig=bytes.fromhex("a124d97800"),       # mov eax,[0x0078d924]
        hook_patched=bytes.fromhex("e9a5e4f2ff"),    # jmp 0x00576c88
        cave_va=0x00576C88,
        cave_file_off=0x00176088,
        cave_blob=bytes.fromhex(
            "6681fa2f23742d6681fa7723721c6681faa923761f6681faba2374186681facf23"
            "72076681fae623760aa124d97800e9271b0d00e90a1c0d00"
        ),
    ),
    # ACHIEVEMENTS: FUN_00649490 population. Keep an entry only if it is an
    # achievement (flag==1) AND category e(0xE) < 3 (drop e>=3 = client-only
    # hardcore/catacomb achievements 9115-9135/9147-9166/9175-9182) AND its vnum
    # is NOT in 9136-9145 (the "Family Level 21-30 Unlocked" achievements, which
    # are above the level-20 cap). Else jmp the loop-continue 0x649512.
    Detour(
        name="achievements",
        hook_va=0x006494B4,
        hook_orig=bytes.fromhex("66837b0c01"),        # cmp word[ebx+0xc],1
        hook_patched=bytes.fromhex("e9b92e1300"),     # jmp 0x0077c372
        cave_va=0x0077C372,
        cave_file_off=0x0037B772,
        # cmp[ebx+0xc],1; jnz skip; cmp[ebx+0xe],3; jge skip;
        # cmp word[ebx],9136; jl add; cmp word[ebx],9145; jle skip;
        # add: jmp 0x6494bb ; skip: jmp 0x649512
        cave_blob=bytes.fromhex(
            "66837b0c01751a66837b0e037d1366813bb0237c0766813bb9237e05"
            "e928d1ecffe97ad1ecff"
        ),
    ),
]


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


def hook_off(data: bytes, d: Detour) -> int:
    return va_to_file_off(data, d.hook_va)


def is_applied(data: bytes, d: Detour) -> bool:
    ho = hook_off(data, d)
    return (
        data[ho:ho + len(d.hook_patched)] == d.hook_patched
        and data[d.cave_file_off:d.cave_file_off + len(d.cave_blob)] == d.cave_blob
    )


def apply_one(data: bytearray, d: Detour) -> None:
    ho = hook_off(data, d)
    data[d.cave_file_off:d.cave_file_off + len(d.cave_blob)] = d.cave_blob
    data[ho:ho + len(d.hook_patched)] = d.hook_patched


def revert_one(data: bytearray, d: Detour) -> None:
    ho = hook_off(data, d)
    data[ho:ho + len(d.hook_orig)] = d.hook_orig
    data[d.cave_file_off:d.cave_file_off + len(d.cave_blob)] = b"\x00" * len(d.cave_blob)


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
    print(f"target : {exe}")
    print(f"size   : {len(data)} bytes")
    print(f"sha256 : {sha256_hex(data)}")
    for d in DETOURS:
        ho = hook_off(data, d)
        print(f"  {d.name:12} hook @0x{ho:08X} = {data[ho:ho + len(d.hook_patched)].hex()}")

    if args.revert:
        changed = False
        for d in DETOURS:
            if is_applied(data, d):
                revert_one(data, d); changed = True
        if not changed:
            print("Not patched (or already reverted); nothing to do.")
            return 0
        exe.write_bytes(data)
        print(f"REVERTED. new sha256={sha256_hex(data)}")
        return 0

    if all(is_applied(data, d) for d in DETOURS):
        print("Already patched; nothing to do (idempotent).")
        return 0

    # Sanity-gate before mutating each not-yet-applied detour.
    problems = []
    for d in DETOURS:
        if is_applied(data, d):
            continue
        ho = hook_off(data, d)
        if data[ho:ho + len(d.hook_orig)] != d.hook_orig:
            problems.append(f"{d.name}: hook bytes != {d.hook_orig.hex()} (got {data[ho:ho + len(d.hook_orig)].hex()})")
        if any(data[d.cave_file_off:d.cave_file_off + len(d.cave_blob)]):
            problems.append(f"{d.name}: cave slack region is not zero")
    if problems:
        print("ERROR: refusing to patch -- unexpected client:", file=sys.stderr)
        for p in problems:
            print(f"  - {p}", file=sys.stderr)
        return 3

    if not args.no_backup:
        bak = exe.with_suffix(exe.suffix + ".prefammissions.bak")
        if not bak.exists():
            shutil.copy2(exe, bak); print(f"backup : {bak}")
        else:
            print(f"backup : {bak} (already exists, kept)")

    orig_len = len(data)
    for d in DETOURS:
        if not is_applied(data, d):
            apply_one(data, d)
    if len(data) != orig_len:
        print("ERROR: size changed unexpectedly", file=sys.stderr)
        return 4
    exe.write_bytes(data)
    print("PATCHED (missions + achievements).")
    print(f"  new sha256 = {sha256_hex(data)}")
    print("  NEXT: update the SDK manifest [fingerprint].sha256 (do NOT regenerate symbols),")
    print("        then rebuild + redeploy the SDK, and refresh manifest.json + LoginServer hash.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
