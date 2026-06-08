#!/usr/bin/env python3
r"""Make combo follow-up skills (CastId>10, e.g. Double Ripper Combo 1933) perform
the client-predicted dash, exactly like their base dash skill (Double Ripper 1342).

Root cause (confirmed via Ghidra, see memory combo-dash-selfmove):
A skill cast is armed by FUN_0072d5c0(session, record, param_3). param_3 is computed
in the cast dispatcher FUN_0072f164 at VA 0x0072F285:

    0072F285  83 78 24 00   cmp dword [eax+0x24], 0   ; eax = command object
    0072F289  0F 94 C1      setz cl                   ; param_3 = (cmdObj+0x24 == 0)
    0072F28C  8B 50 08      mov edx, [eax+0x8]        ; edx = skill record
    0072F28F  8B C6         mov eax, esi              ; eax = session
    0072F291  E8 ..         call 0x0072D5C0

When param_3 != 0, FUN_0072d5c0 runs its arming block: for AttackType==5 (dash)
skills it sets the player-action dash flag [action+0x9a]=1 -> the cast FSM
FUN_00563d88 takes the FUN_00727734(arg4=1, MapX, MapY) branch (u_s WITH dash
coords + self-slide).

cmdObj+0x24 is the "combo available" marker: the 'sr' handler FUN_006F7298 sets it
to a NONZERO tick only for a combo follow-up (sr token -10), and clears it to 0
otherwise. So for a combo, cmdObj+0x24 != 0 -> param_3 == 0 -> arming SKIPPED ->
[action+0x9a] stays stale -> the FSM emits u_s WITHOUT coords and the player never
slides (only the server moves it, hence the server-side TryGetDashFallbackPosition).

FIX (Option B, surgical): force param_3=1 ONLY for dash skills (record AttackType==5),
so dash combos arm exactly like normal dashes while NON-dash skills/combos keep stock
behaviour (the +0x24 gate is untouched for them -- important: it also gates the
generic non-dash combos like the martial-artist chains):

    param_3 = (cmdObj+0x24 == 0) || (record.AttackType == 5)

This needs more than the original 7 bytes, and this client has NO usable in-file
code cave (CODE has no zero/int3/nop padding -- its zero runs are live data tables),
so the detour lives in a freshly APPENDED executable section. Cooldown is NOT
bypassed: the real timing gate lives in the FSM (FUN_00563d88), not in this arm call.

DYNAMICBASE is off (image base always 0x00400000), so VAs are stable. The detour
uses only EIP-relative jumps and register-relative memory, so no relocations are
needed. The file grows by one file-aligned section (size + sha-256 change), so
afterwards you MUST update client.toml [fingerprint].sha256 and rebuild + redeploy
the SDK DLL (stale fingerprint => SDK won't init => login break), and refresh the
launcher manifest entry (new size + hash). This patch is gated on the local
instruction bytes, so it stacks with the other exe patches.

Usage:
    python scripts/patch_combo_dash_exe.py [--exe C:\Arcane\NostaleClientX.exe]
                                           [--out PATH] [--no-backup] [--revert]
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
import sys
from pathlib import Path

DEFAULT_EXE = Path(r"C:\Arcane\NostaleClientX.exe")

GATE_VA = 0x0072F285          # cmp dword [eax+0x24],0 ; setz cl
RETURN_VA = 0x0072F28C        # mov edx,[eax+0x8] (instruction right after the gate)
GATE_LEN = 7                  # cmp dword [eax+0x24],0 (4) + setz cl (3)
EXPECT_ORIG = bytes([0x83, 0x78, 0x24, 0x00, 0x0F, 0x94, 0xC1])
CAVE_LEN = 25                 # bytes the detour occupies
SEC_NAME = b".arcdash"
SEC_CHARS = 0x60000020        # CNT_CODE | MEM_EXECUTE | MEM_READ


def _u16(d, o): return struct.unpack_from("<H", d, o)[0]
def _u32(d, o): return struct.unpack_from("<I", d, o)[0]
def _align(v, a): return (v + a - 1) & ~(a - 1)


def _pe_offsets(data):
    e_lfanew = _u32(data, 0x3C)
    coff = e_lfanew + 4
    opt = coff + 20
    return coff, opt, _u16(data, coff + 16)  # coff hdr, optional hdr, SizeOfOptionalHeader


def _sections(data):
    coff, opt, optsz = _pe_offsets(data)
    nsec = _u16(data, coff + 2)
    base = _u32(data, opt + 28)
    sec_off = opt + optsz
    secs = []
    for i in range(nsec):
        b = sec_off + i * 40
        vsize, vaddr, rawsize, rawptr = struct.unpack_from("<IIII", data, b + 8)
        chars = _u32(data, b + 36)
        secs.append((vaddr, vsize, rawptr, rawsize, chars))
    return base, secs


def va_to_file_off(data, va):
    base, secs = _sections(data)
    rva = va - base
    for vaddr, vsize, rawptr, rawsize, _ in secs:
        if vaddr <= rva < vaddr + max(vsize, rawsize):
            return rawptr + (rva - vaddr)
    raise ValueError(f"VA 0x{va:08X} not in any section")


def sha256_hex(data) -> str:
    return hashlib.sha256(bytes(data)).hexdigest().upper()


def build_cave(cave_va: int) -> bytes:
    """Detour body. param_3(CL) = (cmdObj+0x24==0) || (record.AttackType==5).
    eax = command object (preserved); edx is scratch (reloaded at RETURN_VA);
    only CL of ecx is written (it is the param_3 the call reads)."""
    #  0: 8B 50 08          mov edx,[eax+0x8]        ; edx = skill record
    #  3: 83 7A 20 05       cmp dword [edx+0x20],5    ; AttackType == 5 ?
    #  7: 74 09             jz  +9  -> set1 (off 18)
    #  9: 83 78 24 00       cmp dword [eax+0x24],0    ; original gate
    # 13: 0F 94 C1          setz cl
    # 16: EB 02             jmp +2  -> back (off 20)
    # 18: B1 01             mov cl,1                  ; set1
    # 20: E9 <rel32>        jmp RETURN_VA             ; back
    body = bytes([
        0x8B, 0x50, 0x08,
        0x83, 0x7A, 0x20, 0x05,
        0x74, 0x09,
        0x83, 0x78, 0x24, 0x00,
        0x0F, 0x94, 0xC1,
        0xEB, 0x02,
        0xB1, 0x01,
    ])
    assert len(body) == 20
    body += b"\xE9" + struct.pack("<i", RETURN_VA - (cave_va + 20 + 5))
    assert len(body) == CAVE_LEN
    return body


def append_exec_section(data: bytearray, body_len: int):
    """Append a new executable section big enough for `body_len` bytes.
    Returns (new_section_VA, file_offset_to_write_body). Mutates `data`."""
    coff, opt, optsz = _pe_offsets(data)
    nsec = _u16(data, coff + 2)
    base = _u32(data, opt + 28)
    salign = _u32(data, opt + 32)
    falign = _u32(data, opt + 36)
    sec_off = opt + optsz

    # room for one more 40-byte section header before the first raw bytes
    first_rawptr = min(
        (_u32(data, sec_off + i * 40 + 20) for i in range(nsec) if _u32(data, sec_off + i * 40 + 16) > 0),
        default=0x1000,
    )
    new_hdr_off = sec_off + nsec * 40
    if new_hdr_off + 40 > first_rawptr:
        raise RuntimeError("no room in the section table for another header")

    max_end_rva = 0
    for i in range(nsec):
        b = sec_off + i * 40
        vsize, vaddr = struct.unpack_from("<II", data, b + 8)
        max_end_rva = max(max_end_rva, vaddr + vsize)

    new_rva = _align(max_end_rva, salign)
    raw_ptr = _align(len(data), falign)
    raw_size = _align(body_len, falign)

    data += b"\x00" * (raw_ptr - len(data))          # pad to file alignment
    data += b"\x00" * raw_size                        # reserve raw space (body written by caller)

    hdr = SEC_NAME.ljust(8, b"\x00")[:8]
    hdr += struct.pack("<IIII", body_len, new_rva, raw_size, raw_ptr)  # vsize, va, rawsize, rawptr
    hdr += struct.pack("<IIHH", 0, 0, 0, 0)           # relocs/linenums
    hdr += struct.pack("<I", SEC_CHARS)
    assert len(hdr) == 40
    data[new_hdr_off:new_hdr_off + 40] = hdr

    struct.pack_into("<H", data, coff + 2, nsec + 1)                       # NumberOfSections
    struct.pack_into("<I", data, opt + 56, _align(new_rva + body_len, salign))  # SizeOfImage
    return base + new_rva, raw_ptr


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    ap.add_argument("--out", type=Path, default=None, help="write patched file here instead of in place")
    ap.add_argument("--no-backup", action="store_true")
    ap.add_argument("--revert", action="store_true", help="restore the original gate bytes (use the .bak for a byte-identical restore)")
    args = ap.parse_args()

    exe: Path = args.exe
    if not exe.is_file():
        print(f"ERROR: {exe} not found", file=sys.stderr)
        return 2

    data = bytearray(exe.read_bytes())
    before = sha256_hex(data)
    gate_off = va_to_file_off(data, GATE_VA)
    cur = bytes(data[gate_off:gate_off + GATE_LEN])
    out: Path = args.out or exe

    print(f"target      : {exe}")
    print(f"size        : {len(data)} bytes")
    print(f"sha256      : {before}")
    print(f"gate VA     : 0x{GATE_VA:08X}  file 0x{gate_off:08X}  bytes={cur.hex()}")

    is_patched = cur[0] == 0xE9  # our entry jmp

    if args.revert:
        if not is_patched:
            print("Gate not patched; nothing to do (use the .precombodash.bak for a full restore).")
            return 0
        data[gate_off:gate_off + GATE_LEN] = EXPECT_ORIG
        out.write_bytes(data)
        print(f"REVERTED gate -> {EXPECT_ORIG.hex()} (appended section left unreferenced; "
              f"use the .bak to fully restore size+hash).")
        print(f"  new sha256 = {sha256_hex(data)}  -> {out}")
        return 0

    if is_patched:
        print("Already patched; nothing to do (idempotent).")
        return 0

    if cur != EXPECT_ORIG:
        print(f"ERROR: refusing to patch -- gate bytes != {EXPECT_ORIG.hex()} (got {cur.hex()}). "
              f"Wrong client/offset.", file=sys.stderr)
        return 3

    if not args.no_backup and out == exe:
        bak = exe.with_suffix(exe.suffix + ".precombodash.bak")
        if not bak.exists():
            shutil.copy2(exe, bak)
            print(f"backup      : {bak}")
        else:
            print(f"backup      : {bak} (already exists, kept)")

    cave_va, cave_off = append_exec_section(data, CAVE_LEN)
    cave = build_cave(cave_va)
    data[cave_off:cave_off + CAVE_LEN] = cave

    entry = b"\xE9" + struct.pack("<i", cave_va - (GATE_VA + 5)) + b"\x90\x90"  # jmp cave ; nop ; nop
    assert len(entry) == GATE_LEN
    data[gate_off:gate_off + GATE_LEN] = entry

    out.write_bytes(data)

    # verify round-trip
    chk = bytearray(out.read_bytes())
    assert bytes(chk[gate_off:gate_off + GATE_LEN]) == entry
    assert bytes(chk[cave_off:cave_off + CAVE_LEN]) == cave
    print(f"new section : {SEC_NAME.decode()}  VA 0x{cave_va:08X}  file 0x{cave_off:08X}  ({CAVE_LEN} bytes)")
    print(f"entry       : {entry.hex()}  (jmp 0x{cave_va:08X} ; nop ; nop)")
    print(f"cave bytes  : {cave.hex()}")
    print("PATCHED (Option B: dash combos arm like normal dashes; non-dash skills/combos unchanged).")
    print(f"  size {len(data)} bytes; new sha256 = {sha256_hex(chk)}  -> {out}")
    print("  NEXT: set client.toml [fingerprint].sha256 to the new hash, rebuild + redeploy the")
    print("        SDK DLL (cargo build --target i686-pc-windows-msvc), and refresh the launcher")
    print("        manifest entry for NostaleClientX.exe (new size + hash).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
