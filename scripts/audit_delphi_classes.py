#!/usr/bin/env python3
from __future__ import annotations

import argparse
import re
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Tuple

@dataclass(frozen=True)
class Section:
    name: str
    virtual_address: int
    virtual_size: int
    raw_ptr: int
    raw_size: int

@dataclass(frozen=True)
class ClassRuntimeInfo:
    class_name: str
    class_size: int
    name_off: int
    name_va: int
    name_ptr_off: int

@dataclass(frozen=True)
class FirstOffsetInfo:
    class_name: str
    base_class: str
    offset: int
    header_path: Path
    line_no: int

class PEBinary:
    def __init__(self, exe_path: Path):
        self.path = exe_path
        self.data = exe_path.read_bytes()
        self.image_base: int = 0
        self.size_of_image: int = 0
        self.sections: List[Section] = []
        self._parse_headers()

    def _parse_headers(self) -> None:
        if len(self.data) < 0x100:
            raise ValueError("File too small to be a valid PE")

        e_lfanew = struct.unpack_from("<I", self.data, 0x3C)[0]
        if self.data[e_lfanew : e_lfanew + 4] != b"PE\x00\x00":
            raise ValueError("Invalid PE signature")

        number_of_sections = struct.unpack_from("<H", self.data, e_lfanew + 6)[0]
        optional_header_size = struct.unpack_from("<H", self.data, e_lfanew + 20)[0]
        optional_off = e_lfanew + 24

        magic = struct.unpack_from("<H", self.data, optional_off)[0]
        if magic == 0x10B:
            self.image_base = struct.unpack_from("<I", self.data, optional_off + 0x1C)[0]
            self.size_of_image = struct.unpack_from("<I", self.data, optional_off + 0x38)[0]
        elif magic == 0x20B:
            self.image_base = struct.unpack_from("<Q", self.data, optional_off + 0x18)[0]
            self.size_of_image = struct.unpack_from("<I", self.data, optional_off + 0x38)[0]
        else:
            raise ValueError(f"Unsupported PE optional header magic 0x{magic:X}")

        sections_off = optional_off + optional_header_size
        for i in range(number_of_sections):
            off = sections_off + (i * 40)
            name = self.data[off : off + 8].rstrip(b"\x00").decode("ascii", errors="replace")
            virtual_size = struct.unpack_from("<I", self.data, off + 8)[0]
            virtual_address = struct.unpack_from("<I", self.data, off + 12)[0]
            raw_size = struct.unpack_from("<I", self.data, off + 16)[0]
            raw_ptr = struct.unpack_from("<I", self.data, off + 20)[0]
            self.sections.append(
                Section(
                    name=name,
                    virtual_address=virtual_address,
                    virtual_size=virtual_size,
                    raw_ptr=raw_ptr,
                    raw_size=raw_size,
                )
            )

    def _u32_at(self, off: int) -> Optional[int]:
        if off < 0 or (off + 4) > len(self.data):
            return None
        return struct.unpack_from("<I", self.data, off)[0]

    def section_for_off(self, off: int) -> Optional[Section]:
        for sec in self.sections:
            if sec.raw_size == 0:
                continue
            if sec.raw_ptr <= off < (sec.raw_ptr + sec.raw_size):
                return sec
        return None

    def off_to_va(self, off: int) -> Optional[int]:
        sec = self.section_for_off(off)
        if sec is None:
            return None
        rva = sec.virtual_address + (off - sec.raw_ptr)
        return self.image_base + rva

    def va_to_off(self, va: int) -> Optional[int]:
        rva = va - self.image_base
        for sec in self.sections:
            span = max(sec.virtual_size, sec.raw_size)
            if sec.virtual_address <= rva < (sec.virtual_address + span):
                delta = rva - sec.virtual_address
                if delta < sec.raw_size:
                    return sec.raw_ptr + delta
                return None
        return None

    def find_class_runtime_info(self, class_name: str) -> Optional[ClassRuntimeInfo]:
        if not class_name or len(class_name) > 255:
            return None

        pattern = bytes([len(class_name)]) + class_name.encode("ascii", errors="ignore")
        start = 0
        candidates: List[ClassRuntimeInfo] = []

        while True:
            name_off = self.data.find(pattern, start)
            if name_off == -1:
                break
            start = name_off + 1

            name_va = self.off_to_va(name_off)
            sec = self.section_for_off(name_off)
            if name_va is None or sec is None:
                continue

            for j in range(name_off - 4, sec.raw_ptr - 1, -1):
                maybe_name_ptr = self._u32_at(j)
                if maybe_name_ptr != name_va:
                    continue

                class_size = self._u32_at(j + 4)
                if class_size is None or class_size == 0 or class_size > 0x20000:
                    break

                vmt_ptr_ptr = self._u32_at(j - 0x20)
                if vmt_ptr_ptr is None:
                    break
                if not (self.image_base <= vmt_ptr_ptr < (self.image_base + self.size_of_image)):
                    break

                candidates.append(
                    ClassRuntimeInfo(
                        class_name=class_name,
                        class_size=class_size,
                        name_off=name_off,
                        name_va=name_va,
                        name_ptr_off=j,
                    )
                )
                break

        if not candidates:
            return None

        candidates.sort(key=lambda c: ((c.name_off - c.name_ptr_off), c.name_off))
        return candidates[0]


