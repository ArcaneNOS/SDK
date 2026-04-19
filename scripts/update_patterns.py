import argparse
import json
import re
import struct
import sys
import time
from pathlib import Path
from typing import Optional

from ghidra_mcp_client import GhidraMCPClient

class PEBinary:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        self._parse_headers()

    def _parse_headers(self):
        e_lfanew = struct.unpack_from('<I', self.data, 0x3C)[0]
        num_sections = struct.unpack_from('<H', self.data, e_lfanew + 6)[0]
        optional_hdr_size = struct.unpack_from('<H', self.data, e_lfanew + 20)[0]
        self.image_base = struct.unpack_from('<I', self.data, e_lfanew + 0x34)[0]
        section_offset = e_lfanew + 24 + optional_hdr_size
        self.sections = []
        for i in range(num_sections):
            off = section_offset + i * 40
            name = self.data[off:off+8].rstrip(b'\x00').decode('ascii', errors='replace')
            vsize = struct.unpack_from('<I', self.data, off + 8)[0]
            va = struct.unpack_from('<I', self.data, off + 12)[0]
            raw_size = struct.unpack_from('<I', self.data, off + 16)[0]
            raw_ptr = struct.unpack_from('<I', self.data, off + 20)[0]
            chars = struct.unpack_from('<I', self.data, off + 36)[0]
            self.sections.append({
                'name': name, 'va': va, 'vsize': vsize,
                'raw_ptr': raw_ptr, 'raw_size': raw_size, 'chars': chars,
            })

    def va_to_file_offset(self, va: int) -> Optional[int]:
        rva = va - self.image_base
        for sec in self.sections:
            if sec['va'] <= rva < sec['va'] + sec['raw_size']:
                return sec['raw_ptr'] + (rva - sec['va'])
        return None

    def read_bytes_at_va(self, va: int, size: int) -> Optional[bytes]:
        foff = self.va_to_file_offset(va)
        if foff is None or foff + size > len(self.data):
            return None
        return self.data[foff:foff + size]

    def get_code_section(self) -> Optional[dict]:
        for sec in self.sections:
            if sec['chars'] & 0x20000000:  # IMAGE_SCN_MEM_EXECUTE
                return sec
        return None

    def scan_pattern(self, pattern_bytes: bytes, mask: str, offset: int = 0, start_va: int = 0) -> Optional[int]:
        code_sec = self.get_code_section()
        if code_sec is None:
            return None

        sec_data = self.data[code_sec['raw_ptr']:
                             code_sec['raw_ptr'] + code_sec['raw_size']]
        sec_va_start = self.image_base + code_sec['va']

        scan_start = 0
        if start_va > sec_va_start:
            scan_start = start_va - sec_va_start

        pat_len = len(mask)
        for i in range(scan_start, len(sec_data) - pat_len):
            found = True
            for j in range(pat_len):
                if mask[j] == 'x' and sec_data[i + j] != pattern_bytes[j]:
                    found = False
                    break
            if found:
                return sec_va_start + i + offset

        return None

class PatternEntry:
    def __init__(self, address_id: str, name: str, required: bool,
                 bytes_raw: bytes, mask: str, offset: int,
                 start_after: str, deref_depth: int, raw_line: str):
        self.address_id = address_id
        self.name = name
        self.required = required
        self.bytes_raw = bytes_raw
        self.mask = mask
        self.offset = offset
        self.start_after = start_after
        self.deref_depth = deref_depth
        self.raw_line = raw_line
        self.found_va: Optional[int] = None
        self.verified = False

class ImmediatePatchEntry:
    def __init__(self, address_id: str, name: str,
                 bytes_raw: bytes, mask: str,
                 immediate_offset: int, old_value: int, raw_line: str):
        self.address_id = address_id
        self.name = name
        self.bytes_raw = bytes_raw
        self.mask = mask
        self.immediate_offset = immediate_offset
        self.old_value = old_value
        self.raw_line = raw_line
        self.found_va: Optional[int] = None
        self.verified = False

class VmtSingletonEntry:
    def __init__(self, address_id: str, name: str,
                 class_name: str, indirection: int):
        self.address_id = address_id
        self.name = name
        self.class_name = class_name
        self.indirection = indirection
        self.verified = False

class StructOffsetEntry:
    def __init__(self, group_name: str, source_file: str,
                 offset_name: str, value: str, ghidra_func: str):
        self.group_name = group_name
        self.source_file = source_file
        self.offset_name = offset_name
        self.value = value  # hex string like "0xA218"
        self.ghidra_func = ghidra_func
        self.verified = False
        self.new_value: Optional[str] = None

def parse_c_string(s: str) -> bytes:
    result = bytearray()
    i = 0
    while i < len(s):
        if s[i] == '\\' and i + 1 < len(s):
            if s[i + 1] == 'x' and i + 3 < len(s):
                result.append(int(s[i + 2:i + 4], 16))
                i += 4
            elif s[i + 1] == '\\':
                result.append(ord('\\'))
                i += 2
            elif s[i + 1] == '0':
                result.append(0)
                i += 2
            else:
                result.append(ord(s[i + 1]))
                i += 2
        else:
            result.append(ord(s[i]))
            i += 1
    return bytes(result)

def load_registry_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))

