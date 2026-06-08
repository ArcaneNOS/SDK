#!/usr/bin/env python3
r"""Make combo follow-up dash skills (CastId>10, e.g. Double Ripper Combo 1933)
perform the client-predicted dash, exactly like their base dash skill.

Root cause confirmed via Ghidra:

* The player packet sender is FUN_00727734. Its 4th argument controls whether the
  u_s packet includes MapX/MapY. With that flag false, the client does not perform
  the self-slide dash.
* Skill casts are armed by FUN_0072d5c0(session, encryptedRecord, param_3).
  Normal casts call it with param_3=1; combo follow-ups call it with param_3=0.
* FUN_0072d5c0 decrypts the skill record into EBX, then immediately skips the
  arming block when param_3==0:

    0072D60E  80 3C 24 00      cmp byte [esp], 0
    0072D612  0F 84 30 05 00   jz  0072DB48

  The arming block is where AttackType==5 writes [action+0x9a]=1, which later makes
  FUN_00563d88 call FUN_00727734(..., hasMapCoords=1, mapX, mapY). Therefore dash
  combos stay as normal u_s casts without self-slide.

The previous caller-side patch at 0072F285 was wrong: at that point [cmd+0x8] is
still an encrypted skill-record pointer, so reading [record+0x20] as AttackType
reads the wrong memory. This patch restores that caller gate, then patches inside
FUN_0072d5c0 after decryption:

    if param_3 != 0: arm normally
    else if decryptedRecord.AttackType == 5: arm anyway
    else: keep stock combo behavior

* There is a second gate inside the arming block: the stock switch at 0072D7EA
  only arms dash for record modes 0..3. Combo follow-ups fall through at
  0072D806 before AttackType==5 can set [action+0x9a]=1. This patch also detours
  that fall-through: dash combo records jump into the same dash-arm case, while
  non-dash combo records keep the original fall-through.

This keeps non-dash combos untouched while letting dash combos build the same u_s
with MapX/MapY and client-side self-slide as normal dash skills.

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

CALLER_GATE_VA = 0x0072F285
CALLER_GATE_LEN = 7
CALLER_EXPECT_ORIG = bytes([0x83, 0x78, 0x24, 0x00, 0x0F, 0x94, 0xC1])

ARM_GATE_VA = 0x0072D60E
ARM_RETURN_VA = 0x0072D618
ARM_SKIP_VA = 0x0072DB48
ARM_GATE_LEN = 10
ARM_EXPECT_ORIG = bytes([0x80, 0x3C, 0x24, 0x00, 0x0F, 0x84, 0x30, 0x05, 0x00, 0x00])
ARM_CAVE_LEN = 22

SWITCH_GATE_VA = 0x0072D806
SWITCH_GATE_LEN = 5
SWITCH_EXPECT_ORIG = bytes([0xE9, 0x7F, 0x03, 0x00, 0x00])
SWITCH_DASH_BRANCH_VA = 0x0072D80B
SWITCH_END_VA = 0x0072DB8A
SWITCH_CAVE_LEN = 16

ARM_SEC_NAME = b".arcds2"
SWITCH_SEC_NAME = b".arcds3"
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
    """Detour body at FUN_0072d5c0 after the skill record is decrypted in EBX."""
    #  0: 80 3C 24 00       cmp byte [esp],0         ; original param_3 check
    #  4: 75 0B             jne continue             ; normal cast: arm
    #  6: 83 7B 20 05       cmp dword [ebx+0x20],5   ; decrypted AttackType
    # 10: 74 05             je continue              ; dash combo: arm too
    # 12: E9 <rel32>        jmp ARM_SKIP_VA          ; non-dash combo: stock skip
    # 17: E9 <rel32>        jmp ARM_RETURN_VA        ; continue arming block
    body = bytes([
        0x80, 0x3C, 0x24, 0x00,
        0x75, 0x0B,
        0x83, 0x7B, 0x20, 0x05,
        0x74, 0x05,
    ])
    body += b"\xE9" + struct.pack("<i", ARM_SKIP_VA - (cave_va + len(body) + 5))
    body += b"\xE9" + struct.pack("<i", ARM_RETURN_VA - (cave_va + len(body) + 5))
    assert len(body) == ARM_CAVE_LEN
    return body


def build_switch_cave(cave_va: int) -> bytes:
    """Detour body for the 0072D806 combo fall-through inside FUN_0072d5c0."""
    #  0: 83 7B 20 05       cmp dword [ebx+0x20],5   ; decrypted AttackType
    #  4: 74 05             je dash_arm               ; dash combo: use stock dash arm case
    #  6: E9 <rel32>        jmp SWITCH_END_VA         ; non-dash combo: stock fall-through
    # 11: E9 <rel32>        jmp SWITCH_DASH_BRANCH_VA ; stock case that writes action+0x9a
    body = bytes([0x83, 0x7B, 0x20, 0x05, 0x74, 0x05])
    body += b"\xE9" + struct.pack("<i", SWITCH_END_VA - (cave_va + len(body) + 5))
    body += b"\xE9" + struct.pack("<i", SWITCH_DASH_BRANCH_VA - (cave_va + len(body) + 5))
    assert len(body) == SWITCH_CAVE_LEN
    return body


def append_exec_section(data: bytearray, body_len: int, section_name: bytes):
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

    hdr = section_name.ljust(8, b"\x00")[:8]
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
    caller_gate_off = va_to_file_off(data, CALLER_GATE_VA)
    caller_cur = bytes(data[caller_gate_off:caller_gate_off + CALLER_GATE_LEN])
    arm_gate_off = va_to_file_off(data, ARM_GATE_VA)
    arm_cur = bytes(data[arm_gate_off:arm_gate_off + ARM_GATE_LEN])
    switch_gate_off = va_to_file_off(data, SWITCH_GATE_VA)
    switch_cur = bytes(data[switch_gate_off:switch_gate_off + SWITCH_GATE_LEN])
    out: Path = args.out or exe

    print(f"target      : {exe}")
    print(f"size        : {len(data)} bytes")
    print(f"sha256      : {before}")
    print(f"caller gate : 0x{CALLER_GATE_VA:08X}  file 0x{caller_gate_off:08X}  bytes={caller_cur.hex()}")
    print(f"arm gate    : 0x{ARM_GATE_VA:08X}  file 0x{arm_gate_off:08X}  bytes={arm_cur.hex()}")
    print(f"switch gate : 0x{SWITCH_GATE_VA:08X}  file 0x{switch_gate_off:08X}  bytes={switch_cur.hex()}")

    caller_is_old_patch = caller_cur[0] == 0xE9
    arm_is_patched = arm_cur[0] == 0xE9
    switch_is_patched = switch_cur != SWITCH_EXPECT_ORIG

    if args.revert:
        changed = False
        if caller_is_old_patch:
            data[caller_gate_off:caller_gate_off + CALLER_GATE_LEN] = CALLER_EXPECT_ORIG
            changed = True
        if arm_is_patched:
            data[arm_gate_off:arm_gate_off + ARM_GATE_LEN] = ARM_EXPECT_ORIG
            changed = True
        if switch_is_patched:
            data[switch_gate_off:switch_gate_off + SWITCH_GATE_LEN] = SWITCH_EXPECT_ORIG
            changed = True
        if not changed:
            print("No referenced combo dash patch found; nothing to do (use the .bak for a byte-identical restore).")
            return 0
        out.write_bytes(data)
        print(f"REVERTED gates (appended section(s) left unreferenced; "
              f"use the .bak to fully restore size+hash).")
        print(f"  new sha256 = {sha256_hex(data)}  -> {out}")
        return 0

    if arm_is_patched and switch_is_patched:
        if caller_is_old_patch:
            data[caller_gate_off:caller_gate_off + CALLER_GATE_LEN] = CALLER_EXPECT_ORIG
            out.write_bytes(data)
            print("Arm gate already patched; restored obsolete caller detour.")
            print(f"  new sha256 = {sha256_hex(data)}  -> {out}")
        else:
            print("Already patched; nothing to do (idempotent).")
        return 0

    if caller_cur != CALLER_EXPECT_ORIG and not caller_is_old_patch:
        print(f"ERROR: refusing to patch -- caller gate bytes != {CALLER_EXPECT_ORIG.hex()} "
              f"(got {caller_cur.hex()}). Wrong client/offset.", file=sys.stderr)
        return 3

    if arm_cur != ARM_EXPECT_ORIG and not arm_is_patched:
        print(f"ERROR: refusing to patch -- arm gate bytes != {ARM_EXPECT_ORIG.hex()} (got {arm_cur.hex()}). "
              f"Wrong client/offset.", file=sys.stderr)
        return 3
    if switch_cur != SWITCH_EXPECT_ORIG and switch_cur[0] != 0xE9:
        print(f"ERROR: refusing to patch -- switch gate bytes != {SWITCH_EXPECT_ORIG.hex()} (got {switch_cur.hex()}). "
              f"Wrong client/offset.", file=sys.stderr)
        return 3

    if not args.no_backup and out == exe:
        bak = exe.with_suffix(exe.suffix + ".precombodash.bak")
        if not bak.exists():
            shutil.copy2(exe, bak)
            print(f"backup      : {bak}")
        else:
            print(f"backup      : {bak} (already exists, kept)")

    if not arm_is_patched:
        cave_va, cave_off = append_exec_section(data, ARM_CAVE_LEN, ARM_SEC_NAME)
        cave = build_cave(cave_va)
        data[cave_off:cave_off + ARM_CAVE_LEN] = cave

        entry = b"\xE9" + struct.pack("<i", cave_va - (ARM_GATE_VA + 5)) + b"\x90" * (ARM_GATE_LEN - 5)
        assert len(entry) == ARM_GATE_LEN
        data[arm_gate_off:arm_gate_off + ARM_GATE_LEN] = entry
    else:
        cave_va = cave_off = None
        cave = b""
        entry = arm_cur

    if not switch_is_patched:
        switch_cave_va, switch_cave_off = append_exec_section(data, SWITCH_CAVE_LEN, SWITCH_SEC_NAME)
        switch_cave = build_switch_cave(switch_cave_va)
        data[switch_cave_off:switch_cave_off + SWITCH_CAVE_LEN] = switch_cave
        switch_entry = b"\xE9" + struct.pack("<i", switch_cave_va - (SWITCH_GATE_VA + 5))
        assert len(switch_entry) == SWITCH_GATE_LEN
        data[switch_gate_off:switch_gate_off + SWITCH_GATE_LEN] = switch_entry
    else:
        switch_cave_va = switch_cave_off = None
        switch_cave = b""
        switch_entry = switch_cur

    if caller_is_old_patch:
        data[caller_gate_off:caller_gate_off + CALLER_GATE_LEN] = CALLER_EXPECT_ORIG
        print("restored    : obsolete caller-side detour at 0x0072F285")

    out.write_bytes(data)

    # verify round-trip
    chk = bytearray(out.read_bytes())
    assert bytes(chk[arm_gate_off:arm_gate_off + ARM_GATE_LEN]) == entry
    assert bytes(chk[switch_gate_off:switch_gate_off + SWITCH_GATE_LEN]) == switch_entry
    assert bytes(chk[caller_gate_off:caller_gate_off + CALLER_GATE_LEN]) == CALLER_EXPECT_ORIG
    if cave_va is not None:
        assert bytes(chk[cave_off:cave_off + ARM_CAVE_LEN]) == cave
        print(f"new section : {ARM_SEC_NAME.decode()}  VA 0x{cave_va:08X}  file 0x{cave_off:08X}  ({ARM_CAVE_LEN} bytes)")
        print(f"arm entry   : {entry.hex()}  (jmp 0x{cave_va:08X} ; nop ; nop)")
        print(f"arm cave    : {cave.hex()}")
    if switch_cave_va is not None:
        assert bytes(chk[switch_cave_off:switch_cave_off + SWITCH_CAVE_LEN]) == switch_cave
        print(f"new section : {SWITCH_SEC_NAME.decode()}  VA 0x{switch_cave_va:08X}  file 0x{switch_cave_off:08X}  ({SWITCH_CAVE_LEN} bytes)")
        print(f"switch entry: {switch_entry.hex()}  (jmp 0x{switch_cave_va:08X})")
        print(f"switch cave : {switch_cave.hex()}")
    print("PATCHED (dash combos pass param_3 and record-mode gates; non-dash combos unchanged).")
    print(f"  size {len(data)} bytes; new sha256 = {sha256_hex(chk)}  -> {out}")
    print("  NEXT: set client.toml [fingerprint].sha256 to the new hash, rebuild + redeploy the")
    print("        SDK DLL (cargo build --target i686-pc-windows-msvc), and refresh the launcher")
    print("        manifest entry for NostaleClientX.exe (new size + hash).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
