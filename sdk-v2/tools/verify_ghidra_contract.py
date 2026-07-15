from __future__ import annotations

import argparse
import hashlib
import json
import bisect
import re
import struct
import sys
import tomllib
from pathlib import Path


class PeImage:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        pe_offset = struct.unpack_from("<I", self.data, 0x3C)[0]
        if self.data[pe_offset : pe_offset + 4] != b"PE\0\0":
            raise ValueError("invalid PE signature")
        section_count = struct.unpack_from("<H", self.data, pe_offset + 6)[0]
        optional_size = struct.unpack_from("<H", self.data, pe_offset + 20)[0]
        optional = pe_offset + 24
        magic = struct.unpack_from("<H", self.data, optional)[0]
        image_base_offset = optional + (28 if magic == 0x10B else 24)
        image_base_format = "<I" if magic == 0x10B else "<Q"
        self.image_base = struct.unpack_from(image_base_format, self.data, image_base_offset)[0]
        section_table = optional + optional_size
        self.sections: list[dict[str, int | str]] = []
        for index in range(section_count):
            offset = section_table + index * 40
            name = self.data[offset : offset + 8].split(b"\0", 1)[0].decode("ascii", errors="replace")
            virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from(
                "<IIII", self.data, offset + 8
            )
            characteristics = struct.unpack_from("<I", self.data, offset + 36)[0]
            self.sections.append(
                {
                    "name": name,
                    "virtual_address": virtual_address,
                    "virtual_size": virtual_size,
                    "raw_offset": raw_offset,
                    "raw_size": raw_size,
                    "characteristics": characteristics,
                }
            )

    def section_for_va(self, va: int) -> dict[str, int | str] | None:
        rva = va - self.image_base
        for section in self.sections:
            start = int(section["virtual_address"])
            size = max(int(section["virtual_size"]), int(section["raw_size"]))
            if start <= rva < start + size:
                return section
        return None

    def contains_va(self, va: int) -> bool:
        return self.section_for_va(va) is not None

    def read_va(self, va: int, size: int) -> bytes | None:
        rva = va - self.image_base
        for section in self.sections:
            start = int(section["virtual_address"])
            raw_offset = int(section["raw_offset"])
            raw_size = int(section["raw_size"])
            if start <= rva and rva + size <= start + raw_size:
                offset = raw_offset + (rva - start)
                return self.data[offset : offset + size]
        return None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--client", type=Path, required=True)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--limit", type=int, default=0)
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parents[2]
    sys.path.insert(0, str(repo_root))
    from scripts.ghidra_mcp_client import GhidraMCPClient

    with args.manifest.open("rb") as stream:
        manifest = tomllib.load(stream)

    client_bytes = args.client.read_bytes()
    client_sha256 = hashlib.sha256(client_bytes).hexdigest().upper()
    expected_sha256 = str(manifest["fingerprint"]["sha256"]).upper()
    if client_sha256 != expected_sha256:
        raise SystemExit(f"client SHA256 mismatch: expected {expected_sha256}, got {client_sha256}")
    image = PeImage(args.client)

    entries = list(manifest.get("symbols", {}).items())
    if args.limit > 0:
        entries = entries[: args.limit]

    results: list[dict[str, object]] = []
    with GhidraMCPClient() as client:
        function_listing = client.call_tool_text("list_functions", {}, timeout=90) or ""
        functions: list[tuple[int, str]] = []
        for line in function_listing.splitlines():
            match = re.fullmatch(r"(.+) at ([0-9a-fA-F]{8,16})", line.strip())
            if match:
                functions.append((int(match.group(2), 16), match.group(1)))
        functions.sort()
        function_addresses = [address for address, _ in functions]
        function_cache: dict[int, tuple[str, int, int, str] | None] = {}

        for name, symbol in entries:
            expected_function = str(symbol.get("ghidra_func", ""))
            resolved_va = int(symbol["resolved_va"])
            address = f"0x{resolved_va:08X}"
            section = image.section_for_va(resolved_va)
            address_valid = section is not None
            executable = bool(section and int(section["characteristics"]) & 0x20000000)
            actual_function = ""
            actual_entry = 0
            actual_end = 0
            response = ""
            function_valid = not executable
            if executable and function_addresses:
                position = bisect.bisect_right(function_addresses, resolved_va) - 1
                if position >= 0:
                    candidate_entry, candidate_name = functions[position]
                    if candidate_entry not in function_cache:
                        candidate_response = client.call_tool_text(
                            "get_function_by_address",
                            {"address": f"0x{candidate_entry:08X}"},
                            timeout=30,
                        ) or ""
                        body = re.search(
                            r"Function: (.+?) at ([0-9a-fA-F]+).*?Body: ([0-9a-fA-F]+) - ([0-9a-fA-F]+)",
                            candidate_response,
                            flags=re.DOTALL,
                        )
                        function_cache[candidate_entry] = (
                            (body.group(1), int(body.group(3), 16), int(body.group(4), 16), candidate_response)
                            if body else None
                        )
                    cached = function_cache[candidate_entry]
                    if cached:
                        actual_function, actual_entry, actual_end, response = cached
                        function_valid = actual_entry <= resolved_va <= actual_end
            expected_bytes = bytes.fromhex(str(symbol.get("expected_bytes", "")))
            actual_bytes = image.read_va(resolved_va, len(expected_bytes)) if expected_bytes else b""
            bytes_valid = not expected_bytes or actual_bytes == expected_bytes
            verified = address_valid and function_valid and bytes_valid
            reasons = []
            if not address_valid:
                reasons.append("address_outside_image")
            if not function_valid:
                reasons.append("no_containing_ghidra_function")
            if not bytes_valid:
                reasons.append("byte_mismatch")
            reason = "verified" if verified else ",".join(reasons)
            results.append(
                {
                    "name": name,
                    "address": address,
                    "expected_function": expected_function,
                    "actual_function": actual_function,
                    "actual_function_entry": f"0x{actual_entry:08X}" if actual_entry else None,
                    "actual_function_end": f"0x{actual_end:08X}" if actual_end else None,
                    "function_annotation_matches": not expected_function or expected_function == actual_function,
                    "section": section["name"] if section else None,
                    "expected_bytes": expected_bytes.hex().upper(),
                    "actual_bytes": actual_bytes.hex().upper() if actual_bytes is not None else None,
                    "verified": verified,
                    "reason": reason,
                    "response": response.strip(),
                }
            )

    report = {
        "client_sha256": client_sha256,
        "checked": len(results),
        "verified": sum(bool(row["verified"]) for row in results),
        "mismatches": [row for row in results if not row["verified"]],
        "results": results,
    }
    rendered = json.dumps(report, indent=2)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(rendered + "\n", encoding="utf-8")
    print(rendered)
    return 0 if not report["mismatches"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