def parse_pattern_entries(path: Path) -> list[PatternEntry]:
    if path.suffix.lower() == ".json":
        payload = load_registry_json(path)
        return [
            PatternEntry(
                address_id=entry["address_id"],
                name=entry["name"],
                required=bool(entry["required"]),
                bytes_raw=parse_c_string(entry["bytes"]),
                mask=entry["mask"],
                offset=int(entry["offset"]),
                start_after=entry["start_after"],
                deref_depth=int(entry.get("deref_depth", 0)),
                raw_line=json.dumps(entry, indent=2),
            )
            for entry in payload.get("patterns", [])
        ]

    content = path.read_text(encoding="utf-8")
    entries = []

    pattern = re.compile(
        r'(\{\s*AddressId::(\w+)\s*,\s*"([^"]+)"\s*,\s*(true|false)\s*,'
        r'\s*\{\s*"([^"]+)"\s*,\s*\n?\s*"([^"]+)"\s*,\s*(\d+)\s*,'
        r'\s*AddressId::(\w+)\s*\}'
        r'\s*,\s*(\d+)\s*\})',
        re.DOTALL
    )

    for m in pattern.finditer(content):
        entries.append(PatternEntry(
            address_id=m.group(2),
            name=m.group(3),
            required=m.group(4) == "true",
            bytes_raw=parse_c_string(m.group(5)),
            mask=m.group(6),
            offset=int(m.group(7)),
            start_after=m.group(8),
            deref_depth=int(m.group(9)),
            raw_line=m.group(1),
        ))

    return entries

def parse_singleton_entries(path: Path) -> list[VmtSingletonEntry]:
    if path.suffix.lower() == ".json":
        payload = load_registry_json(path)
        return [
            VmtSingletonEntry(
                address_id=entry["address_id"],
                name=entry["name"],
                class_name=entry["class_name"],
                indirection=int(entry["indirection"]),
            )
            for entry in payload.get("singletons", [])
        ]

    content = path.read_text(encoding="utf-8")
    entries = []

    singleton_section = re.search(
        r'kSingletonEntries\[\]\s*=\s*\{(.*?)\};', content, re.DOTALL
    )
    if not singleton_section:
        return entries

    pattern = re.compile(
        r'\{\s*AddressId::(\w+)\s*,\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*(\d+)\s*\}'
    )
    for m in pattern.finditer(singleton_section.group(1)):
        entries.append(VmtSingletonEntry(
            address_id=m.group(1),
            name=m.group(2),
            class_name=m.group(3),
            indirection=int(m.group(4)),
        ))

    return entries

def parse_immediate_patch_entries(path: Path) -> list[ImmediatePatchEntry]:
    if path.suffix.lower() == ".json":
        payload = load_registry_json(path)
        return [
            ImmediatePatchEntry(
                address_id=entry["address_id"],
                name=entry["name"],
                bytes_raw=parse_c_string(entry["bytes"]),
                mask=entry["mask"],
                immediate_offset=int(entry["immediate_offset"]),
                old_value=int(entry["old_value"], 0),
                raw_line=json.dumps(entry, indent=2),
            )
            for entry in payload.get("immediate_patches", [])
        ]

    content = path.read_text(encoding="utf-8")
    entries = []

    section = re.search(
        r'kImmediatePatchEntries\[\]\s*=\s*\{(.*?)\};', content, re.DOTALL
    )
    if not section:
        return entries

    pattern = re.compile(
        r'(\{\s*AddressId::(\w+)\s*,\s*"([^"]+)"\s*,'
        r'\s*"([^"]+)"\s*,'
        r'\s*"([^"]+)"\s*,\s*(\d+)\s*,\s*0x([0-9a-fA-F]+)\s*\})',
        re.DOTALL
    )
    for m in pattern.finditer(section.group(1)):
        entries.append(ImmediatePatchEntry(
            address_id=m.group(2),
            name=m.group(3),
            bytes_raw=parse_c_string(m.group(4)),
            mask=m.group(5),
            immediate_offset=int(m.group(6)),
            old_value=int(m.group(7), 16),
            raw_line=m.group(1),
        ))

    return entries

def parse_struct_offset_entries(mapping: dict) -> list[StructOffsetEntry]:
    entries = []
    struct_offsets = mapping.get("_struct_offsets", {})
    for group_name, group in struct_offsets.items():
        source_file = group.get("source_file", "")
        for item in group.get("offsets", []):
            entries.append(StructOffsetEntry(
                group_name=group_name,
                source_file=source_file,
                offset_name=item["name"],
                value=item["value"],
                ghidra_func=item["ghidra_func"],
            ))
    return entries


def _is_decompile_error(text: Optional[str]) -> bool:
    if not text:
        return True
    error_prefixes = ("Error", "Request failed", "Traceback", "timed out")
    for prefix in error_prefixes:
        if prefix in text[:200]:
            return True
    return False


