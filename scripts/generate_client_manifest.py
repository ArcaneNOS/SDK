#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import pathlib
import re
import struct
from datetime import datetime, timezone
from typing import Optional

BARE_KEY_RE = re.compile(r"^[A-Za-z0-9_-]+$")


def parse_int(text: str) -> int:
    return int(text, 0)


def sha256(path: pathlib.Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        while True:
            chunk = handle.read(1024 * 1024)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest().upper()


def load_json(path: pathlib.Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def parse_c_string(value: str) -> bytes:
    result = bytearray()
    index = 0
    while index < len(value):
        if value[index] == "\\" and index + 1 < len(value):
            if value[index + 1] == "x" and index + 3 < len(value):
                result.append(int(value[index + 2 : index + 4], 16))
                index += 4
                continue
            if value[index + 1] == "\\":
                result.append(ord("\\"))
                index += 2
                continue
            if value[index + 1] == "0":
                result.append(0)
                index += 2
                continue
            result.append(ord(value[index + 1]))
            index += 2
            continue

        result.append(ord(value[index]))
        index += 1

    return bytes(result)


class PEBinary:
    def __init__(self, path: pathlib.Path) -> None:
        self.data = path.read_bytes()
        self._parse_headers()

    def _parse_headers(self) -> None:
        pe_offset = struct.unpack_from("<I", self.data, 0x3C)[0]
        section_count = struct.unpack_from("<H", self.data, pe_offset + 6)[0]
        optional_header_size = struct.unpack_from("<H", self.data, pe_offset + 20)[0]
        self.image_base = struct.unpack_from("<I", self.data, pe_offset + 0x34)[0]

        section_offset = pe_offset + 24 + optional_header_size
        self.sections: list[dict[str, int | str]] = []
        for index in range(section_count):
            offset = section_offset + index * 40
            name = self.data[offset : offset + 8].rstrip(b"\x00").decode(
                "ascii",
                errors="replace",
            )
            virtual_size = struct.unpack_from("<I", self.data, offset + 8)[0]
            virtual_address = struct.unpack_from("<I", self.data, offset + 12)[0]
            raw_size = struct.unpack_from("<I", self.data, offset + 16)[0]
            raw_ptr = struct.unpack_from("<I", self.data, offset + 20)[0]
            characteristics = struct.unpack_from("<I", self.data, offset + 36)[0]
            self.sections.append(
                {
                    "name": name,
                    "virtual_size": virtual_size,
                    "virtual_address": virtual_address,
                    "raw_size": raw_size,
                    "raw_ptr": raw_ptr,
                    "characteristics": characteristics,
                }
            )

    def executable_section(self) -> dict[str, int | str]:
        for section in self.sections:
            if int(section["characteristics"]) & 0x2000_0000:
                return section
        raise RuntimeError("portable executable has no executable section")

    def scan_pattern(
        self,
        pattern_bytes: bytes,
        mask: str,
        offset: int = 0,
        start_va: int = 0,
    ) -> Optional[int]:
        section = self.executable_section()
        raw_ptr = int(section["raw_ptr"])
        raw_size = int(section["raw_size"])
        section_data = self.data[raw_ptr : raw_ptr + raw_size]
        section_start_va = self.image_base + int(section["virtual_address"])
        pattern_len = len(mask)

        scan_start = 0
        if start_va > section_start_va:
            scan_start = start_va - section_start_va

        for index in range(scan_start, len(section_data) - pattern_len + 1):
            for sub_index, mask_value in enumerate(mask):
                if (
                    mask_value == "x"
                    and section_data[index + sub_index] != pattern_bytes[sub_index]
                ):
                    break
            else:
                return section_start_va + index + offset

        return None

    def match_pattern_at_va(
        self,
        pattern_bytes: bytes,
        mask: str,
        virtual_address: int,
    ) -> bool:
        pattern_len = len(mask)

        for section in self.sections:
            section_va = self.image_base + int(section["virtual_address"])
            section_size = int(section["raw_size"])
            if virtual_address < section_va:
                continue

            section_offset = virtual_address - section_va
            if section_offset + pattern_len > section_size:
                continue

            raw_ptr = int(section["raw_ptr"]) + section_offset
            chunk = self.data[raw_ptr : raw_ptr + pattern_len]
            return all(
                mask_value != "x" or chunk[index] == pattern_bytes[index]
                for index, mask_value in enumerate(mask)
            )

        return False


def parse_layouts_from_metadata(repo_root: pathlib.Path) -> dict[str, dict]:
    metadata_path = repo_root / "metadata" / "layouts.json"
    if not metadata_path.exists():
        return {}

    payload = load_json(metadata_path)
    layouts: dict[str, dict] = {}
    for name, entry in payload.get("layouts", {}).items():
        layouts[name] = {
            "size": entry.get("size"),
            "offsets": dict(entry.get("offsets", {})),
            "source_file": entry.get("source_file", "metadata/layouts.json"),
        }
    return layouts


def parse_layouts(repo_root: pathlib.Path) -> dict[str, dict]:
    return parse_layouts_from_metadata(repo_root)


def parse_singletons_from_metadata(repo_root: pathlib.Path) -> dict[str, dict]:
    registry_path = repo_root / "metadata" / "pattern_registry.json"
    if not registry_path.exists():
        return {}

    registry = load_json(registry_path)
    singletons: dict[str, dict] = {}
    for entry in registry.get("singletons", []):
        singletons[entry["name"]] = {
            "class_name": entry["class_name"],
            "indirection": int(entry["indirection"]),
        }
    return singletons


def parse_singletons(repo_root: pathlib.Path) -> dict[str, dict]:
    return parse_singletons_from_metadata(repo_root)


def parse_pattern_deref_depths_from_metadata(repo_root: pathlib.Path) -> dict[str, int]:
    registry_path = repo_root / "metadata" / "pattern_registry.json"
    if not registry_path.exists():
        return {}

    registry = load_json(registry_path)
    return {
        entry["name"]: int(entry.get("deref_depth", 0))
        for entry in registry.get("patterns", [])
    }


def parse_pattern_deref_depths(repo_root: pathlib.Path) -> dict[str, int]:
    return parse_pattern_deref_depths_from_metadata(repo_root)


def parse_registry_patterns(repo_root: pathlib.Path) -> list[dict]:
    registry_path = repo_root / "metadata" / "pattern_registry.json"
    if not registry_path.exists():
        return []
    return load_json(registry_path).get("patterns", [])


def load_pattern_mapping(repo_root: pathlib.Path) -> tuple[dict[str, dict], dict[str, dict]]:
    mapping_path = repo_root / "scripts" / "pattern_mapping.json"
    raw = load_json(mapping_path)
    struct_offsets = raw.pop("_struct_offsets", {})
    return raw, struct_offsets


def merge_struct_offsets(layouts: dict[str, dict], struct_offsets: dict[str, dict]) -> None:
    for struct_name, payload in struct_offsets.items():
        entry = layouts.setdefault(
            struct_name,
            {
                "size": None,
                "offsets": {},
                "source_file": payload.get("source_file", "scripts/pattern_mapping.json"),
            },
        )
        entry["source_file"] = payload.get("source_file", entry["source_file"])
        for offset in payload.get("offsets", []):
            entry["offsets"][offset["name"]] = parse_int(offset["value"])


def dump_string(value: str) -> str:
    escaped = value.replace("\\", "\\\\").replace('"', '\\"')
    return f'"{escaped}"'


def dump_key(value: str) -> str:
    if BARE_KEY_RE.match(value):
        return value
    return dump_string(value)


def resolve_symbol_addresses(
    repo_root: pathlib.Path,
    executable: pathlib.Path,
    symbols: dict[str, dict],
) -> None:
    patterns = parse_registry_patterns(repo_root)
    if not patterns:
        return

    binary = PEBinary(executable)
    resolved_by_id: dict[str, int] = {"_COUNT": 0}

    for entry in patterns:
        payload = symbols.setdefault(entry["name"], {})
        pattern_bytes = parse_c_string(entry["bytes"])
        mask = entry["mask"]

        explicit_resolved_va = payload.get("resolved_va")
        if explicit_resolved_va:
            explicit_anchor_va = parse_int(str(explicit_resolved_va))
            explicit_scan_va = explicit_anchor_va - int(payload.get("offset_in_func", 0))
            if binary.match_pattern_at_va(pattern_bytes, mask, explicit_scan_va):
                resolved_by_id[entry["address_id"]] = explicit_anchor_va
                payload["resolved_va"] = f"0x{explicit_anchor_va:08X}"
                continue

        start_va = resolved_by_id.get(entry.get("start_after", "_COUNT"), 0)
        resolved_va = binary.scan_pattern(
            pattern_bytes,
            mask,
            int(entry.get("offset", 0)),
            start_va,
        )

        if resolved_va is None:
            if entry.get("required", False):
                raise RuntimeError(f"unable to resolve required symbol {entry['name']}")
            continue

        resolved_by_id[entry["address_id"]] = resolved_va
        payload["resolved_va"] = f"0x{resolved_va:08X}"


def emit_manifest(
    repo_root: pathlib.Path,
    executable: pathlib.Path,
    file_version: str,
    output_path: pathlib.Path,
) -> None:
    symbols, struct_offsets = load_pattern_mapping(repo_root)
    resolve_symbol_addresses(repo_root, executable, symbols)
    layouts = parse_layouts(repo_root)
    merge_struct_offsets(layouts, struct_offsets)
    singletons = parse_singletons(repo_root)
    deref_depths = parse_pattern_deref_depths(repo_root)

    lines: list[str] = []
    lines.append("[metadata]")
    lines.append(f"sdk_name = {dump_string('Arcane SDK')}")
    lines.append(f"generator = {dump_string('scripts/generate_client_manifest.py')}")
    lines.append(f"generated_at_utc = {dump_string(datetime.now(timezone.utc).isoformat())}")
    lines.append(f"target_triple = {dump_string('i686-pc-windows-msvc')}")
    lines.append("")
    lines.append("[fingerprint]")
    lines.append(f"executable_name = {dump_string(executable.name)}")
    lines.append(f"file_version = {dump_string(file_version)}")
    lines.append(f"sha256 = {dump_string(sha256(executable))}")
    lines.append(f"disk_size = {executable.stat().st_size}")
    lines.append("preferred_base_address = 0x00400000")
    lines.append("")

    for name, payload in sorted(symbols.items()):
        lines.append(f"[symbols.{dump_key(name)}]")
        lines.append(f"resolved_va = {payload['resolved_va']}")
        lines.append(f"deref_depth = {deref_depths.get(name, 0)}")
        ghidra_func = payload.get("ghidra_func")
        if ghidra_func:
            lines.append(f"ghidra_func = {dump_string(ghidra_func)}")
        offset_in_func = payload.get("offset_in_func")
        if offset_in_func is not None:
            lines.append(f"offset_in_func = {offset_in_func}")
        lines.append("")

    for name, payload in sorted(singletons.items()):
        lines.append(f"[singletons.{dump_key(name)}]")
        lines.append(f"class_name = {dump_string(payload['class_name'])}")
        lines.append(f"indirection = {payload['indirection']}")
        lines.append("")

    for name, payload in sorted(layouts.items()):
        table_name = dump_key(name)
        lines.append(f"[layouts.{table_name}]")
        if payload.get("size") is not None:
            lines.append(f"size = {payload['size']}")
        lines.append(f"source_file = {dump_string(payload['source_file'])}")
        lines.append("")
        offsets = payload.get("offsets", {})
        if offsets:
            lines.append(f"[layouts.{table_name}.offsets]")
            for field_name, field_value in sorted(offsets.items()):
                lines.append(f"{field_name} = {field_value}")
            lines.append("")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text("\n".join(lines).rstrip() + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Generate the Arcane client manifest from repo metadata."
    )
    parser.add_argument(
        "--repo-root",
        type=pathlib.Path,
        default=pathlib.Path(__file__).resolve().parents[1],
    )
    parser.add_argument("--client-exe", type=pathlib.Path, required=True)
    parser.add_argument("--file-version", required=True)
    parser.add_argument("--output", type=pathlib.Path, required=True)
    args = parser.parse_args()

    emit_manifest(
        repo_root=args.repo_root.resolve(),
        executable=args.client_exe.resolve(),
        file_version=args.file_version,
        output_path=args.output.resolve(),
    )


if __name__ == "__main__":
    main()
