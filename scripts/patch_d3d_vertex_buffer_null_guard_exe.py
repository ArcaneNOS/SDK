#!/usr/bin/env python3
r"""Fix a D3D9 device-loss crash in the stock vertex-buffer rebuild path.

Crash evidence:
    C:\Users\Erwann\AppData\Local\CrashDumps\NostaleClientX.exe.86368.dmp
    Exception 0xC0000005 at VA 0x00461959, reading the vtable of a NULL
    IDirect3DDevice9 pointer.

The faulting function rebuilds a static vertex buffer. Its call setup reaches:

    0x00461951  mov eax, [0x0078FA6C]  ; global slot for IDirect3DDevice9*
    0x00461956  mov eax, [eax]         ; device pointer
    0x00461958  push eax               ; this
    0x00461959  mov eax, [eax]         ; vtable, crashes when device is NULL
    0x0046195B  call dword ptr [eax+0x68] ; IDirect3DDevice9::CreateVertexBuffer

On exclusive fullscreen alt-tab/device loss, the client can fail device recreate
while it is not foreground yet and leave the device pointer NULL for a frame.
Existing guards covered a later render-loop deref but not this resource rebuild.

This patch detours the first instruction into an executable code cave, checks both
the device slot and the device pointer, and if unavailable simulates a failing
D3D HRESULT after cleaning the five already-pushed args. The original failure
branch then releases the old vertex buffer and returns instead of dereferencing
NULL. File size is unchanged.
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import struct
import sys
from pathlib import Path


DEFAULT_EXE = Path(r"C:\Arcane\NostaleClientX.exe")

DETOUR_VA = 0x00461951
CAVE_VA = 0x004D4782
DEVICE_SLOT_VA = 0x0078FA6C
RESUME_VA = 0x00461959
FAILED_HRESULT_CHECK_VA = 0x0046195E

DETOUR_ORIG = bytes.fromhex("a16cfa7800")
STUB_LEN = 34
D3DERR_INVALIDCALL = 0x88760868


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
        virtual_size, virtual_address, raw_size, raw_ptr = struct.unpack_from("<IIII", data, b + 8)
        if virtual_address <= rva < virtual_address + max(virtual_size, raw_size):
            return raw_ptr + (rva - virtual_address)
    raise ValueError(f"VA 0x{va:08X} not in any section")


def rel32(at_va: int, target_va: int) -> bytes:
    return struct.pack("<i", target_va - (at_va + 5))


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest().upper()


def detour_bytes() -> bytes:
    return b"\xE9" + rel32(DETOUR_VA, CAVE_VA)


def build_stub() -> bytes:
    fail_offset = 21
    s = bytearray()
    s += b"\xA1" + struct.pack("<I", DEVICE_SLOT_VA)       # +0  mov eax,[device slot]
    s += bytes.fromhex("85c0")                             # +5  test eax,eax
    s += bytes([0x74, fail_offset - 9])                    # +7  jz fail
    s += bytes.fromhex("8b00")                             # +9  mov eax,[eax]
    s += bytes.fromhex("85c0")                             # +11 test eax,eax
    s += bytes([0x74, fail_offset - 15])                   # +13 jz fail
    s += bytes.fromhex("50")                               # +15 push eax
    s += b"\xE9" + rel32(CAVE_VA + 16, RESUME_VA)          # +16 jmp original vtable call
    s += bytes.fromhex("83c414")                           # +21 add esp,0x14
    s += b"\xB8" + struct.pack("<I", D3DERR_INVALIDCALL)   # +24 mov eax,D3DERR_INVALIDCALL
    s += b"\xE9" + rel32(CAVE_VA + 29, FAILED_HRESULT_CHECK_VA)
    assert len(s) == STUB_LEN, len(s)
    return bytes(s)


def patch_exe(exe: Path, *, backup: bool = True) -> tuple[str, bool]:
    if not exe.is_file():
        raise FileNotFoundError(exe)

    data = bytearray(exe.read_bytes())
    detour_off = va_to_file_off(data, DETOUR_VA)
    cave_off = va_to_file_off(data, CAVE_VA)
    detour = detour_bytes()
    stub = build_stub()
    current = bytes(data[detour_off:detour_off + 5])

    if current == detour:
        if bytes(data[cave_off:cave_off + STUB_LEN]) != stub:
            raise RuntimeError("detour is installed but cave bytes do not match this patch")
        return sha256_hex(data), False

    if current != DETOUR_ORIG:
        raise RuntimeError(
            f"detour site mismatch at 0x{DETOUR_VA:08X}: expected {DETOUR_ORIG.hex()}, got {current.hex()}"
        )

    if set(data[cave_off:cave_off + STUB_LEN]) != {0}:
        raise RuntimeError(f"code cave at 0x{CAVE_VA:08X} is not empty")

    if backup:
        backup_path = exe.with_suffix(exe.suffix + ".pre-d3d-vb-nullguard.bak")
        if not backup_path.exists():
            shutil.copy2(exe, backup_path)

    data[detour_off:detour_off + 5] = detour
    data[cave_off:cave_off + STUB_LEN] = stub
    exe.write_bytes(data)
    return sha256_hex(data), True


def revert_exe(exe: Path) -> tuple[str, bool]:
    if not exe.is_file():
        raise FileNotFoundError(exe)

    data = bytearray(exe.read_bytes())
    detour_off = va_to_file_off(data, DETOUR_VA)
    cave_off = va_to_file_off(data, CAVE_VA)
    detour = detour_bytes()
    current = bytes(data[detour_off:detour_off + 5])

    if current != detour:
        return sha256_hex(data), False

    data[detour_off:detour_off + 5] = DETOUR_ORIG
    data[cave_off:cave_off + STUB_LEN] = b"\x00" * STUB_LEN
    exe.write_bytes(data)
    return sha256_hex(data), True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, default=DEFAULT_EXE)
    parser.add_argument("--no-backup", action="store_true")
    parser.add_argument("--revert", action="store_true")
    args = parser.parse_args()

    try:
        if args.revert:
            digest, changed = revert_exe(args.exe)
            print("REVERTED." if changed else "Not patched; nothing to revert.")
        else:
            before = sha256_hex(args.exe.read_bytes())
            digest, changed = patch_exe(args.exe, backup=not args.no_backup)
            print("PATCHED." if changed else "Already patched; nothing to do.")
            print(f"old sha256 = {before}")
        print(f"new sha256 = {digest}")
        return 0
    except Exception as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
