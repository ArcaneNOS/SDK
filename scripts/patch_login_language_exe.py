#!/usr/bin/env python3
"""Statically patch the NosTale client to remove the login language selector.

This bakes the behaviour of the SDK's runtime ``LoginLayoutBindings`` (see
``crates/arcane-sdk-bindings/src/ui.rs``) directly into the client executable so
the SDK no longer has to do it at runtime.

It installs a small x86-32 code cave into the zeroed slack at the end of the
client's CODE section and hooks the tail of ``TNTNewServerSelectWidget2.Create``
(FUN_007769cc, at the ``call FUN_007799f8`` site ``0x00777B8F``). After the
original call runs, the cave:

  * hides + zero-sizes the 12 "language" child slots [0,1,2,3,13..20], and
  * recenters the 22 server/channel child slots [4..12,21..33] using the live
    widget borders (anchor slots [0,4,5]) -- identical maths to the SDK.

The patch is in-place (file size is unchanged); only the SHA-256 changes, so the
SDK manifest must be regenerated afterwards. The client has DYNAMICBASE off and
always loads at 0x00400000, so the cave's absolute addresses are stable.

Usage:
    python scripts/patch_login_language_exe.py [--exe C:\\Arcane\\NostaleClientX.exe]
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

# SHA-256 of the known-good UNPATCHED client (matches manifests/client.toml).
SHA256_UNPATCHED = "A013F47A0FC77CB422EC1448304E19B643309DB89D5CF9ACB35484B622D56A9F"

# Hook site: the `call FUN_007799f8` at the constructor tail (VA 0x00777B8F).
HOOK_VA = 0x00777B8F
HOOK_ORIG = bytes.fromhex("e8641e0000")          # call 0x7799f8
HOOK_PATCHED = bytes.fromhex("e838690000")        # call 0x77e4cc (the cave)

# Code cave: VA 0x0077E4CC == file offset 0x0037D8CC (308 bytes of CODE slack).
CAVE_VA = 0x0077E4CC
CAVE_FILE_OFF = 0x0037D8CC
CAVE_BLOB = bytes.fromhex(
    "e827b5ffff6083ec088b732085f60f84bf0000008b7e0485ff0f84b40000008b4608"
    "83f8220f82a8000000bedbe57700b903000000e89e00000039d07e080fbf43100fbf"
    "531401d0d1f8890424bedee57700b90c0000000fb606468b148785d27418c6421800"
    "c6421900668b421066894214668b4212668942164975dabeeae57700b916000000e8"
    "4c00000039d07f4301d0d1f88b142429c2743889542404beeae57700b9160000000f"
    "b6068b14874685d2741c0fbf42100fbf6a1439c57e100344240466894210036c2404"
    "66896a144975d683c40861c353bdff7f0000bb0080ffff0fb606468b148785d27418"
    "0fbf42100fbf521439c27e0c39e87d0289c539da7e0289d34975da89e889da5bc300"
    "0405000102030d0e0f10111213140405060708090a0b0c15161718191a1b1c1d1e1f"
    "2021"
)
assert len(CAVE_BLOB) == 308, len(CAVE_BLOB)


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
        after = sha256_hex(data)
        print(f"REVERTED. new sha256={after}")
        if after == SHA256_UNPATCHED:
            print("  -> matches known-good unpatched hash.")
        return 0

    if is_patched(data, hook_off):
        print("Already patched; nothing to do (idempotent).")
        return 0

    # Sanity-gate before mutating: must be the exact unpatched client.
    problems = []
    if before != SHA256_UNPATCHED:
        problems.append(f"sha256 != expected unpatched ({SHA256_UNPATCHED})")
    if data[hook_off:hook_off + 5] != HOOK_ORIG:
        problems.append(f"hook bytes != {HOOK_ORIG.hex()}")
    slack = data[CAVE_FILE_OFF:CAVE_FILE_OFF + len(CAVE_BLOB)]
    if any(slack):
        problems.append("cave slack region is not zero")
    if problems:
        print("ERROR: refusing to patch -- unexpected client:", file=sys.stderr)
        for p in problems:
            print(f"  - {p}", file=sys.stderr)
        return 3

    if not args.no_backup:
        bak = exe.with_suffix(exe.suffix + ".prelang.bak")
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
    after = sha256_hex(data)
    print("PATCHED.")
    print(f"  cave @ file 0x{CAVE_FILE_OFF:08X} (VA 0x{CAVE_VA:08X}), {len(CAVE_BLOB)} bytes")
    print(f"  hook @ file 0x{hook_off:08X}: {HOOK_ORIG.hex()} -> {HOOK_PATCHED.hex()}")
    print(f"  new sha256 = {after}")
    print("  NEXT: regenerate the SDK manifest for this exe, then rebuild the SDK.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