STATIC_ASSERT_RE = re.compile(
    r"static_assert\s*\(\s*sizeof\s*\(\s*(\w+)\s*\)\s*==\s*(0x[0-9A-Fa-f]+|\d+)",
    re.MULTILINE,
)

CLASS_DECL_RE = re.compile(r"class\s+(\w+)\s*:\s*public\s+(\w+)\s*\{", re.MULTILINE)
OFFSET_COMMENT_RE = re.compile(r"//\s*0x([0-9A-Fa-f]+)\b")

def parse_class_names_from_class_searcher(class_searcher_path: Path) -> List[str]:
    text = class_searcher_path.read_text(encoding="utf-8", errors="ignore")
    block = re.search(r"classesName\s*\{\s*(.*?)\s*\};", text, re.DOTALL)
    if block is None:
        raise ValueError("Could not parse classesName block from ClassSearcher.h")
    return re.findall(r'"([^"]+)"', block.group(1))

def parse_static_assert_sizes(delphi_dir: Path) -> Dict[str, int]:
    out: Dict[str, int] = {}
    for header in sorted(delphi_dir.glob("*.h")):
        text = header.read_text(encoding="utf-8", errors="ignore")
        for m in STATIC_ASSERT_RE.finditer(text):
            out[m.group(1)] = int(m.group(2), 0)
    return out

def _line_no_from_index(text: str, index: int) -> int:
    return text.count("\n", 0, index) + 1

def parse_first_member_offsets(delphi_dir: Path) -> Dict[str, FirstOffsetInfo]:
    result: Dict[str, FirstOffsetInfo] = {}
    for header in sorted(delphi_dir.glob("*.h")):
        text = header.read_text(encoding="utf-8", errors="ignore")
        for decl in CLASS_DECL_RE.finditer(text):
            class_name, base_class = decl.group(1), decl.group(2)
            body_start = decl.end()
            body_end = text.find("};", body_start)
            if body_end == -1:
                continue
            body = text[body_start:body_end]
            body_lines = body.splitlines()
            running_idx = body_start
            first_match: Optional[Tuple[int, int]] = None

            for line in body_lines:
                line_start = running_idx
                running_idx += len(line) + 1

                stripped = line.strip()
                if not stripped:
                    continue
                if stripped.startswith("//") or stripped.startswith("/*") or stripped.startswith("*"):
                    continue
                if stripped in ("public:", "protected:", "private:"):
                    continue
                if stripped.startswith("static ") or stripped.startswith("constexpr "):
                    continue

                m = OFFSET_COMMENT_RE.search(line)
                if m is None:
                    continue
                first_match = (int(m.group(1), 16), _line_no_from_index(text, line_start))
                break

            if first_match is None:
                continue

            result[class_name] = FirstOffsetInfo(
                class_name=class_name,
                base_class=base_class,
                offset=first_match[0],
                header_path=header,
                line_no=first_match[1],
            )
    return result

def fmt_hex(value: int) -> str:
    return f"0x{value:X}"