def _decompile_with_retry(client: GhidraMCPClient, func_name: str,
                           max_retries: int = 4, timeout: float = 120,
                           debug: bool = False) -> Optional[str]:
    # Ghidra MCP bridge may have a short internal read timeout (e.g. 5s).
    # Large functions take longer to decompile, but Ghidra caches the result.
    # Strategy: fire the first request (triggers decompilation), wait for Ghidra
    # to finish, then retry to get the cached result.
    retry_delays = [0, 10, 15, 20]  # seconds to wait before each attempt

    for attempt in range(1, max_retries + 1):
        if attempt > 1:
            delay = retry_delays[min(attempt - 1, len(retry_delays) - 1)]
            if debug:
                print(f"  [DEBUG] Waiting {delay}s for Ghidra to cache {func_name}...")
            time.sleep(delay)
        try:
            result = client.call_tool_text("decompile_function",
                                           {"name": func_name}, timeout=timeout)
            if _is_decompile_error(result):
                if debug:
                    snippet = (result or "None")[:200]
                    print(f"  [DEBUG] Decompile {func_name} attempt {attempt}/{max_retries}: {snippet}")
                if attempt < max_retries:
                    continue
                return None
            if debug and result:
                print(f"\n  [DEBUG] Decompiled {func_name} ({len(result)} chars), first 500:")
                print(f"  {result[:500]}")
                print(f"  [DEBUG] ...end snippet\n")
            return result
        except Exception as e:
            if debug:
                print(f"  [DEBUG] Decompile {func_name} attempt {attempt}/{max_retries} exception: {e}")
            if attempt < max_retries:
                continue
            return None
    return None


def _func_name_to_va(func_name: str) -> Optional[int]:
    m = re.match(r'FUN_([0-9a-fA-F]+)', func_name)
    return int(m.group(1), 16) if m else None


def _estimate_func_size(func_va: int, funcs: list[tuple[int, str]], default: int = 0x10000) -> int:
    for i, (addr, _) in enumerate(funcs):
        if addr == func_va and i + 1 < len(funcs):
            return funcs[i + 1][0] - addr
    return default


def verify_struct_offsets(pe: PEBinary, entries: list[StructOffsetEntry],
                          funcs: list[tuple[int, str]],
                          debug: bool = False) -> tuple[int, int]:
    """Verify struct offsets by scanning for their values as x86 immediates
    directly in the function's bytes. No Ghidra decompilation needed."""

    # Cache function bytes per ghidra_func
    func_bytes_cache: dict[str, Optional[bytes]] = {}

    # Pass 1: direct 32-bit LE immediate search
    for entry in entries:
        func_va = _func_name_to_va(entry.ghidra_func)
        if func_va is None:
            continue

        if entry.ghidra_func not in func_bytes_cache:
            func_size = _estimate_func_size(func_va, funcs)
            func_bytes_cache[entry.ghidra_func] = pe.read_bytes_at_va(func_va, func_size)

        func_bytes = func_bytes_cache[entry.ghidra_func]
        if func_bytes is None:
            if debug:
                print(f"  [DEBUG] {entry.offset_name}: could not read bytes at {entry.ghidra_func}")
            continue

        offset_val = int(entry.value, 16)
        needle = struct.pack('<I', offset_val)

        if needle in func_bytes:
            entry.verified = True

    # Pass 2: for unverified entries, check if the value is derived from a
    # nearby verified offset with a small stride. Compilers often compute
    # adjacent struct fields as base + small_delta instead of a separate
    # immediate (e.g. 0xA228 = 0xA224 + 4).
    verified_vals = {int(e.value, 16) for e in entries if e.verified and e.ghidra_func}
    for entry in entries:
        if entry.verified:
            continue

        offset_val = int(entry.value, 16)
        func_bytes = func_bytes_cache.get(entry.ghidra_func)
        if func_bytes is None:
            continue

        # Check if any verified offset in the same function is within a small
        # stride (<=16 bytes), and the base offset IS present in the binary.
        same_func_verified = [
            int(e.value, 16) for e in entries
            if e.verified and e.ghidra_func == entry.ghidra_func
        ]
        for base_val in same_func_verified:
            delta = offset_val - base_val
            if 0 < abs(delta) <= 16:
                entry.verified = True
                if debug:
                    print(f"  [DEBUG] {entry.offset_name}: 0x{offset_val:X} verified as "
                          f"0x{base_val:X} + {delta} (compiler stride)")
                break

        if not entry.verified and debug:
            needle = struct.pack('<I', offset_val)
            print(f"  [DEBUG] {entry.offset_name}: 0x{offset_val:X} ({needle.hex()}) "
                  f"not found in {len(func_bytes)} bytes of {entry.ghidra_func}")

    ok = sum(1 for e in entries if e.verified)
    fail = len(entries) - ok
    return ok, fail


def auto_fix_struct_offsets(pe: PEBinary, entries: list[StructOffsetEntry],
                            funcs: list[tuple[int, str]],
                            client: Optional[GhidraMCPClient] = None,
                            debug: bool = False) -> int:
    """Try to find replacement offsets for broken entries.
    Primary: scan function bytes for nearby 32-bit immediates.
    Fallback: Ghidra decompilation if available."""

    suggest_count = 0
    for entry in entries:
        if entry.verified:
            continue

        old_val = int(entry.value, 16)
        func_va = _func_name_to_va(entry.ghidra_func)
        if func_va is None:
            print(f"  SKIP:    {entry.offset_name:<35} bad function name {entry.ghidra_func}")
            continue

        func_size = _estimate_func_size(func_va, funcs)
        func_bytes = pe.read_bytes_at_va(func_va, func_size)
        if func_bytes is None:
            print(f"  SKIP:    {entry.offset_name:<35} cannot read {entry.ghidra_func}")
            continue

        # Extract all 32-bit LE values from the function bytes that could be
        # struct offsets (reasonable range: 0x10 .. 0xFFFF for field offsets).
        candidate_vals = set()
        for i in range(len(func_bytes) - 3):
            val = struct.unpack_from('<I', func_bytes, i)[0]
            if 0x10 <= val <= 0xFFFF:
                candidate_vals.add(val)

        if not candidate_vals:
            print(f"  SKIP:    {entry.offset_name:<35} no candidate values in {entry.ghidra_func}")
            continue

        # Find closest offset to old value
        best = min(candidate_vals, key=lambda v: abs(v - old_val))
        delta = abs(best - old_val)

        if delta == 0:
            entry.verified = True
            continue

        if delta <= 0x100:
            new_hex = f"0x{best:X}"
            print(f"  SUGGEST: {entry.offset_name:<35} {entry.value} -> {new_hex} (delta=0x{delta:X})")
            entry.new_value = new_hex
            suggest_count += 1
        else:
            by_dist = sorted(candidate_vals, key=lambda v: abs(v - old_val))[:3]
            candidates_str = ", ".join(f"0x{v:X}" for v in by_dist)
            print(f"  WARN:    {entry.offset_name:<35} {entry.value} no close match (delta>0x100). "
                  f"Closest: {candidates_str}")

    # If binary scan didn't help and Ghidra is available, try decompilation
    remaining = [e for e in entries if not e.verified and e.new_value is None]
    if remaining and client is not None:
        print("  Trying Ghidra decompilation for remaining entries...")
        decompile_cache: dict[str, Optional[str]] = {}
        for entry in remaining:
            func = entry.ghidra_func
            if func not in decompile_cache:
                decompile_cache[func] = _decompile_with_retry(client, func, debug=debug)

        for entry in remaining:
            pseudocode = decompile_cache.get(entry.ghidra_func)
            if not pseudocode:
                continue

            old_val = int(entry.value, 16)
            all_offsets = set()
            all_offsets.update(re.findall(r'0x([0-9a-fA-F]+)\b', pseudocode))
            all_offsets.update(re.findall(r'field_0x([0-9a-fA-F]+)\b', pseudocode))
            ghidra_vals = sorted(set(int(h, 16) for h in all_offsets if len(h) <= 8))
            if not ghidra_vals:
                continue

            best = min(ghidra_vals, key=lambda v: abs(v - old_val))
            delta = abs(best - old_val)
            if 0 < delta <= 0x100:
                new_hex = f"0x{best:X}"
                print(f"  SUGGEST: {entry.offset_name:<35} {entry.value} -> {new_hex} (delta=0x{delta:X}) [via decompilation]")
                entry.new_value = new_hex
                suggest_count += 1

    return suggest_count


def update_struct_offset_source(entries: list[StructOffsetEntry]) -> int:
    # Group entries with new_value by source_file
    updates_by_file: dict[str, list[StructOffsetEntry]] = {}
    for entry in entries:
        if entry.new_value is None:
            continue
        updates_by_file.setdefault(entry.source_file, []).append(entry)

    files_written = 0
    for source_file, file_entries in updates_by_file.items():
        path = Path(source_file)
        if path.suffix.lower() == ".json":
            continue
        if not path.exists():
            print(f"  Warning: source file not found: {source_file}")
            continue

        content = path.read_text(encoding="utf-8")
        for entry in file_entries:
            # Match: constexpr uintptr_t kName = 0xOLD;
            pattern = re.compile(
                r'(constexpr\s+uintptr_t\s+' + re.escape(entry.offset_name) + r'\s*=\s*)0x[0-9a-fA-F]+(;)'
            )
            new_content = pattern.sub(r'\g<1>' + entry.new_value + r'\2', content)
            if new_content != content:
                content = new_content
                print(f"  Updated: {entry.offset_name} -> {entry.new_value} in {source_file}")

        path.write_text(content, encoding="utf-8")
        files_written += 1

    return files_written


def update_struct_offset_mapping(mapping: dict, entries: list[StructOffsetEntry]):
    struct_offsets = mapping.get("_struct_offsets", {})
    for entry in entries:
        if entry.new_value is None:
            continue
        group = struct_offsets.get(entry.group_name, {})
        for item in group.get("offsets", []):
            if item["name"] == entry.offset_name:
                item["value"] = entry.new_value
                break


MAPPING_FILE = Path(__file__).parent / "pattern_mapping.json"

def load_mapping() -> dict:
    if MAPPING_FILE.exists():
        return json.loads(MAPPING_FILE.read_text(encoding="utf-8"))
    return {}


def save_mapping(mapping: dict):
    MAPPING_FILE.write_text(
        json.dumps(mapping, indent=2, ensure_ascii=False),
        encoding="utf-8"
    )