def run_audit(
    exe_path: Path,
    class_searcher_path: Path,
    delphi_dir: Path,
    fail_on_missing_runtime: bool,
    fail_on_missing_assert: bool,
) -> int:
    pe = PEBinary(exe_path)
    class_names = parse_class_names_from_class_searcher(class_searcher_path)
    static_sizes = parse_static_assert_sizes(delphi_dir)
    first_offsets = parse_first_member_offsets(delphi_dir)

    runtime_sizes: Dict[str, int] = {}
    missing_runtime: List[str] = []
    for class_name in class_names:
        info = pe.find_class_runtime_info(class_name)
        if info is None:
            missing_runtime.append(class_name)
            continue
        runtime_sizes[class_name] = info.class_size

    size_mismatches: List[Tuple[str, int, int]] = []
    missing_assert: List[str] = []
    for class_name in class_names:
        runtime_size = runtime_sizes.get(class_name)
        if runtime_size is None:
            continue
        expected = static_sizes.get(class_name)
        if expected is None:
            missing_assert.append(class_name)
            continue
        if runtime_size != expected:
            size_mismatches.append((class_name, expected, runtime_size))

    base_offset_drifts: List[Tuple[FirstOffsetInfo, int]] = []
    for class_name, info in first_offsets.items():
        base_size = static_sizes.get(info.base_class)
        if base_size is None:
            continue
        if info.offset != base_size:
            base_offset_drifts.append((info, base_size))

    print(f"Executable: {exe_path}")
    print(f"Class list entries: {len(class_names)}")
    print(f"Runtime sizes resolved: {len(runtime_sizes)}")
    print(f"Header static_assert sizes: {len(static_sizes)}")
    print()

    print(f"Size mismatches: {len(size_mismatches)}")
    for class_name, expected, actual in size_mismatches:
        print(f"  - {class_name}: header={fmt_hex(expected)} runtime={fmt_hex(actual)}")

    print(f"Base-offset drifts: {len(base_offset_drifts)}")
    for info, base_size in base_offset_drifts:
        rel = info.header_path.as_posix()
        print(
            "  - "
            f"{info.class_name} (base {info.base_class}): first field comment={fmt_hex(info.offset)} "
            f"but base size={fmt_hex(base_size)} "
            f"at {rel}:{info.line_no}"
        )

    print(f"Missing runtime metadata: {len(missing_runtime)}")
    if missing_runtime:
        print("  " + ", ".join(missing_runtime))

    print(f"Missing static_assert entries: {len(missing_assert)}")
    if missing_assert:
        print("  " + ", ".join(missing_assert))

    failed = False
    if size_mismatches:
        failed = True
    if base_offset_drifts:
        failed = True
    if fail_on_missing_runtime and missing_runtime:
        failed = True
    if fail_on_missing_assert and missing_assert:
        failed = True

    print()
    print("Result: FAIL" if failed else "Result: PASS")
    return 1 if failed else 0

def main(argv: Iterable[str]) -> int:
    parser = argparse.ArgumentParser(description="Audit Delphi class headers against runtime metadata.")
    parser.add_argument("--exe", required=True, type=Path, help="Path to NostaleClient executable.")
    parser.add_argument(
        "--repo",
        type=Path,
        default=Path(__file__).resolve().parents[1],
        help="Repository root (defaults to script parent/..).",
    )
    parser.add_argument(
        "--fail-on-missing-runtime",
        action="store_true",
        help="Treat unresolved runtime classes as failure.",
    )
    parser.add_argument(
        "--fail-on-missing-assert",
        action="store_true",
        help="Treat classes without static_assert entries as failure.",
    )
    args = parser.parse_args(list(argv))

    repo = args.repo.resolve()
    class_searcher_path = repo / "ClientModding" / "Api" / "DelphiClasses" / "ClassSearcher.h"
    delphi_dir = repo / "ClientModding" / "Api" / "DelphiClasses"
    exe_path = args.exe.resolve()

    if not class_searcher_path.exists():
        print(f"error: ClassSearcher.h not found: {class_searcher_path}", file=sys.stderr)
        return 2
    if not delphi_dir.exists():
        print(f"error: DelphiClasses dir not found: {delphi_dir}", file=sys.stderr)
        return 2
    if not exe_path.exists():
        print(f"error: executable not found: {exe_path}", file=sys.stderr)
        return 2

    try:
        return run_audit(
            exe_path=exe_path,
            class_searcher_path=class_searcher_path,
            delphi_dir=delphi_dir,
            fail_on_missing_runtime=args.fail_on_missing_runtime,
            fail_on_missing_assert=args.fail_on_missing_assert,
        )
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