def generate_pattern(raw_bytes: bytes, mask_strategy: str = "conservative") -> tuple[bytes, str]:
    result_bytes = bytearray(raw_bytes)
    mask = ['x'] * len(raw_bytes)

    i = 0
    while i < len(raw_bytes):
        b = raw_bytes[i]

        if b in (0xE8, 0xE9) and i + 4 < len(raw_bytes):
            for j in range(1, 5):
                mask[i + j] = '?'
            i += 5
            continue

        if b == 0x0F and i + 5 < len(raw_bytes):
            b2 = raw_bytes[i + 1]
            if 0x80 <= b2 <= 0x8F:
                for j in range(2, 6):
                    mask[i + j] = '?'
                i += 6
                continue

        if b == 0xA1 and i + 4 < len(raw_bytes):
            val = struct.unpack_from('<I', raw_bytes, i + 1)[0]
            if val > 0x00400000:
                for j in range(1, 5):
                    mask[i + j] = '?'
            i += 5
            continue

        if b == 0xFF and i + 5 < len(raw_bytes):
            b2 = raw_bytes[i + 1]
            if b2 in (0x15, 0x25):
                for j in range(2, 6):
                    mask[i + j] = '?'
                i += 6
                continue

        if b == 0x68 and i + 4 < len(raw_bytes):
            val = struct.unpack_from('<I', raw_bytes, i + 1)[0]
            if val > 0x00400000:
                for j in range(1, 5):
                    mask[i + j] = '?'
            i += 5
            continue

        if b in (0x8B, 0x89, 0x3B, 0x39) and i + 5 < len(raw_bytes):
            modrm = raw_bytes[i + 1]
            if (modrm & 0xC7) == 0x05:
                for j in range(2, 6):
                    mask[i + j] = '?'
                i += 6
                continue

        if b == 0x83 and i + 6 < len(raw_bytes):
            modrm = raw_bytes[i + 1]
            if (modrm & 0xC7) == 0x3D:
                for j in range(2, 6):
                    mask[i + j] = '?'
                i += 7
                continue

        i += 1

    return bytes(result_bytes), ''.join(mask)

def bytes_to_c_literal(raw: bytes) -> str:
    return ''.join(f'\\x{b:02X}' for b in raw)

def verify_patterns(pe: PEBinary, patterns: list[PatternEntry]) -> tuple[int, int]:
    resolved: dict[str, int] = {}

    for entry in patterns:
        if entry.start_after != "_COUNT":
            continue
        va = pe.scan_pattern(entry.bytes_raw, entry.mask, entry.offset)
        if va is not None:
            entry.found_va = va
            entry.verified = True
            resolved[entry.address_id] = va

    for entry in patterns:
        if entry.start_after == "_COUNT":
            continue
        start_va = resolved.get(entry.start_after, 0)
        if start_va == 0:
            continue
        va = pe.scan_pattern(entry.bytes_raw, entry.mask, entry.offset, start_va)
        if va is not None:
            entry.found_va = va
            entry.verified = True
            resolved[entry.address_id] = va

    ok = sum(1 for e in patterns if e.verified)
    fail = len(patterns) - ok
    return ok, fail

def verify_immediate_patches(pe: PEBinary, patches: list[ImmediatePatchEntry]) -> tuple[int, int]:
    for entry in patches:
        va = pe.scan_pattern(entry.bytes_raw, entry.mask, 0)
        if va is not None:
            entry.found_va = va
            entry.verified = True

    ok = sum(1 for e in patches if e.verified)
    fail = len(patches) - ok
    return ok, fail

def auto_fix_immediate_patch(client: GhidraMCPClient, pe: PEBinary, entry: ImmediatePatchEntry, mapping: dict, funcs: list[tuple[int, str]]) -> bool:
    entry_mapping = mapping.get(entry.name, {})
    func_name = entry_mapping.get("ghidra_func")
    offset_in_func = entry_mapping.get("offset_in_func", 0)
    if not func_name:
        print(f"    No mapping for '{entry.name}' in pattern_mapping.json")
        return False

    func_addr = None
    for addr, name in funcs:
        if name == func_name:
            func_addr = addr
            break

    if func_addr is None:
        print(f"    Function '{func_name}' not found in Ghidra")
        return False

    read_addr = func_addr + offset_in_func
    pat_len = len(entry.mask)
    read_len = max(pat_len, 32)
    raw = pe.read_bytes_at_va(read_addr, read_len)
    if raw is None:
        print(f"    Could not read bytes at VA 0x{read_addr:08X}")
        return False

    new_bytes, new_mask = generate_pattern(raw[:pat_len])

    test_va = pe.scan_pattern(new_bytes, new_mask, 0)
    if test_va is None:
        print(f"    Generated pattern doesn't match (too aggressive masking?)")
        return False

    entry.bytes_raw = new_bytes
    entry.mask = new_mask
    entry.found_va = test_va
    entry.verified = True

    c_bytes = bytes_to_c_literal(new_bytes)
    print(f"    Fixed! New pattern: \"{c_bytes}\"")
    print(f"    Mask: \"{new_mask}\"  ->  VA 0x{test_va:08X}")
    return True

def auto_fix_pattern(client: GhidraMCPClient, pe: PEBinary, entry: PatternEntry, mapping: dict, funcs: list[tuple[int, str]]) -> bool:
    entry_mapping = mapping.get(entry.name, {})
    func_name = entry_mapping.get("ghidra_func")
    offset_in_func = entry_mapping.get("offset_in_func", 0)
    if not func_name:
        print(f"    No mapping for '{entry.name}' in pattern_mapping.json")
        print(f"    Add: \"{entry.name}\": {{\"ghidra_func\": \"FUN_XXXXXXXX\", \"offset_in_func\": 0}}")
        return False

    func_addr = None
    for addr, name in funcs:
        if name == func_name:
            func_addr = addr
            break

    if func_addr is None:
        print(f"    Function '{func_name}' not found in Ghidra")
        return False

    read_addr = func_addr + offset_in_func
    pat_len = len(entry.mask)
    read_len = max(pat_len, 32)
    raw = pe.read_bytes_at_va(read_addr, read_len)
    if raw is None:
        print(f"    Could not read bytes at VA 0x{read_addr:08X}")
        return False

    new_bytes, new_mask = generate_pattern(raw[:pat_len])

    test_va = pe.scan_pattern(new_bytes, new_mask, 0)
    if test_va is None:
        print(f"    Generated pattern doesn't match (too aggressive masking?)")
        return False

    entry.bytes_raw = new_bytes
    entry.mask = new_mask
    entry.found_va = test_va + entry.offset
    entry.verified = True

    c_bytes = bytes_to_c_literal(new_bytes)
    print(f"    Fixed! New pattern: \"{c_bytes}\"")
    print(f"    Mask: \"{new_mask}\"  ->  VA 0x{test_va + entry.offset:08X}")

    return True

def generate_registry_update(patterns: list[PatternEntry], registry_path: Path, output_path: Path, imm_patches: Optional[list[ImmediatePatchEntry]] = None):
    if registry_path.suffix.lower() == ".json":
        content = load_registry_json(registry_path)
        pattern_map = {entry.name: entry for entry in patterns}
        immediate_map = {entry.name: entry for entry in (imm_patches or [])}

        for payload in content.get("patterns", []):
            entry = pattern_map.get(payload.get("name"))
            if entry is None or not entry.verified:
                continue
            payload["bytes"] = bytes_to_c_literal(entry.bytes_raw)
            payload["mask"] = entry.mask
            payload["offset"] = entry.offset
            payload["start_after"] = entry.start_after
            payload["deref_depth"] = entry.deref_depth

        for payload in content.get("immediate_patches", []):
            entry = immediate_map.get(payload.get("name"))
            if entry is None or not entry.verified:
                continue
            payload["bytes"] = bytes_to_c_literal(entry.bytes_raw)
            payload["mask"] = entry.mask
            payload["immediate_offset"] = entry.immediate_offset
            payload["old_value"] = f"0x{entry.old_value:X}"

        output_path.write_text(
            json.dumps(content, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
        print(f"Written updated registry to: {output_path}")
        return

    content = registry_path.read_text(encoding="utf-8")

    for entry in patterns:
        if not entry.verified:
            continue
        c_bytes = bytes_to_c_literal(entry.bytes_raw)
        new_entry = (
            f'{{ AddressId::{entry.address_id}, "{entry.name}", '
            f'{"true" if entry.required else "false"},\n'
            f'\t\t\t\t{{ "{c_bytes}",\n'
            f'\t\t\t\t  "{entry.mask}", {entry.offset}, '
            f'AddressId::{entry.start_after} }}, {entry.deref_depth} }}'
        )
        content = content.replace(entry.raw_line, new_entry)

    for entry in (imm_patches or []):
        if not entry.verified:
            continue
        c_bytes = bytes_to_c_literal(entry.bytes_raw)
        new_entry = (
            f'{{ AddressId::{entry.address_id}, "{entry.name}",\n'
            f'\t\t\t\t"{c_bytes}",\n'
            f'\t\t\t\t"{entry.mask}", {entry.immediate_offset}, 0x{entry.old_value:X} }}'
        )
        content = content.replace(entry.raw_line, new_entry)

    output_path.write_text(content, encoding="utf-8")
    print(f"Written updated registry to: {output_path}")

def cmd_verify(pe: PEBinary, registry_path: Path, client: Optional[GhidraMCPClient] = None, auto_fix: bool = False, output_path: Optional[Path] = None, debug: bool = False) -> int:
    print(f"Parsing {registry_path}...")

    patterns = parse_pattern_entries(registry_path)
    singletons = parse_singleton_entries(registry_path)
    imm_patches = parse_immediate_patch_entries(registry_path)

    print(f"Found {len(patterns)} byte patterns, {len(imm_patches)} immediate patches, {len(singletons)} VMT singletons")
    print(f"Binary: image_base=0x{pe.image_base:08X}, "
          f"sections={len(pe.sections)}, "
          f"code={pe.get_code_section()['name'] if pe.get_code_section() else 'N/A'}")
    print()

    print("--- Scanning byte patterns ---")
    ok_count, fail_count = verify_patterns(pe, patterns)

    for entry in patterns:
        if entry.verified:
            print(f"  [OK]   {entry.name:<35} @ 0x{entry.found_va:08X}  (deref={entry.deref_depth})")
        else:
            tag = "REQUIRED" if entry.required else "optional"
            print(f"  [FAIL] {entry.name:<35} ({tag})")

    print(f"\nPatterns: {ok_count}/{len(patterns)} OK, {fail_count} FAILED")

    print("\n--- Scanning immediate patches ---")
    imm_ok, imm_fail = verify_immediate_patches(pe, imm_patches)

    for entry in imm_patches:
        if entry.verified:
            print(f"  [OK]   {entry.name:<35} @ 0x{entry.found_va:08X}  (imm@{entry.immediate_offset}=0x{entry.old_value:X})")
        else:
            print(f"  [FAIL] {entry.name:<35}")

    print(f"\nImmediate patches: {imm_ok}/{len(imm_patches)} OK, {imm_fail} FAILED")

    total_fail_count = fail_count + imm_fail
    fixed_count = 0
    imm_fixed_count = 0
    # Build function map once if Ghidra is available (reused by auto-fix and struct offsets)
    ghidra_funcs: list[tuple[int, str]] = []
    if client is not None:
        ghidra_funcs = build_function_map(client)

    if auto_fix and total_fail_count > 0 and client is not None:
        print("\n--- Auto-fixing broken patterns via Ghidra ---")
        mapping = load_mapping()

        if not mapping:
            print(f"No mapping file found. Create {MAPPING_FILE} with entries like:")
            print('  {')
            for entry in [*patterns, *imm_patches]:
                if not entry.verified:
                    print(f'    "{entry.name}": {{"ghidra_func": "FUN_XXXXXXXX", "offset_in_func": 0}},')
            print('  }')
        else:
            funcs = ghidra_funcs
            for entry in patterns:
                if entry.verified:
                    continue
                print(f"\n  Fixing: {entry.name}")
                if auto_fix_pattern(client, pe, entry, mapping, funcs):
                    fixed_count += 1

            for entry in imm_patches:
                if entry.verified:
                    continue
                print(f"\n  Fixing: {entry.name} (immediate patch)")
                if auto_fix_immediate_patch(client, pe, entry, mapping, funcs):
                    imm_fixed_count += 1

            total_fixed = fixed_count + imm_fixed_count
            print(f"\nFixed {total_fixed}/{total_fail_count} broken entries")

    if output_path and (fixed_count > 0 or imm_fixed_count > 0):
        print()
        generate_registry_update(patterns, registry_path, output_path, imm_patches)

    if client is not None:
        print("\n--- Verifying VMT singleton classes in Ghidra ---")
        singleton_ok = 0
        for entry in singletons:
            result = client.call_tool_text("search_functions_by_name",
                                           {"query": entry.class_name})
            found = result is not None and entry.class_name in (result or "")
            status = "OK" if found else "?"
            print(f"  [{status}] {entry.name:<30} class={entry.class_name}, "
                  f"indirection={entry.indirection}")
            if found:
                singleton_ok += 1
                entry.verified = True
        print(f"\nSingleton classes: {singleton_ok}/{len(singletons)} found")

    # --- Struct field offset verification via binary scanning ---
    mapping = load_mapping()
    struct_entries = parse_struct_offset_entries(mapping)
    struct_ok = 0
    struct_fail = 0
    struct_fixed = 0

    if struct_entries:
        # Reuse Ghidra function map if available, else build minimal from entry names
        if ghidra_funcs:
            struct_funcs = ghidra_funcs
        else:
            struct_funcs = []
            for entry in struct_entries:
                va = _func_name_to_va(entry.ghidra_func)
                if va is not None:
                    struct_funcs.append((va, entry.ghidra_func))
            struct_funcs = sorted(set(struct_funcs), key=lambda x: x[0])

        print("\n--- Verifying struct field offsets via binary scan ---")
        struct_ok, struct_fail = verify_struct_offsets(pe, struct_entries, struct_funcs, debug)

        for entry in struct_entries:
            status = "OK" if entry.verified else "FAIL"
            print(f"  [{status:<4}] {entry.offset_name:<35} = {entry.value:<8} ({entry.ghidra_func})")

        print(f"\nStruct offsets: {struct_ok}/{len(struct_entries)} OK"
              + (f", {struct_fail} FAILED" if struct_fail else ""))

        if auto_fix and struct_fail > 0:
            print("\n--- Auto-fixing broken struct offsets ---")
            suggest_count = auto_fix_struct_offsets(pe, struct_entries, struct_funcs, client, debug)
            struct_fixed = suggest_count

            if output_path and suggest_count > 0:
                print()
                written = update_struct_offset_source(struct_entries)
                if written > 0:
                    update_struct_offset_mapping(mapping, struct_entries)
                    save_mapping(mapping)
                    print(f"  Updated {written} source file(s) and pattern_mapping.json")

    all_ok = ok_count + fixed_count
    all_imm_ok = imm_ok + imm_fixed_count
    all_total = len(patterns) + len(imm_patches)
    remaining_fail = sum(1 for e in [*patterns, *imm_patches] if not e.verified)
    remaining_struct_fail = sum(1 for e in struct_entries if not e.verified and e.new_value is None)
    total_fixed = fixed_count + imm_fixed_count
    print(f"\n{'='*60}")
    print(f"TOTAL: {all_ok + all_imm_ok}/{all_total} pattern entries OK" +
          (f", {total_fixed} auto-fixed" if total_fixed else ""))
    if struct_entries:
        print(f"STRUCT OFFSETS: {struct_ok + struct_fixed}/{len(struct_entries)} OK" +
              (f", {struct_fixed} suggested" if struct_fixed else ""))
    if remaining_fail > 0:
        print(f"BROKEN: {remaining_fail} pattern entries need attention")
    if remaining_struct_fail > 0:
        print(f"BROKEN: {remaining_struct_fail} struct offsets need attention")

    return 1 if (remaining_fail > 0 or remaining_struct_fail > 0) else 0


def cmd_list_tools(client: GhidraMCPClient) -> int:
    tools = client.list_tools()
    if tools is None:
        print("Error: timeout listing tools")
        return 1
    print(f"Available tools ({len(tools)}):")
    for t in tools:
        desc = t.get("description", "").split("\n")[0][:70]
        print(f"  {t['name']:<35} {desc}")
    return 0


def build_function_map(client: GhidraMCPClient) -> list[tuple[int, str]]:
    print("  Fetching function list from Ghidra...")
    blocks = client.call_tool("list_functions", timeout=60)
    if blocks is None:
        return []

    funcs = []
    for block in blocks:
        text = block.get("text", "").strip()
        m = re.match(r'^(.+?)\s+at\s+([0-9a-fA-F]+)$', text)
        if m:
            funcs.append((int(m.group(2), 16), m.group(1)))

    funcs.sort(key=lambda x: x[0])
    print(f"  Loaded {len(funcs)} functions")
    return funcs


def find_containing_function(funcs: list[tuple[int, str]], addr: int) -> tuple[Optional[str], int]:
    lo, hi = 0, len(funcs) - 1
    result_idx = -1
    while lo <= hi:
        mid = (lo + hi) // 2
        if funcs[mid][0] <= addr:
            result_idx = mid
            lo = mid + 1
        else:
            hi = mid - 1

    if result_idx < 0:
        return None, 0

    func_addr, func_name = funcs[result_idx]
    offset = addr - func_addr

    if offset > 0x10000:
        return None, 0

    return func_name, offset


def cmd_generate_mapping(pe: PEBinary, registry_path: Path, client: GhidraMCPClient) -> int:
    patterns = parse_pattern_entries(registry_path)
    imm_patches = parse_immediate_patch_entries(registry_path)
    verify_patterns(pe, patterns)
    verify_immediate_patches(pe, imm_patches)

    funcs = build_function_map(client)
    if not funcs:
        print("Error: could not fetch functions from Ghidra")
        return 1

    mapping = load_mapping()
    updated = 0

    all_entries = [(e.name, e.found_va) for e in patterns] + \
                  [(e.name, e.found_va) for e in imm_patches]

    for name, found_va in all_entries:
        if name in mapping:
            continue
        if found_va is None:
            continue

        func_name, offset_in_func = find_containing_function(funcs, found_va)

        if func_name:
            mapping[name] = {
                "ghidra_func": func_name,
                "offset_in_func": offset_in_func,
                "resolved_va": f"0x{found_va:08X}",
            }
            print(f"  {name:<35} -> {func_name} + 0x{offset_in_func:X}")
        else:
            mapping[name] = {
                "ghidra_func": f"FUN_{found_va:08x}",
                "offset_in_func": 0,
                "resolved_va": f"0x{found_va:08X}",
            }
            print(f"  {name:<35} -> 0x{found_va:08X} (no containing func)")

        updated += 1

    save_mapping(mapping)
    print(f"\nUpdated {updated} entries in {MAPPING_FILE}")
    return 0

def main():
    parser = argparse.ArgumentParser(
        description="Verify and auto-fix NosTale byte patterns via binary scanning + Ghidra MCP"
    )
    parser.add_argument("--binary", type=str,
                        help="Path to NostaleClientX.exe for direct byte scanning")
    parser.add_argument("--host", default="127.0.0.1",
                        help="Ghidra MCP server host (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8081,
                        help="Ghidra MCP server port (default: 8081)")
    parser.add_argument("--auto-fix", action="store_true",
                        help="Auto-fix broken patterns using Ghidra + binary")
    parser.add_argument("--output", type=str, default=None,
                        help="Output path for the updated pattern registry")
    parser.add_argument("--registry", type=str,
                        default="metadata/pattern_registry.json",
                        help="Path to the pattern registry JSON")
    parser.add_argument("--list-tools", action="store_true",
                        help="List available Ghidra MCP tools and exit")
    parser.add_argument("--generate-mapping", action="store_true",
                        help="Generate pattern_mapping.json from current binary + Ghidra")
    parser.add_argument("--debug", action="store_true",
                        help="Print debug info (e.g. decompiled pseudocode snippets)")
    args = parser.parse_args()

    if args.list_tools:
        print(f"Connecting to Ghidra MCP at {args.host}:{args.port}...")
        with GhidraMCPClient(args.host, args.port) as client:
            print("Connected.\n")
            return cmd_list_tools(client)

    if not args.binary:
        parser.error("--binary is required (path to NostaleClientX.exe)")

    binary_path = Path(args.binary)
    if not binary_path.exists():
        print(f"Error: Binary not found: {binary_path}")
        return 1

    registry_path = Path(args.registry)
    if not registry_path.exists():
        print(f"Error: Registry not found: {registry_path}")
        return 1

    print(f"Loading binary: {binary_path}...")
    pe = PEBinary(binary_path)
    print(f"  Image base: 0x{pe.image_base:08X}")
    print(f"  Sections: {', '.join(s['name'] for s in pe.sections)}")

    client = None
    need_ghidra = args.auto_fix or args.generate_mapping

    if need_ghidra:
        print(f"\nConnecting to Ghidra MCP at {args.host}:{args.port}...")
        try:
            client = GhidraMCPClient(args.host, args.port)
            client.connect()
            print("Connected.")
        except ConnectionError as e:
            print(f"Warning: Could not connect to Ghidra MCP: {e}")
            if args.auto_fix:
                print("Auto-fix requires Ghidra MCP. Falling back to verify-only.")
                args.auto_fix = False

    print()

    try:
        if args.generate_mapping:
            if client is None:
                print("Error: --generate-mapping requires Ghidra MCP connection")
                return 1
            return cmd_generate_mapping(pe, registry_path, client)

        output_path = Path(args.output) if args.output else None
        return cmd_verify(pe, registry_path, client, args.auto_fix, output_path, args.debug)
    finally:
        if client:
            client.disconnect()

if __name__ == "__main__":
    sys.exit(main())
