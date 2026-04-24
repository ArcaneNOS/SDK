#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import shutil
import struct
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable, Optional

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except ImportError:
    tk = None
    ttk = None
    filedialog = None
    messagebox = None


NT_DATA_HEADER_SIZE = 0x15
NT_DATA_ENTRY_SIZE = 8
NT_DATA_RECORD_HEADER_SIZE = 0x0D

NSEFF_EFFECT_HEADER_SIZE = 0x18
NSEFF_CHILD_SIZE = 0xC0

BANK_FRAME_HEADER_SIZE = 0x0C
DETAIL_CACHE_LIMIT = 64
BANK_CACHE_LIMIT = 64

CCINF_MAGIC = b"CCINF V1.20"
CCINF_ENTRY_COUNT_OFFSET = 0x19
CCINF_ENTRY_START = 0x1D
CCINF_ENTRY_HEADER_DWORDS = 4
CCINF_ENTRY_TABLE_COUNT = 7

NSGTD_DECODE_XOR_KEY = 0x33
# Recovered from NSgtdData.NOS loader path in NostaleClientX.exe:
# FUN_004ce324 iterates the archive, and FUN_004af198 expands flag=1 payloads
# using a 16-symbol nibble alphabet plus XOR 0x33 for literal runs.
# The archive is mostly numeric/token text. The packed nibble symbols actually
# decode to "+0123456789", not to raw bytes from a mis-typed pointer table.
NSGTD_NIBBLE_TABLE = bytes((0x00, 0x00, ord("+"), 0x00, ord("0"), ord("1"), ord("2"), ord("3"), ord("4"), ord("5"), ord("6"), ord("7"), ord("8"), ord("9"), 0x00, 0x00))
NSGTD_NIBBLE_REVERSE_TABLE = {value: index for index, value in enumerate(NSGTD_NIBBLE_TABLE) if value != 0}


def _u8(blob: bytes, offset: int) -> int:
    return blob[offset]


def _u16(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<H", blob, offset)[0]


def _s16(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<h", blob, offset)[0]


def _u32(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<I", blob, offset)[0]


def _f32(blob: bytes, offset: int) -> float:
    return struct.unpack_from("<f", blob, offset)[0]


def _hex_preview(blob: bytes, limit: int = 32) -> str:
    if not blob:
        return ""
    preview = blob[:limit].hex(" ", 1)
    if len(blob) > limit:
        preview += " ..."
    return preview


def _hex_full(blob: bytes) -> str:
    """Like _hex_preview but never truncates — needed for lossless export."""
    if not blob:
        return ""
    return blob.hex(" ", 1)


def _json_default(obj: Any) -> Any:
    if isinstance(obj, Path):
        return str(obj)
    raise TypeError(f"Object of type {type(obj).__name__} is not JSON serializable")


def _write_bytes_with_backup(path: Path, data: bytes) -> Optional[Path]:
    backup_path: Optional[Path] = None
    if path.exists():
        backup_path = path.with_name(path.name + ".bak")
        shutil.copy2(path, backup_path)
    path.write_bytes(data)
    return backup_path


def _prune_oldest(mapping: dict[Any, Any], limit: int) -> None:
    while len(mapping) > limit:
        mapping.pop(next(iter(mapping)))


class ArchiveParseError(RuntimeError):
    pass


@dataclass(frozen=True)
class NtDataEntry:
    id: int
    offset: int
    index: int


@dataclass(frozen=True)
class NtDataRecordHeader:
    type_tag: int
    unpacked_size: int
    stored_size: int
    compression_flag: int

    @property
    def is_compressed(self) -> bool:
        return self.compression_flag != 0


@dataclass(frozen=True)
class NtDataRecord:
    entry: NtDataEntry
    header: NtDataRecordHeader
    stored_payload: bytes
    payload: bytes


@dataclass(frozen=True)
class BankFrame:
    index: int
    width: int
    height: int
    origin_x: int
    origin_y: int
    data_offset: int
    data_end: int
    raw_pixels: bytes

    @property
    def pixel_count(self) -> int:
        return self.width * self.height

    @property
    def expected_size(self) -> int:
        return self.pixel_count * 2

    @property
    def is_size_match(self) -> bool:
        return len(self.raw_pixels) == self.expected_size


@dataclass(frozen=True)
class BankRecord:
    label: str
    entry_id: int
    entry_offset: int
    unpacked_size: int
    frame_count: int
    frames: list[BankFrame]


@dataclass(frozen=True)
class CcInfSubEntry:
    key: int
    value: int


@dataclass(frozen=True)
class CcInfEntry:
    index: int
    header_words: tuple[int, int, int, int]
    tables: tuple[tuple[CcInfSubEntry, ...], ...]


@dataclass(frozen=True)
class NsgtdEntry:
    entry_id: int
    name: str
    encoding_flag: int
    stored_size: int
    payload_offset: int
    index: int

    @property
    def is_encoded(self) -> bool:
        return self.encoding_flag != 0


@dataclass(frozen=True)
class NamedBlobEntry:
    index: int
    name: str
    encoding_flag: int
    stored_size: int
    payload_offset: int

    @property
    def is_encoded(self) -> bool:
        return self.encoding_flag != 0


class NtDataArchive:
    def __init__(self, path: Path, data: bytes, entries: list[NtDataEntry], direct_index_flag: int, raw_file_header: bytes) -> None:
        self.path = path
        self.data = data
        self.entries = entries
        self.direct_index_flag = direct_index_flag
        self.raw_file_header = raw_file_header
        self._id_to_entry = {entry.id: entry for entry in entries}

    @classmethod
    def from_path(cls, path: Path) -> "NtDataArchive":
        data = path.read_bytes()
        if len(data) < NT_DATA_HEADER_SIZE:
            raise ArchiveParseError(f"{path} is too small to be an NT Data archive")
        if not data.startswith(b"NT Data"):
            raise ArchiveParseError(f"{path} does not start with NT Data magic")

        entry_count = _u32(data, 0x10)
        direct_index_flag = _u8(data, 0x14)
        table_size = NT_DATA_HEADER_SIZE + entry_count * NT_DATA_ENTRY_SIZE
        if table_size > len(data):
            raise ArchiveParseError(f"{path} entry table exceeds file size")

        entries: list[NtDataEntry] = []
        cursor = NT_DATA_HEADER_SIZE
        for index in range(entry_count):
            entry_id = _u32(data, cursor)
            entry_offset = _u32(data, cursor + 4)
            entries.append(NtDataEntry(id=entry_id, offset=entry_offset, index=index))
            cursor += NT_DATA_ENTRY_SIZE

        return cls(path=path, data=data, entries=entries, direct_index_flag=direct_index_flag, raw_file_header=data[:NT_DATA_HEADER_SIZE])

    def get_entry(self, entry_id: int) -> NtDataEntry:
        try:
            return self._id_to_entry[entry_id]
        except KeyError as exc:
            raise KeyError(f"Entry id {entry_id} not found in {self.path.name}") from exc

    def iter_entries(self, *, start_id: Optional[int] = None, end_id: Optional[int] = None) -> Iterable[NtDataEntry]:
        for entry in self.entries:
            if start_id is not None and entry.id < start_id:
                continue
            if end_id is not None and entry.id > end_id:
                continue
            yield entry

    def get_record(self, entry_id: int) -> NtDataRecord:
        entry = self.get_entry(entry_id)
        if entry.offset + NT_DATA_RECORD_HEADER_SIZE > len(self.data):
            raise ArchiveParseError(f"Entry {entry_id} header exceeds archive bounds")

        header = NtDataRecordHeader(
            type_tag=_u32(self.data, entry.offset + 0x00),
            unpacked_size=_u32(self.data, entry.offset + 0x04),
            stored_size=_u32(self.data, entry.offset + 0x08),
            compression_flag=_u8(self.data, entry.offset + 0x0C),
        )

        payload_start = entry.offset + NT_DATA_RECORD_HEADER_SIZE
        payload_end = payload_start + header.stored_size
        if payload_end > len(self.data):
            raise ArchiveParseError(f"Entry {entry_id} stored payload exceeds archive bounds")

        stored_payload = self.data[payload_start:payload_end]
        if header.is_compressed:
            try:
                payload = zlib.decompress(stored_payload)
            except zlib.error as exc:
                raise ArchiveParseError(f"zlib decompress failed for entry {entry_id}") from exc
            if len(payload) != header.unpacked_size:
                raise ArchiveParseError(
                    f"Entry {entry_id} unpacked size mismatch: expected {header.unpacked_size}, got {len(payload)}"
                )
        else:
            payload = stored_payload
            if len(payload) != header.unpacked_size:
                raise ArchiveParseError(
                    f"Entry {entry_id} raw size mismatch: expected {header.unpacked_size}, got {len(payload)}"
                )

        return NtDataRecord(entry=entry, header=header, stored_payload=stored_payload, payload=payload)

    @staticmethod
    def read_entry_ids(path: Path) -> set[int]:
        with path.open("rb") as handle:
            header = handle.read(NT_DATA_HEADER_SIZE)
            if len(header) < NT_DATA_HEADER_SIZE:
                raise ArchiveParseError(f"{path} is too small to be an NT Data archive")
            if not header.startswith(b"NT Data"):
                raise ArchiveParseError(f"{path} does not start with NT Data magic")

            entry_count = _u32(header, 0x10)
            table_size = entry_count * NT_DATA_ENTRY_SIZE
            table = handle.read(table_size)
            if len(table) != table_size:
                raise ArchiveParseError(f"{path} entry table is truncated")

        ids: set[int] = set()
        cursor = 0
        while cursor < len(table):
            ids.add(_u32(table, cursor))
            cursor += NT_DATA_ENTRY_SIZE
        return ids


class NsgtdArchive:
    def __init__(self, path: Path, data: bytes, entries: list[NsgtdEntry], trailing_bytes: bytes) -> None:
        self.path = path
        self.data = data
        self.entries = entries
        self.trailing_bytes = trailing_bytes
        self._id_to_entry = {entry.entry_id: entry for entry in entries}
        self._name_to_entry = {entry.name.lower(): entry for entry in entries}

    @classmethod
    def from_path(cls, path: Path) -> "NsgtdArchive":
        data = path.read_bytes()
        if len(data) < 4:
            raise ArchiveParseError(f"{path} is too small to be an NSgtd archive")

        entry_count = _u32(data, 0)
        cursor = 4
        entries: list[NsgtdEntry] = []
        for index in range(entry_count):
            if cursor + 8 > len(data):
                raise ArchiveParseError(f"{path} entry {index} header exceeds file size")

            entry_id = _u32(data, cursor)
            name_len = _u32(data, cursor + 4)
            cursor += 8
            if cursor + name_len > len(data):
                raise ArchiveParseError(f"{path} entry {index} name exceeds file size")

            try:
                name = data[cursor:cursor + name_len].decode("ascii")
            except UnicodeDecodeError as exc:
                raise ArchiveParseError(f"{path} entry {index} name is not ASCII") from exc
            cursor += name_len

            if cursor + 8 > len(data):
                raise ArchiveParseError(f"{path} entry {index} payload header exceeds file size")

            encoding_flag = _u32(data, cursor)
            stored_size = _u32(data, cursor + 4)
            cursor += 8
            payload_offset = cursor
            payload_end = payload_offset + stored_size
            if payload_end > len(data):
                raise ArchiveParseError(f"{path} entry {index} payload exceeds file size")

            entries.append(
                NsgtdEntry(
                    entry_id=entry_id,
                    name=name,
                    encoding_flag=encoding_flag,
                    stored_size=stored_size,
                    payload_offset=payload_offset,
                    index=index,
                )
            )
            cursor = payload_end

        return cls(path=path, data=data, entries=entries, trailing_bytes=data[cursor:])

    def get_entry(self, selector: int | str) -> NsgtdEntry:
        if isinstance(selector, int):
            try:
                return self._id_to_entry[selector]
            except KeyError as exc:
                raise KeyError(f"NSgtd entry id {selector} not found in {self.path.name}") from exc

        text = selector.strip()
        if text.isdigit():
            try:
                return self._id_to_entry[int(text)]
            except KeyError:
                pass

        entry = self._name_to_entry.get(text.lower())
        if entry is None:
            raise KeyError(f"NSgtd entry '{selector}' not found in {self.path.name}")
        return entry

    def get_stored_payload(self, selector: int | str | NsgtdEntry) -> bytes:
        entry = selector if isinstance(selector, NsgtdEntry) else self.get_entry(selector)
        return self.data[entry.payload_offset:entry.payload_offset + entry.stored_size]

    def get_decoded_payload(self, selector: int | str | NsgtdEntry) -> bytes:
        entry = selector if isinstance(selector, NsgtdEntry) else self.get_entry(selector)
        stored_payload = self.get_stored_payload(entry)
        if not entry.is_encoded:
            return stored_payload
        return decode_nsgtd_payload(stored_payload)


class NamedBlobArchive:
    def __init__(
        self,
        path: Path,
        data: bytes,
        format_version: int,
        entries: list[NamedBlobEntry],
        inter_entry_bytes: list[bytes],
        trailing_bytes: bytes,
    ) -> None:
        self.path = path
        self.data = data
        self.format_version = format_version
        self.entries = entries
        self.inter_entry_bytes = inter_entry_bytes
        self.trailing_bytes = trailing_bytes
        self._name_to_entry = {entry.name.lower(): entry for entry in entries}

    @classmethod
    def from_path(cls, path: Path) -> "NamedBlobArchive":
        data = path.read_bytes()
        if len(data) < 8:
            raise ArchiveParseError(f"{path} is too small to be a named-blob archive")

        entry_count = _u32(data, 0x00)
        format_version = _u32(data, 0x04)
        cursor = 0x08
        entries: list[NamedBlobEntry] = []
        inter_entry_bytes: list[bytes] = []
        for index in range(entry_count):
            if cursor + 4 > len(data):
                raise ArchiveParseError(f"{path} entry {index} name length exceeds file size")

            name_len = _u32(data, cursor)
            cursor += 4
            if cursor + name_len + 8 > len(data):
                raise ArchiveParseError(f"{path} entry {index} metadata exceeds file size")

            name_bytes = data[cursor:cursor + name_len]
            cursor += name_len
            try:
                name = name_bytes.decode("ascii")
            except UnicodeDecodeError as exc:
                raise ArchiveParseError(f"{path} entry {index} name is not ASCII") from exc

            encoding_flag = _u32(data, cursor)
            stored_size = _u32(data, cursor + 4)
            cursor += 8
            payload_offset = cursor
            payload_end = payload_offset + stored_size
            if payload_end > len(data):
                raise ArchiveParseError(f"{path} entry {index} payload exceeds file size")

            entries.append(
                NamedBlobEntry(
                    index=index,
                    name=name,
                    encoding_flag=encoding_flag,
                    stored_size=stored_size,
                    payload_offset=payload_offset,
                )
            )
            cursor = payload_end

            if index + 1 < entry_count and cursor + 8 <= len(data):
                separator_dword = _u32(data, cursor)
                next_name_len = _u32(data, cursor + 4)
                next_name_end = cursor + 8 + next_name_len
                if separator_dword == index + 2 and next_name_end <= len(data):
                    next_name = data[cursor + 8:next_name_end]
                    if next_name and all(0x20 <= byte <= 0x7E for byte in next_name):
                        inter_entry_bytes.append(data[cursor:cursor + 4])
                        cursor += 4
                    else:
                        inter_entry_bytes.append(b"")
                else:
                    inter_entry_bytes.append(b"")

        return cls(
            path=path,
            data=data,
            format_version=format_version,
            entries=entries,
            inter_entry_bytes=inter_entry_bytes,
            trailing_bytes=data[cursor:],
        )

    def get_entry(self, selector: int | str) -> NamedBlobEntry:
        if isinstance(selector, int):
            if selector < 0 or selector >= len(self.entries):
                raise KeyError(f"Named-blob entry index {selector} not found in {self.path.name}")
            return self.entries[selector]

        text = selector.strip()
        if text.isdigit():
            return self.get_entry(int(text))

        entry = self._name_to_entry.get(text.lower())
        if entry is None:
            raise KeyError(f"Named-blob entry '{selector}' not found in {self.path.name}")
        return entry

    def get_stored_payload(self, selector: int | str | NamedBlobEntry) -> bytes:
        entry = selector if isinstance(selector, NamedBlobEntry) else self.get_entry(selector)
        return self.data[entry.payload_offset:entry.payload_offset + entry.stored_size]


def try_decode_named_blob_payload(entry: NamedBlobEntry, stored_payload: bytes) -> Optional[bytes]:
    if not entry.is_encoded:
        return stored_payload
    try:
        return decode_nsgtd_payload(stored_payload)
    except ArchiveParseError:
        return None


def _decode_nsgtd_block(payload: bytes, cursor: int, *, xor_key: int = NSGTD_DECODE_XOR_KEY) -> tuple[bytes, int]:
    decoded = bytearray()
    while True:
        if cursor >= len(payload):
            raise ArchiveParseError("NSgtd encoded payload ended before block terminator")

        control = payload[cursor]
        cursor += 1
        if control == 0xFF:
            return bytes(decoded), cursor

        run_length = control & 0x7F
        if (control & 0x80) == 0:
            run_end = cursor + run_length
            if run_end > len(payload):
                raise ArchiveParseError("NSgtd literal run exceeds payload bounds")
            while cursor < run_end:
                decoded.append(payload[cursor] ^ xor_key)
                cursor += 1
            continue

        remaining = run_length
        while remaining > 0:
            if cursor >= len(payload):
                raise ArchiveParseError("NSgtd nibble run exceeds payload bounds")
            packed = payload[cursor]
            cursor += 1
            decoded.append(NSGTD_NIBBLE_TABLE[packed >> 4])
            remaining -= 1
            if remaining == 0:
                break
            decoded.append(NSGTD_NIBBLE_TABLE[packed & 0x0F])
            remaining -= 1


def _read_nsgtd_block(
    payload: bytes,
    cursor: int,
    *,
    xor_key: int = NSGTD_DECODE_XOR_KEY,
) -> tuple[bytes, bytes, list[tuple[bool, int]], int]:
    decoded = bytearray()
    encoded = bytearray()
    layout: list[tuple[bool, int]] = []
    while True:
        if cursor >= len(payload):
            raise ArchiveParseError("NSgtd encoded payload ended before block terminator")

        control = payload[cursor]
        cursor += 1
        encoded.append(control)
        if control == 0xFF:
            return bytes(decoded), bytes(encoded), layout, cursor

        run_length = control & 0x7F
        is_nibble = (control & 0x80) != 0
        layout.append((is_nibble, run_length))
        if not is_nibble:
            run_end = cursor + run_length
            if run_end > len(payload):
                raise ArchiveParseError("NSgtd literal run exceeds payload bounds")
            encoded.extend(payload[cursor:run_end])
            while cursor < run_end:
                decoded.append(payload[cursor] ^ xor_key)
                cursor += 1
            continue

        packed_size = (run_length + 1) // 2
        run_end = cursor + packed_size
        if run_end > len(payload):
            raise ArchiveParseError("NSgtd nibble run exceeds payload bounds")
        encoded.extend(payload[cursor:run_end])
        remaining = run_length
        while remaining > 0:
            packed = payload[cursor]
            cursor += 1
            decoded.append(NSGTD_NIBBLE_TABLE[packed >> 4])
            remaining -= 1
            if remaining == 0:
                break
            decoded.append(NSGTD_NIBBLE_TABLE[packed & 0x0F])
            remaining -= 1


def _split_nsgtd_stored_payload(payload: bytes) -> list[tuple[bytes, bytes, list[tuple[bool, int]]]]:
    cursor = 0
    blocks: list[tuple[bytes, bytes, list[tuple[bool, int]]]] = []
    while cursor < len(payload):
        decoded, encoded, layout, cursor = _read_nsgtd_block(payload, cursor)
        blocks.append((decoded, encoded, layout))
    return blocks


def decode_nsgtd_payload(payload: bytes) -> bytes:
    cursor = 0
    lines: list[bytes] = []
    while cursor < len(payload):
        line, cursor = _decode_nsgtd_block(payload, cursor)
        lines.append(line)
    return b"\r\n".join(lines)


def _normalize_nsgtd_line_endings(payload: bytes) -> bytes:
    return payload.replace(b"\r\n", b"\n").replace(b"\r", b"\n")


def _encode_nsgtd_line_with_layout(
    line: bytes,
    layout: list[tuple[bool, int]],
    *,
    xor_key: int = NSGTD_DECODE_XOR_KEY,
) -> Optional[bytes]:
    encoded = bytearray()
    cursor = 0
    for is_nibble, run_length in layout:
        if cursor + run_length > len(line):
            return None

        chunk = line[cursor:cursor + run_length]
        encoded.append((0x80 if is_nibble else 0x00) | run_length)
        if not is_nibble:
            encoded.extend(byte ^ xor_key for byte in chunk)
            cursor += run_length
            continue

        if any(byte not in NSGTD_NIBBLE_REVERSE_TABLE for byte in chunk):
            return None

        nibble_cursor = 0
        while nibble_cursor < len(chunk):
            high = NSGTD_NIBBLE_REVERSE_TABLE[chunk[nibble_cursor]]
            nibble_cursor += 1
            low = 0
            if nibble_cursor < len(chunk):
                low = NSGTD_NIBBLE_REVERSE_TABLE[chunk[nibble_cursor]]
                nibble_cursor += 1
            encoded.append((high << 4) | low)
        cursor += run_length

    if cursor != len(line):
        return None
    encoded.append(0xFF)
    return bytes(encoded)


def _encode_nsgtd_line(line: bytes, *, xor_key: int = NSGTD_DECODE_XOR_KEY) -> bytes:
    encoded = bytearray()
    cursor = 0
    while cursor < len(line):
        nibble_run = 0
        while cursor + nibble_run < len(line) and line[cursor + nibble_run] in NSGTD_NIBBLE_REVERSE_TABLE and nibble_run < 0x7F:
            nibble_run += 1

        if nibble_run >= 2:
            encoded.append(0x80 | nibble_run)
            nibble_cursor = cursor
            while nibble_cursor < cursor + nibble_run:
                high = NSGTD_NIBBLE_REVERSE_TABLE[line[nibble_cursor]]
                nibble_cursor += 1
                low = 0
                if nibble_cursor < cursor + nibble_run:
                    low = NSGTD_NIBBLE_REVERSE_TABLE[line[nibble_cursor]]
                    nibble_cursor += 1
                encoded.append((high << 4) | low)
            cursor += nibble_run
            continue

        literal_end = cursor
        while literal_end < len(line) and literal_end - cursor < 0x7F:
            if line[literal_end] in NSGTD_NIBBLE_REVERSE_TABLE:
                lookahead = 0
                while literal_end + lookahead < len(line) and line[literal_end + lookahead] in NSGTD_NIBBLE_REVERSE_TABLE and lookahead < 0x7F:
                    lookahead += 1
                if lookahead >= 2:
                    break
            literal_end += 1

        chunk = line[cursor:literal_end]
        encoded.append(len(chunk))
        encoded.extend(byte ^ xor_key for byte in chunk)
        cursor = literal_end
    encoded.append(0xFF)
    return bytes(encoded)


def encode_nsgtd_payload(
    decoded_payload: bytes,
    *,
    original_stored_payload: Optional[bytes] = None,
    xor_key: int = NSGTD_DECODE_XOR_KEY,
    strict_layout: bool = False,
) -> bytes:
    if not decoded_payload:
        return b""

    normalized = _normalize_nsgtd_line_endings(decoded_payload)
    lines = normalized.split(b"\n")
    if original_stored_payload is not None:
        original_blocks = _split_nsgtd_stored_payload(original_stored_payload)
        if len(original_blocks) == len(lines):
            encoded_parts: list[bytes] = []
            for line, (original_line, original_encoded, layout) in zip(lines, original_blocks):
                if line == original_line:
                    encoded_parts.append(original_encoded)
                    continue
                templated = _encode_nsgtd_line_with_layout(line, layout, xor_key=xor_key)
                if templated is None:
                    if strict_layout:
                        raise ArchiveParseError(
                            "changed line cannot preserve the original NSgtd segment layout"
                        )
                    encoded_parts.append(_encode_nsgtd_line(line, xor_key=xor_key))
                else:
                    encoded_parts.append(templated)
            return b"".join(encoded_parts)
    return b"".join(_encode_nsgtd_line(line, xor_key=xor_key) for line in lines)


def prepare_nsgtd_replacement(
    entry: NsgtdEntry,
    payload: bytes,
    *,
    input_is_stored: bool = False,
    encoding_flag_override: Optional[int] = None,
    original_stored_payload: Optional[bytes] = None,
    strict_layout: bool = True,
) -> tuple[bytes, int]:
    if input_is_stored:
        encoding_flag = entry.encoding_flag if encoding_flag_override is None else encoding_flag_override
        return payload, encoding_flag

    if encoding_flag_override is None:
        encoding_flag = entry.encoding_flag
    else:
        encoding_flag = encoding_flag_override

    if encoding_flag == 0:
        return payload, 0
    if strict_layout and original_stored_payload is not None:
        original_line_count = len(_split_nsgtd_stored_payload(original_stored_payload))
        new_line_count = len(_normalize_nsgtd_line_endings(payload).split(b"\n"))
        if new_line_count != original_line_count:
            raise ArchiveParseError(
                f"{entry.name} line-count changed ({original_line_count} -> {new_line_count}); "
                "structural NSgtd edits are blocked by the safe repacker"
            )
    return encode_nsgtd_payload(
        payload,
        original_stored_payload=original_stored_payload,
        strict_layout=strict_layout,
    ), encoding_flag


def build_nsgtd_archive(
    archive: NsgtdArchive,
    replacements: dict[int, tuple[bytes, int]],
) -> bytes:
    parts = [struct.pack("<I", len(archive.entries))]
    for entry in archive.entries:
        payload, encoding_flag = replacements.get(
            entry.entry_id,
            (archive.get_stored_payload(entry), entry.encoding_flag),
        )
        name_bytes = entry.name.encode("ascii")
        parts.append(struct.pack("<I", entry.entry_id))
        parts.append(struct.pack("<I", len(name_bytes)))
        parts.append(name_bytes)
        parts.append(struct.pack("<I", encoding_flag))
        parts.append(struct.pack("<I", len(payload)))
        parts.append(payload)
    parts.append(archive.trailing_bytes)
    return b"".join(parts)


def prepare_named_blob_replacement(
    entry: NamedBlobEntry,
    payload: bytes,
    *,
    input_is_stored: bool = False,
    encoding_flag_override: Optional[int] = None,
    original_stored_payload: Optional[bytes] = None,
    strict_layout: bool = True,
) -> tuple[bytes, int]:
    if input_is_stored:
        encoding_flag = entry.encoding_flag if encoding_flag_override is None else encoding_flag_override
        return payload, encoding_flag

    if encoding_flag_override is None:
        encoding_flag = entry.encoding_flag
    else:
        encoding_flag = encoding_flag_override

    if encoding_flag == 0:
        return payload, 0

    if original_stored_payload is None:
        raise ArchiveParseError(
            f"{entry.name} uses encoding flag {encoding_flag}, but no original stored payload was provided"
        )

    decoded_original = try_decode_named_blob_payload(entry, original_stored_payload)
    if decoded_original is None:
        raise ArchiveParseError(
            f"{entry.name} uses an unsupported encoded payload; use --stored to replace raw bytes"
        )

    if strict_layout:
        original_line_count = len(_split_nsgtd_stored_payload(original_stored_payload))
        new_line_count = len(_normalize_nsgtd_line_endings(payload).split(b"\n"))
        if new_line_count != original_line_count:
            raise ArchiveParseError(
                f"{entry.name} line-count changed ({original_line_count} -> {new_line_count}); "
                "structural NSlangData edits are blocked by the safe repacker"
            )

    return encode_nsgtd_payload(
        payload,
        original_stored_payload=original_stored_payload,
        strict_layout=strict_layout,
    ), encoding_flag


def build_named_blob_archive(
    archive: NamedBlobArchive,
    replacements: dict[int, tuple[bytes, int]],
) -> bytes:
    parts = [struct.pack("<I", len(archive.entries)), struct.pack("<I", archive.format_version)]
    for entry in archive.entries:
        payload, encoding_flag = replacements.get(
            entry.index,
            (archive.get_stored_payload(entry), entry.encoding_flag),
        )
        name_bytes = entry.name.encode("ascii")
        parts.append(struct.pack("<I", len(name_bytes)))
        parts.append(name_bytes)
        parts.append(struct.pack("<I", encoding_flag))
        parts.append(struct.pack("<I", len(payload)))
        parts.append(payload)
        if entry.index < len(archive.inter_entry_bytes):
            parts.append(archive.inter_entry_bytes[entry.index])
    parts.append(archive.trailing_bytes)
    return b"".join(parts)


class ArchiveResolver:
    def __init__(self, label: str, paths: list[Path]) -> None:
        self.label = label
        self.paths = sorted(paths)
        self._path_to_ids: dict[Path, set[int]] = {}
        self._path_to_archive: dict[Path, NtDataArchive] = {}
        self._id_to_path: dict[int, Path] = {}
        self._missing_ids: set[int] = set()

    @classmethod
    def discover(cls, label: str, directory: Path, pattern: str) -> "ArchiveResolver":
        return cls(label=label, paths=list(directory.glob(pattern)))

    def describe(self) -> str:
        if not self.paths:
            return f"{self.label}: no archives found"
        return f"{self.label}: {len(self.paths)} archive(s)"

    def has_archives(self) -> bool:
        return bool(self.paths)

    def find_record(self, entry_id: int) -> Optional[tuple[Path, NtDataRecord]]:
        if entry_id <= 0:
            return None

        resolved_path = self._id_to_path.get(entry_id)
        if resolved_path is not None:
            archive = self._load_archive(resolved_path)
            return resolved_path, archive.get_record(entry_id)

        if entry_id in self._missing_ids:
            return None

        for path in self.paths:
            ids = self._load_ids(path)
            if entry_id in ids:
                self._id_to_path[entry_id] = path
                archive = self._load_archive(path)
                return path, archive.get_record(entry_id)

        self._missing_ids.add(entry_id)
        return None

    def _load_ids(self, path: Path) -> set[int]:
        ids = self._path_to_ids.get(path)
        if ids is not None:
            return ids

        ids = NtDataArchive.read_entry_ids(path)
        self._path_to_ids[path] = ids
        return ids

    def _load_archive(self, path: Path) -> NtDataArchive:
        archive = self._path_to_archive.get(path)
        if archive is not None:
            return archive

        archive = NtDataArchive.from_path(path)
        self._path_to_archive[path] = archive
        return archive


class CcInfArchive:
    def __init__(self, path: Path, entries: list[CcInfEntry]) -> None:
        self.path = path
        self.entries = entries

    @classmethod
    def from_path(cls, path: Path) -> "CcInfArchive":
        data = path.read_bytes()
        if not data.startswith(CCINF_MAGIC):
            raise ArchiveParseError(f"{path} does not start with CCINF V1.20 magic")
        if len(data) < CCINF_ENTRY_START:
            raise ArchiveParseError(f"{path} is too small to be a CCINF archive")

        entry_count = _u32(data, CCINF_ENTRY_COUNT_OFFSET)
        cursor = CCINF_ENTRY_START
        entries: list[CcInfEntry] = []
        for index in range(entry_count):
            header_end = cursor + CCINF_ENTRY_HEADER_DWORDS * 4
            if header_end > len(data):
                raise ArchiveParseError(f"{path} entry {index} header exceeds file size")

            header_words = tuple(_u32(data, cursor + i * 4) for i in range(CCINF_ENTRY_HEADER_DWORDS))
            cursor = header_end

            tables: list[tuple[CcInfSubEntry, ...]] = []
            for table_index in range(CCINF_ENTRY_TABLE_COUNT):
                if cursor >= len(data):
                    raise ArchiveParseError(f"{path} entry {index} table {table_index} exceeds file size")

                item_count = _u8(data, cursor)
                cursor += 1
                items: list[CcInfSubEntry] = []
                for _ in range(item_count):
                    item_end = cursor + 6
                    if item_end > len(data):
                        raise ArchiveParseError(
                            f"{path} entry {index} table {table_index} item overruns file size"
                        )
                    items.append(CcInfSubEntry(key=_u16(data, cursor), value=_u32(data, cursor + 2)))
                    cursor = item_end
                tables.append(tuple(items))

            entries.append(CcInfEntry(index=index, header_words=header_words, tables=tuple(tables)))

        if cursor != len(data):
            raise ArchiveParseError(
                f"{path} parsed size mismatch: consumed 0x{cursor:X}, file size is 0x{len(data):X}"
            )
        return cls(path=path, entries=entries)

    def get_entry(self, index: int) -> CcInfEntry:
        if index < 0 or index >= len(self.entries):
            raise KeyError(f"CCINF entry {index} not found in {self.path.name}")
        return self.entries[index]


def _classify_nseff_child_spawn(child: dict[str, Any]) -> dict[str, str]:
    family = child["u8_04"]
    motion = child["attach_mode_06"]
    kind = child["kind_u8_18"]

    if family == 0:
        if kind in (0, 1):
            constructor = "billboard/paired node family via FUN_00499cac / FUN_004994f0 / FUN_004996b8"
        elif kind in (2, 3):
            constructor = "billboard sweep family via FUN_00499cac / FUN_00499b30"
        else:
            constructor = "family 0 node, exact constructor variant unresolved"
        family_name = "family 0"
    elif family == 1:
        if kind in (0, 1, 2, 3, 4, 5, 0x10, 0x11):
            constructor = "linked-node family via FUN_0049ab48 / FUN_0049ac78 / FUN_0049a504 / FUN_0049a438 / FUN_0049a870 / FUN_0049a6cc"
        else:
            constructor = "family 1 node, exact constructor variant unresolved"
        family_name = "family 1"
    elif family == 2:
        constructor = "volumetric/path node family via FUN_0049b45c / FUN_0049b518"
        family_name = "family 2"
    else:
        constructor = "no constructor mapping confirmed yet"
        family_name = f"family {family}"

    motion_desc = {
        0: "absolute start tick: child+0x50 is added directly to the parent tick",
        1: "sequential start tick: child inherits the previous generated tick",
        2: "relative chain tick: child adds the previous child span",
        3: "relative chain tick: child adds the previous child span",
    }.get(motion, f"mode {motion}: behavior not fully mapped")

    return {
        "family_name": family_name,
        "constructor_family": constructor,
        "motion_desc": motion_desc,
    }


def _consume_fixup_segment(
    payload: bytes,
    cursor: int,
    count: int,
    *,
    data_item_size: int,
    label: str,
    export: bool = False,
) -> tuple[dict[str, Any], int]:
    if count == 0:
        return {
            "label": label,
            "count": 0,
            "index_offset": None,
            "index_item_size": 2,
            "index_bytes_hex": "",
            "data_offset": None,
            "data_item_size": data_item_size,
            "data_bytes_hex": "",
        }, cursor

    hex_fn = _hex_full if export else _hex_preview
    index_size = count * 2
    data_size = count * data_item_size
    index_offset = cursor
    data_offset = index_offset + index_size
    end = data_offset + data_size
    if end > len(payload):
        raise ArchiveParseError(f"{label} tail overran payload: need 0x{end:X}, size is 0x{len(payload):X}")

    segment = {
        "label": label,
        "count": count,
        "index_offset": index_offset,
        "index_item_size": 2,
        "index_bytes_hex": hex_fn(payload[index_offset:data_offset]),
        "data_offset": data_offset,
        "data_item_size": data_item_size,
        "data_bytes_hex": hex_fn(payload[data_offset:end]),
    }
    return segment, end


def _decode_fixup_triple(payload: bytes, child: bytes, cursor: int, base: int, label: str, *, export: bool = False) -> tuple[dict[str, Any], int]:
    header_bytes = child[base:base + 0x24]
    counts = (
        _u8(child, base + 0x00),
        _u8(child, base + 0x0C),
        _u8(child, base + 0x18),
    )
    seg0, cursor = _consume_fixup_segment(payload, cursor, counts[0], data_item_size=0x10, label=f"{label}.part0", export=export)
    seg1, cursor = _consume_fixup_segment(payload, cursor, counts[1], data_item_size=0x0C, label=f"{label}.part1", export=export)
    seg2, cursor = _consume_fixup_segment(payload, cursor, counts[2], data_item_size=0x0C, label=f"{label}.part2", export=export)
    hex_fn = _hex_full if export else _hex_preview
    return {
        "label": label,
        "raw_header_hex": hex_fn(header_bytes),
        "counts": list(counts),
        "segments": [seg0, seg1, seg2],
    }, cursor


def _decode_fixup_single(payload: bytes, child: bytes, cursor: int, base: int, label: str, *, export: bool = False) -> tuple[dict[str, Any], int]:
    header_bytes = child[base:base + 0x0C]
    count = _u8(child, base + 0x00)
    segment, cursor = _consume_fixup_segment(payload, cursor, count, data_item_size=0x04, label=f"{label}.part0", export=export)
    hex_fn = _hex_full if export else _hex_preview
    return {
        "label": label,
        "raw_header_hex": hex_fn(header_bytes),
        "count": count,
        "segments": [segment],
    }, cursor


def _decode_nseff_child(payload: bytes, raw_child: bytes, cursor: int, index: int, *, export: bool = False) -> tuple[dict[str, Any], int]:
    fixup_60, cursor = _decode_fixup_triple(payload, raw_child, cursor, 0x60, "fixup_60", export=export)
    fixup_84, cursor = _decode_fixup_single(payload, raw_child, cursor, 0x84, "fixup_84", export=export)
    fixup_90, cursor = _decode_fixup_single(payload, raw_child, cursor, 0x90, "fixup_90", export=export)
    fixup_9C, cursor = _decode_fixup_triple(payload, raw_child, cursor, 0x9C, "fixup_9c", export=export)

    hex_fn = _hex_full if export else _hex_preview
    child = {
        "index": index,
        "raw_u32_00": _u32(raw_child, 0x00),
        "raw_u32_04": _u32(raw_child, 0x04),
        "raw_u32_08": _u32(raw_child, 0x08),
        "raw_u32_0c": _u32(raw_child, 0x0C),
        "raw_u32_10": _u32(raw_child, 0x10),
        "u8_04": _u8(raw_child, 0x04),
        "u8_05": _u8(raw_child, 0x05),
        "attach_mode_06": _u8(raw_child, 0x06),
        "emit_flag_07": _u8(raw_child, 0x07),
        "selector_u16_10": _u16(raw_child, 0x10),
        "u8_12": _u8(raw_child, 0x12),
        "u8_13": _u8(raw_child, 0x13),
        "raw_u32_14": _u32(raw_child, 0x14),
        "kind_u8_18": _u8(raw_child, 0x18),
        "f32_19": _f32(raw_child, 0x19),
        "vec3_1d": [_f32(raw_child, 0x1D), _f32(raw_child, 0x21), _f32(raw_child, 0x25)],
        "f32_29": _f32(raw_child, 0x29),
        "vec3_2d": [_f32(raw_child, 0x2D), _f32(raw_child, 0x31), _f32(raw_child, 0x35)],
        "raw_u32_39": _u32(raw_child, 0x39),
        "raw_u32_3d": _u32(raw_child, 0x3D),
        "f32_41": _f32(raw_child, 0x41),
        "u8_45": _u8(raw_child, 0x45),
        "raw_u32_48": _u32(raw_child, 0x48),
        "raw_u32_4c": _u32(raw_child, 0x4C),
        "start_tick_offset_50": _u32(raw_child, 0x50),
        "raw_u32_54": _u32(raw_child, 0x54),
        "u8_58": _u8(raw_child, 0x58),
        "u8_59": _u8(raw_child, 0x59),
        "logic_u8_5a": _u8(raw_child, 0x5A),
        "logic_u8_5b": _u8(raw_child, 0x5B),
        "logic_u8_5c": _u8(raw_child, 0x5C),
        "logic_u8_5d": _u8(raw_child, 0x5D),
        "raw_prefix_hex": hex_fn(raw_child[:0x60]),
        "fixup_60": fixup_60,
        "fixup_84": fixup_84,
        "fixup_90": fixup_90,
        "fixup_9c": fixup_9C,
    }
    return child, cursor


def decode_nseff_effect(record: NtDataRecord, *, export: bool = False) -> dict[str, Any]:
    payload = record.payload
    if len(payload) < NSEFF_EFFECT_HEADER_SIZE:
        raise ArchiveParseError(f"NSeff effect {record.entry.id} is smaller than 0x18 bytes")

    child_count = _u16(payload, 0x0C)
    children_offset = NSEFF_EFFECT_HEADER_SIZE
    children_size = child_count * NSEFF_CHILD_SIZE
    children_end = children_offset + children_size
    if children_end > len(payload):
        raise ArchiveParseError(
            f"NSeff effect {record.entry.id} child array overruns payload: need 0x{children_end:X}, size is 0x{len(payload):X}"
        )

    cursor = children_end
    children: list[dict[str, Any]] = []
    for index in range(child_count):
        raw_child_offset = children_offset + index * NSEFF_CHILD_SIZE
        raw_child = payload[raw_child_offset:raw_child_offset + NSEFF_CHILD_SIZE]
        child, cursor = _decode_nseff_child(payload, raw_child, cursor, index, export=export)
        child["raw_child_offset"] = raw_child_offset
        children.append(child)

    result = {
        "effect_id": record.entry.id,
        "entry_offset": record.entry.offset,
        "record_header": {
            "type_tag": record.header.type_tag,
            "unpacked_size": record.header.unpacked_size,
            "stored_size": record.header.stored_size,
            "compression_flag": record.header.compression_flag,
            "is_compressed": record.header.is_compressed,
        },
        "raw_header": {
            "effect_id_u32_00": _u32(payload, 0x00),
            "raw_u32_04": _u32(payload, 0x04),
            "raw_u32_08": _u32(payload, 0x08),
            "child_count_u16_0c": child_count,
            "raw_0e_17_hex": payload[0x0E:0x18].hex(" ", 1),
        },
        "runtime_layout": {
            "cache_header_size": 0x18,
            "runtime_child_pointer_offset": 0x0E,
            "raw_payload_pointer_offset": 0x08,
            "child_array_offset": children_offset,
            "child_size": NSEFF_CHILD_SIZE,
            "child_array_end": children_end,
            "tail_start": children_end,
            "tail_consumed_end": cursor,
            "tail_size": len(payload) - children_end,
            "tail_remaining_size": len(payload) - cursor,
        },
        "children": children,
    }
    if export and cursor < len(payload):
        result["tail_remainder_hex"] = _hex_full(payload[cursor:])
    return result


def _decode_hex_field(hex_str: str, field_name: str, expected_size: Optional[int] = None) -> bytes:
    """Decode a hex string from JSON back to bytes, with validation."""
    if not hex_str:
        return b""
    if "..." in hex_str:
        raise ArchiveParseError(
            f"Field '{field_name}' contains truncated hex (has '...'). "
            f"Use 'export-effect' instead of 'show-effect --json' to get full data."
        )
    data = bytes.fromhex(hex_str.replace(" ", ""))
    if expected_size is not None and len(data) != expected_size:
        raise ArchiveParseError(
            f"Field '{field_name}' decoded to {len(data)} bytes, expected {expected_size}"
        )
    return data


def encode_nseff_effect(effect: dict[str, Any], *, target_id: Optional[int] = None) -> bytes:
    """Encode a JSON effect dict back to the raw NSeff binary payload."""
    raw_hdr = effect["raw_header"]
    children = effect["children"]
    child_count = len(children)

    # Build the 0x18-byte effect header
    eff_id = target_id if target_id is not None else raw_hdr["effect_id_u32_00"]
    header = bytearray(NSEFF_EFFECT_HEADER_SIZE)
    struct.pack_into("<I", header, 0x00, eff_id)
    struct.pack_into("<I", header, 0x04, raw_hdr["raw_u32_04"])
    struct.pack_into("<I", header, 0x08, raw_hdr["raw_u32_08"])
    struct.pack_into("<H", header, 0x0C, child_count)
    header[0x0E:0x18] = _decode_hex_field(raw_hdr["raw_0e_17_hex"], "raw_0e_17_hex", 10)

    # Build child array and tail blob
    child_array = bytearray()
    tail_blob = bytearray()

    for ci, ch in enumerate(children):
        # Reconstruct 0xC0 child record from prefix + fixup headers
        prefix = _decode_hex_field(ch["raw_prefix_hex"], f"children[{ci}].raw_prefix_hex", 0x60)
        f60_hdr = _decode_hex_field(ch["fixup_60"]["raw_header_hex"], f"children[{ci}].fixup_60.raw_header_hex", 0x24)
        f84_hdr = _decode_hex_field(ch["fixup_84"]["raw_header_hex"], f"children[{ci}].fixup_84.raw_header_hex", 0x0C)
        f90_hdr = _decode_hex_field(ch["fixup_90"]["raw_header_hex"], f"children[{ci}].fixup_90.raw_header_hex", 0x0C)
        f9c_hdr = _decode_hex_field(ch["fixup_9c"]["raw_header_hex"], f"children[{ci}].fixup_9c.raw_header_hex", 0x24)
        child_record = prefix + f60_hdr + f84_hdr + f90_hdr + f9c_hdr
        assert len(child_record) == NSEFF_CHILD_SIZE
        child_array.extend(child_record)

        # Append fixup tail segments in order: 60, 84, 90, 9c
        for fixup_key in ("fixup_60", "fixup_84", "fixup_90", "fixup_9c"):
            for seg in ch[fixup_key]["segments"]:
                if seg["count"] == 0:
                    continue
                idx_bytes = _decode_hex_field(seg["index_bytes_hex"], f"children[{ci}].{fixup_key}.{seg['label']}.index_bytes_hex")
                dat_bytes = _decode_hex_field(seg["data_bytes_hex"], f"children[{ci}].{fixup_key}.{seg['label']}.data_bytes_hex")
                expected_idx = seg["count"] * 2
                expected_dat = seg["count"] * seg["data_item_size"]
                if len(idx_bytes) != expected_idx:
                    raise ArchiveParseError(f"children[{ci}].{seg['label']} index_bytes: got {len(idx_bytes)}, expected {expected_idx}")
                if len(dat_bytes) != expected_dat:
                    raise ArchiveParseError(f"children[{ci}].{seg['label']} data_bytes: got {len(dat_bytes)}, expected {expected_dat}")
                tail_blob.extend(idx_bytes)
                tail_blob.extend(dat_bytes)

    # Append tail remainder if present
    remainder_hex = effect.get("tail_remainder_hex", "")
    if remainder_hex:
        tail_blob.extend(_decode_hex_field(remainder_hex, "tail_remainder_hex"))

    return bytes(header) + bytes(child_array) + bytes(tail_blob)


def build_nt_data_archive(
    source: Optional["NtDataArchive"],
    replacements: dict[int, bytes],
    *,
    type_tag: int = 0x20051104,
) -> bytes:
    """Build a complete NT Data archive with entries added/replaced."""
    # Collect all entries: original records + replacements
    all_records: dict[int, tuple[int, bytes]] = {}  # id -> (type_tag, payload)

    if source is not None:
        for entry in source.entries:
            record = source.get_record(entry.id)
            all_records[entry.id] = (record.header.type_tag, record.payload)

    for entry_id, payload in replacements.items():
        tag = type_tag
        if entry_id in all_records:
            tag = all_records[entry_id][0]  # preserve original type_tag
        all_records[entry_id] = (tag, payload)

    sorted_ids = sorted(all_records.keys())
    entry_count = len(sorted_ids)

    # Build file header (preserve source header bytes if available)
    if source is not None:
        file_header = bytearray(source.raw_file_header)
    else:
        file_header = bytearray(NT_DATA_HEADER_SIZE)
        file_header[0:7] = b"NT Data"
    struct.pack_into("<I", file_header, 0x10, entry_count)

    # Compute record data section start
    entry_table_size = entry_count * NT_DATA_ENTRY_SIZE
    data_start = NT_DATA_HEADER_SIZE + entry_table_size

    # Build records and entry table simultaneously
    entry_table = bytearray(entry_table_size)
    records_blob = bytearray()
    for i, eid in enumerate(sorted_ids):
        tag, payload = all_records[eid]
        record_offset = data_start + len(records_blob)

        # Entry table: id + offset
        struct.pack_into("<II", entry_table, i * NT_DATA_ENTRY_SIZE, eid, record_offset)

        # Record header: type_tag, unpacked_size, stored_size, compression_flag=0
        rec_header = struct.pack("<IIIb", tag, len(payload), len(payload), 0)
        records_blob.extend(rec_header)
        records_blob.extend(payload)

    return bytes(file_header) + bytes(entry_table) + bytes(records_blob)


def decode_bank_record(record: NtDataRecord, label: str) -> BankRecord:
    payload = record.payload
    if not payload:
        raise ArchiveParseError(f"{label} record {record.entry.id} has an empty payload")

    frame_count = _u8(payload, 0x00)
    table_end = 0x01 + frame_count * BANK_FRAME_HEADER_SIZE
    if table_end > len(payload):
        raise ArchiveParseError(
            f"{label} record {record.entry.id} frame table overruns payload: need 0x{table_end:X}, size is 0x{len(payload):X}"
        )

    frames: list[BankFrame] = []
    offsets: list[int] = []
    descriptors: list[tuple[int, int, int, int, int]] = []
    for index in range(frame_count):
        base = 0x01 + index * BANK_FRAME_HEADER_SIZE
        width = _u16(payload, base + 0x00)
        height = _u16(payload, base + 0x02)
        origin_x = _s16(payload, base + 0x04)
        origin_y = _s16(payload, base + 0x06)
        data_offset = _u32(payload, base + 0x08)
        descriptors.append((width, height, origin_x, origin_y, data_offset))
        offsets.append(data_offset)

    offsets.append(len(payload))
    for index, descriptor in enumerate(descriptors):
        width, height, origin_x, origin_y, data_offset = descriptor
        data_end = offsets[index + 1]
        if data_offset > data_end or data_end > len(payload):
            raise ArchiveParseError(
                f"{label} record {record.entry.id} frame {index} has invalid data range 0x{data_offset:X}..0x{data_end:X}"
            )

        frames.append(
            BankFrame(
                index=index,
                width=width,
                height=height,
                origin_x=origin_x,
                origin_y=origin_y,
                data_offset=data_offset,
                data_end=data_end,
                raw_pixels=payload[data_offset:data_end],
            )
        )

    return BankRecord(
        label=label,
        entry_id=record.entry.id,
        entry_offset=record.entry.offset,
        unpacked_size=record.header.unpacked_size,
        frame_count=frame_count,
        frames=frames,
    )


def _decode_pixel_rgb565(value: int) -> tuple[int, int, int, int]:
    r = ((value >> 11) & 0x1F) * 255 // 31
    g = ((value >> 5) & 0x3F) * 255 // 63
    b = (value & 0x1F) * 255 // 31
    return r, g, b, 255


def _decode_pixel_argb4444(value: int) -> tuple[int, int, int, int]:
    a = ((value >> 12) & 0x0F) * 17
    r = ((value >> 8) & 0x0F) * 17
    g = ((value >> 4) & 0x0F) * 17
    b = (value & 0x0F) * 17
    return r, g, b, a


def _decode_pixel_argb1555(value: int) -> tuple[int, int, int, int]:
    a = 255 if (value & 0x8000) else 0
    r = ((value >> 10) & 0x1F) * 255 // 31
    g = ((value >> 5) & 0x1F) * 255 // 31
    b = (value & 0x1F) * 255 // 31
    return r, g, b, a


def _composite_on_checker(rgba: tuple[int, int, int, int], x: int, y: int) -> tuple[int, int, int]:
    r, g, b, a = rgba
    if a >= 255:
        return r, g, b

    bg = 32 if ((x // 4) + (y // 4)) % 2 == 0 else 56
    inv = 255 - a
    out_r = (r * a + bg * inv) // 255
    out_g = (g * a + bg * inv) // 255
    out_b = (b * a + bg * inv) // 255
    return out_r, out_g, out_b


def _frame_to_ppm(frame: BankFrame, mode: str) -> bytes:
    if not frame.is_size_match:
        raise ArchiveParseError(
            f"Frame {frame.index} expected 0x{frame.expected_size:X} bytes, got 0x{len(frame.raw_pixels):X}"
        )

    if mode == "rgb565":
        decode_pixel = _decode_pixel_rgb565
    elif mode == "argb4444":
        decode_pixel = _decode_pixel_argb4444
    elif mode == "argb1555":
        decode_pixel = _decode_pixel_argb1555
    else:
        raise ValueError(f"Unsupported pixel decode mode: {mode}")

    header = f"P6\n{frame.width} {frame.height}\n255\n".encode("ascii")
    pixels = bytearray()
    pixel_values = struct.unpack(f"<{frame.pixel_count}H", frame.raw_pixels)
    for y in range(frame.height):
        row_base = y * frame.width
        for x in range(frame.width):
            rgba = decode_pixel(pixel_values[row_base + x])
            pixels.extend(_composite_on_checker(rgba, x, y))
    return header + pixels


def _nstpe_to_ppm(raw_pixels: bytes, width: int, height: int, pixel_format: str = "argb4444") -> bytes:
    """Decode an NStpe/NStp texture record to PPM.

    pixel_format: 'argb4444' for NStpeData (effect textures with alpha, little-endian),
                  'rgb565be' for NStpData (map tiles, no alpha, big-endian).
    """
    pixel_count = width * height
    expected = pixel_count * 2
    if len(raw_pixels) < expected:
        raise ArchiveParseError(
            f"NStpe pixel data too short: have {len(raw_pixels)}, need {expected} for {width}x{height}"
        )
    if pixel_format == "argb4444":
        decode_fn = _decode_pixel_argb4444
        values = struct.unpack(f"<{pixel_count}H", raw_pixels[:expected])
    else:
        decode_fn = _decode_pixel_rgb565
        values = struct.unpack(f">{pixel_count}H", raw_pixels[:expected])  # big-endian for NStpData
    header = f"P6\n{width} {height}\n255\n".encode("ascii")
    pixels = bytearray()
    for y_pos in range(height):
        row_base = y_pos * width
        for x_pos in range(width):
            rgba = decode_fn(values[row_base + x_pos])
            pixels.extend(_composite_on_checker(rgba, x_pos, y_pos))
    return header + pixels


def _pixel_format_for_archive(filename: str) -> str:
    """Determine pixel format from archive filename."""
    # NStpeData = effect textures (ARGB4444, little-endian)
    # NStpData = map tiles (RGB565, big-endian)
    if "NStpe" in filename:
        return "argb4444"
    return "rgb565be"


def _combine_bank_frames_ppm(nsmp_frame: BankFrame, nspp_frame: BankFrame) -> Optional[bytes]:
    if nsmp_frame.width != nspp_frame.width or nsmp_frame.height != nspp_frame.height:
        return None
    if not nsmp_frame.is_size_match or not nspp_frame.is_size_match:
        return None

    header = f"P6\n{nsmp_frame.width} {nsmp_frame.height}\n255\n".encode("ascii")
    pixels = bytearray()
    nsmp_values = struct.unpack(f"<{nsmp_frame.pixel_count}H", nsmp_frame.raw_pixels)
    nspp_values = struct.unpack(f"<{nspp_frame.pixel_count}H", nspp_frame.raw_pixels)
    for index, nsmp_value in enumerate(nsmp_values):
        x = index % nsmp_frame.width
        y = index // nsmp_frame.width
        base_r, base_g, base_b, _ = _decode_pixel_rgb565(nsmp_value)
        alpha = ((_decode_pixel_argb4444(nspp_values[index]))[3] + ((_decode_pixel_argb1555(nspp_values[index]))[3])) // 2
        pixels.extend(_composite_on_checker((base_r, base_g, base_b, alpha), x, y))
    return header + pixels


def _record_summary(record: NtDataRecord) -> dict[str, Any]:
    return {
        "id": record.entry.id,
        "offset": record.entry.offset,
        "type_tag": record.header.type_tag,
        "unpacked_size": record.header.unpacked_size,
        "stored_size": record.header.stored_size,
        "compression_flag": record.header.compression_flag,
        "is_compressed": record.header.is_compressed,
    }


def _effect_summary_row(record: NtDataRecord) -> dict[str, Any]:
    if len(record.payload) < NSEFF_EFFECT_HEADER_SIZE:
        raise ArchiveParseError(f"NSeff effect {record.entry.id} is smaller than 0x18 bytes")
    return {
        "id": record.entry.id,
        "offset": record.entry.offset,
        "size": record.header.unpacked_size,
        "children": _u16(record.payload, 0x0C),
    }


def _print_list(archive: NtDataArchive, args: argparse.Namespace) -> int:
    rows: list[str] = []
    count = 0
    for entry in archive.iter_entries(start_id=args.start_id, end_id=args.end_id):
        record = archive.get_record(entry.id) if args.with_headers or args.nseff else None
        if args.nseff and record is not None:
            effect = decode_nseff_effect(record)
            rows.append(
                f"{entry.id:6d}  off=0x{entry.offset:08X}  size=0x{record.header.unpacked_size:04X}  children={effect['raw_header']['child_count_u16_0c']:3d}"
            )
        elif record is not None:
            rows.append(
                f"{entry.id:6d}  off=0x{entry.offset:08X}  tag=0x{record.header.type_tag:08X}  size=0x{record.header.unpacked_size:04X}"
            )
        else:
            rows.append(f"{entry.id:6d}  off=0x{entry.offset:08X}")
        count += 1
        if args.limit is not None and count >= args.limit:
            break

    if args.json:
        payload = {
            "archive": str(archive.path),
            "count": len(rows),
            "rows": rows,
        }
        print(json.dumps(payload, indent=2, default=_json_default))
    else:
        print(f"Archive: {archive.path}")
        for row in rows:
            print(row)
    return 0


def _print_show_record(archive: NtDataArchive, entry_id: int, args: argparse.Namespace) -> int:
    record = archive.get_record(entry_id)
    payload = {
        "archive": str(archive.path),
        "record": _record_summary(record),
        "payload_preview_hex": _hex_preview(record.payload, limit=args.preview),
    }
    if args.json:
        print(json.dumps(payload, indent=2, default=_json_default))
    else:
        print(f"Archive: {archive.path}")
        print(f"Entry id: {record.entry.id}")
        print(f"Offset: 0x{record.entry.offset:08X}")
        print(f"Tag: 0x{record.header.type_tag:08X}")
        print(f"Unpacked size: 0x{record.header.unpacked_size:X}")
        print(f"Stored size: 0x{record.header.stored_size:X}")
        print(f"Compressed: {record.header.is_compressed}")
        print(f"Payload preview: {payload['payload_preview_hex']}")
    return 0


def _print_show_effect(archive: NtDataArchive, entry_id: int, args: argparse.Namespace) -> int:
    record = archive.get_record(entry_id)
    effect = decode_nseff_effect(record)

    if args.json:
        print(json.dumps(effect, indent=2, default=_json_default))
        return 0

    print(f"Archive: {archive.path}")
    print(f"Effect id: {effect['effect_id']}")
    print(f"Entry offset: 0x{effect['entry_offset']:08X}")
    print(
        f"Record: tag=0x{effect['record_header']['type_tag']:08X} "
        f"unpacked=0x{effect['record_header']['unpacked_size']:X} "
        f"stored=0x{effect['record_header']['stored_size']:X} "
        f"compressed={effect['record_header']['is_compressed']}"
    )
    print(
        f"Header: raw_u32_04=0x{effect['raw_header']['raw_u32_04']:08X} "
        f"raw_u32_08=0x{effect['raw_header']['raw_u32_08']:08X} "
        f"child_count={effect['raw_header']['child_count_u16_0c']} "
        f"raw_0e_17={effect['raw_header']['raw_0e_17_hex']}"
    )
    print(
        f"Runtime layout: child_array=0x{effect['runtime_layout']['child_array_offset']:X}..0x{effect['runtime_layout']['child_array_end']:X} "
        f"tail=0x{effect['runtime_layout']['tail_start']:X}..0x{effect['runtime_layout']['tail_consumed_end']:X} "
        f"remaining_tail={effect['runtime_layout']['tail_remaining_size']}"
    )
    print("Children:")
    for child in effect["children"]:
        fixup60 = child["fixup_60"]["counts"]
        fixup84 = child["fixup_84"]["count"]
        fixup90 = child["fixup_90"]["count"]
        fixup9c = child["fixup_9c"]["counts"]
        print(
            f"  [{child['index']:02d}] off=0x{child['raw_child_offset']:04X} "
            f"tag=0x{child['raw_u32_00']:08X} "
            f"u8_04={child['u8_04']:3d} "
            f"attach_06={child['attach_mode_06']:3d} "
            f"emit_07={child['emit_flag_07']:3d} "
            f"u32_10=0x{child['raw_u32_10']:08X} "
            f"selector_10={child['selector_u16_10']:5d} "
            f"kind_18={child['kind_u8_18']:3d} "
            f"start_50={child['start_tick_offset_50']:5d} "
            f"logic_5a={child['logic_u8_5a']:3d} "
            f"fix60={fixup60} "
            f"fix84={fixup84} "
            f"fix90={fixup90} "
            f"fix9c={fixup9c}"
        )
        if args.verbose:
            print(f"    raw_prefix: {child['raw_prefix_hex']}")
            print(
                f"    f32_19={child['f32_19']:.6f} vec3_1d={child['vec3_1d']} "
                f"f32_29={child['f32_29']:.6f} vec3_2d={child['vec3_2d']}"
            )
            print(
                f"    raw_39=0x{child['raw_u32_39']:08X} raw_3d=0x{child['raw_u32_3d']:08X} "
                f"f32_41={child['f32_41']:.6f} u8_45={child['u8_45']}"
            )
    return 0


def _infer_bank_label(path: Path) -> str:
    lowered = path.name.lower()
    if "nsmp" in lowered:
        return "NSmp"
    if "nspp" in lowered:
        return "NSpp"
    return "Bank"


def _print_show_bank(archive: NtDataArchive, entry_id: int, args: argparse.Namespace) -> int:
    record = archive.get_record(entry_id)
    label = args.label or _infer_bank_label(archive.path)
    bank = decode_bank_record(record, label)
    payload = {
        "label": label,
        "archive": str(archive.path),
        "entry_id": bank.entry_id,
        "entry_offset": bank.entry_offset,
        "unpacked_size": bank.unpacked_size,
        "frame_count": bank.frame_count,
        "frames": [
            {
                "index": frame.index,
                "width": frame.width,
                "height": frame.height,
                "origin_x": frame.origin_x,
                "origin_y": frame.origin_y,
                "data_offset": frame.data_offset,
                "data_end": frame.data_end,
                "pixel_bytes": len(frame.raw_pixels),
                "expected_pixel_bytes": frame.expected_size,
                "size_match": frame.is_size_match,
            }
            for frame in bank.frames
        ],
    }
    if args.json:
        print(json.dumps(payload, indent=2, default=_json_default))
        return 0

    print(f"Archive: {archive.path}")
    print(f"Label: {label}")
    print(f"Entry id: {bank.entry_id}")
    print(f"Entry offset: 0x{bank.entry_offset:08X}")
    print(f"Unpacked size: 0x{bank.unpacked_size:X}")
    print(f"Frame count: {bank.frame_count}")
    for frame in bank.frames:
        print(
            f"  [{frame.index:02d}] {frame.width:4d}x{frame.height:<4d} "
            f"origin=({frame.origin_x:4d},{frame.origin_y:4d}) "
            f"data=0x{frame.data_offset:X}..0x{frame.data_end:X} "
            f"bytes=0x{len(frame.raw_pixels):X} expected=0x{frame.expected_size:X} match={frame.is_size_match}"
        )
    return 0


class NSeffBrowser:
    def __init__(
        self,
        archive: NtDataArchive,
        initial_effect_id: Optional[int] = None,
        data_dir: Optional[Path] = None,
    ) -> None:
        if tk is None or ttk is None:
            raise ArchiveParseError("Tkinter is not available in this Python installation")

        self.archive = archive
        self.initial_effect_id = initial_effect_id
        self.data_dir = data_dir or archive.path.parent
        self.nsmp_resolver = ArchiveResolver.discover("NSmp", self.data_dir, "NSmpData*.NOS")
        self.nspp_resolver = ArchiveResolver.discover("NSpp", self.data_dir, "NSppData*.NOS")
        self.nstg_resolver = ArchiveResolver.discover("NStg", self.data_dir, "NStgData*.NOS")
        self.nstge_resolver = ArchiveResolver.discover("NStge", self.data_dir, "NStgeData*.NOS")
        self.nstpe_resolver = ArchiveResolver.discover("NStpe", self.data_dir, "NStpeData*.NOS")
        self.nstp_resolver = ArchiveResolver.discover("NStp", self.data_dir, "NStpData*.NOS")
        nsmn_path = self.data_dir / "NSmnData.NOS"
        nspn_path = self.data_dir / "NSpnData.NOS"
        self.nsmn_meta = CcInfArchive.from_path(nsmn_path) if nsmn_path.exists() else None
        self.nspn_meta = CcInfArchive.from_path(nspn_path) if nspn_path.exists() else None
        self.root = tk.Tk()
        self.root.title(f"NSeff Browser - {archive.path}")
        self.root.geometry("1450x900")

        self._effect_summary_cache: dict[int, dict[str, Any]] = {}
        self._effect_detail_cache: dict[int, dict[str, Any]] = {}
        self._visible_entry_ids: list[int] = []
        self._selected_effect_id: Optional[int] = None
        self._search_var = tk.StringVar()
        self._status_var = tk.StringVar(value="Ready")
        self._image_refs: dict[str, list[tk.PhotoImage]] = {}
        self._preview_render_job: Optional[str] = None
        self._pending_preview_child: Optional[dict[str, Any]] = None
        self._current_child: Optional[dict[str, Any]] = None
        self._rendered_preview_signatures: dict[str, tuple[int, int, int]] = {}
        self._ignore_child_selection = False
        self._right_scroll_refresh_job: Optional[str] = None
        self._bank_record_cache: dict[tuple[str, Path, int], BankRecord] = {}

        self._build_ui()
        self._populate_effect_list()

        if self.initial_effect_id is not None and self.initial_effect_id in self.archive._id_to_entry:
            self._select_effect_id(self.initial_effect_id)
        elif self._visible_entry_ids:
            self._select_effect_id(self._visible_entry_ids[0])

    def _load_template_child(self) -> Optional[dict[str, Any]]:
        """Load a template child from effect 812 for the composer to clone."""
        try:
            rec = self.archive.get_record(812)
            eff = decode_nseff_effect(rec, export=True)
            if eff["children"]:
                return eff["children"][2]  # particle child — simple fixups
        except (KeyError, ArchiveParseError):
            pass
        # Fallback: try any effect
        for entry in self.archive.entries[:10]:
            try:
                rec = self.archive.get_record(entry.id)
                eff = decode_nseff_effect(rec, export=True)
                if eff["children"]:
                    return eff["children"][0]
            except (KeyError, ArchiveParseError):
                continue
        return None

    def _build_ui(self) -> None:
        self.root.columnconfigure(0, weight=1)
        self.root.rowconfigure(0, weight=1)

        # Top-level notebook: Browser + Composer
        self.mode_tabs = ttk.Notebook(self.root)
        self.mode_tabs.grid(row=0, column=0, sticky="nsew")

        browser_frame = ttk.Frame(self.mode_tabs)
        self.mode_tabs.add(browser_frame, text="Browser")

        composer_frame = ttk.Frame(self.mode_tabs)
        self.mode_tabs.add(composer_frame, text="Composer")

        self._build_browser_ui(browser_frame)
        self._build_composer_ui(composer_frame)

        status = ttk.Label(self.root, textvariable=self._status_var, anchor="w", padding=(8, 4))
        status.grid(row=1, column=0, sticky="ew")

    def _build_browser_ui(self, parent: ttk.Frame) -> None:
        parent.columnconfigure(0, weight=1)
        parent.rowconfigure(1, weight=1)

        toolbar = ttk.Frame(parent, padding=8)
        toolbar.grid(row=0, column=0, sticky="ew")
        toolbar.columnconfigure(3, weight=1)

        ttk.Label(toolbar, text="Filter id").grid(row=0, column=0, sticky="w")
        search_entry = ttk.Entry(toolbar, textvariable=self._search_var, width=16)
        search_entry.grid(row=0, column=1, sticky="w", padx=(8, 8))
        search_entry.bind("<KeyRelease>", self._on_filter_changed)

        ttk.Button(toolbar, text="Reload", command=self._populate_effect_list).grid(row=0, column=2, sticky="w")
        ttk.Label(
            toolbar,
            text=(
                "NSeff = effect recipe. "
                "Direct NSmp/NSpp child preview is disabled because the portal NSeff path does not prove that link."
            ),
        ).grid(row=0, column=3, sticky="e")

        main_pane = ttk.Panedwindow(parent, orient="horizontal")
        main_pane.grid(row=1, column=0, sticky="nsew")

        left_frame = ttk.Frame(main_pane, padding=(8, 0, 4, 8))
        right_outer = ttk.Frame(main_pane, padding=(4, 0, 8, 8))
        main_pane.add(left_frame, weight=1)
        main_pane.add(right_outer, weight=3)

        left_frame.columnconfigure(0, weight=1)
        left_frame.rowconfigure(0, weight=1)

        self.effect_tree = ttk.Treeview(
            left_frame,
            columns=("id", "children", "size", "offset"),
            show="headings",
            selectmode="browse",
        )
        self.effect_tree.heading("id", text="Effect")
        self.effect_tree.heading("children", text="Children")
        self.effect_tree.heading("size", text="Size")
        self.effect_tree.heading("offset", text="Offset")
        self.effect_tree.column("id", width=80, anchor="e")
        self.effect_tree.column("children", width=70, anchor="e")
        self.effect_tree.column("size", width=90, anchor="e")
        self.effect_tree.column("offset", width=110, anchor="e")
        self.effect_tree.grid(row=0, column=0, sticky="nsew")
        self.effect_tree.bind("<<TreeviewSelect>>", self._on_effect_selected)

        effect_scroll = ttk.Scrollbar(left_frame, orient="vertical", command=self.effect_tree.yview)
        effect_scroll.grid(row=0, column=1, sticky="ns")
        self.effect_tree.configure(yscrollcommand=effect_scroll.set)

        right_outer.columnconfigure(0, weight=1)
        right_outer.rowconfigure(0, weight=1)

        self.right_scroll_canvas = tk.Canvas(right_outer, highlightthickness=0)
        self.right_scroll_canvas.grid(row=0, column=0, sticky="nsew")

        right_scrollbar = ttk.Scrollbar(right_outer, orient="vertical", command=self.right_scroll_canvas.yview)
        right_scrollbar.grid(row=0, column=1, sticky="ns")
        self.right_scroll_canvas.configure(yscrollcommand=right_scrollbar.set)

        right_frame = ttk.Frame(self.right_scroll_canvas)
        self._right_frame_window = self.right_scroll_canvas.create_window((0, 0), window=right_frame, anchor="nw")
        right_frame.bind("<Configure>", self._on_right_frame_configure)
        self.right_scroll_canvas.bind("<Configure>", self._on_right_canvas_configure)

        right_frame.columnconfigure(0, weight=1)
        right_frame.rowconfigure(2, weight=1)
        right_frame.rowconfigure(4, weight=1)

        summary_frame = ttk.LabelFrame(right_frame, text="Effect Summary", padding=8)
        summary_frame.grid(row=0, column=0, sticky="ew")
        summary_frame.columnconfigure(0, weight=1)

        self.summary_text = tk.Text(summary_frame, height=7, wrap="word", font=("Consolas", 10))
        self.summary_text.grid(row=0, column=0, sticky="ew")
        self.summary_text.configure(state="disabled")

        timeline_frame = ttk.LabelFrame(right_frame, text="Child Timeline", padding=8)
        timeline_frame.grid(row=1, column=0, sticky="ew", pady=(8, 8))
        timeline_frame.columnconfigure(0, weight=1)

        self.timeline_canvas = tk.Canvas(timeline_frame, height=160, background="#101114", highlightthickness=0)
        self.timeline_canvas.grid(row=0, column=0, sticky="ew")

        child_frame = ttk.LabelFrame(right_frame, text="Children", padding=8)
        child_frame.grid(row=2, column=0, sticky="nsew")
        child_frame.columnconfigure(0, weight=1)
        child_frame.rowconfigure(0, weight=1)

        self.child_tree = ttk.Treeview(
            child_frame,
            columns=("index", "u32_10", "selector", "kind", "start", "fix60", "fix84", "fix90", "fix9c"),
            show="headings",
            selectmode="browse",
        )
        child_columns = {
            "index": ("#", 44, "e"),
            "u32_10": ("u32_10", 110, "e"),
            "selector": ("selector_10", 90, "e"),
            "kind": ("kind_18", 70, "e"),
            "start": ("start_50", 80, "e"),
            "fix60": ("fix60", 90, "center"),
            "fix84": ("fix84", 60, "e"),
            "fix90": ("fix90", 60, "e"),
            "fix9c": ("fix9c", 90, "center"),
        }
        for key, (label, width, anchor) in child_columns.items():
            self.child_tree.heading(key, text=label)
            self.child_tree.column(key, width=width, anchor=anchor)
        self.child_tree.grid(row=0, column=0, sticky="nsew")
        self.child_tree.bind("<<TreeviewSelect>>", self._on_child_selected)

        child_scroll = ttk.Scrollbar(child_frame, orient="vertical", command=self.child_tree.yview)
        child_scroll.grid(row=0, column=1, sticky="ns")
        self.child_tree.configure(yscrollcommand=child_scroll.set)

        detail_frame = ttk.LabelFrame(right_frame, text="Selection Detail", padding=8)
        detail_frame.grid(row=4, column=0, sticky="nsew", pady=(8, 0))
        detail_frame.columnconfigure(0, weight=1)
        detail_frame.rowconfigure(0, weight=1)

        self.detail_tabs = ttk.Notebook(detail_frame)
        self.detail_tabs.grid(row=0, column=0, sticky="nsew")
        self.detail_tabs.bind("<<NotebookTabChanged>>", self._on_notebook_changed)

        detail_child_frame = ttk.Frame(self.detail_tabs, padding=4)
        detail_child_frame.columnconfigure(0, weight=1)
        detail_child_frame.rowconfigure(0, weight=1)
        self.detail_tabs.add(detail_child_frame, text="Child")

        linked_frame = ttk.Frame(self.detail_tabs, padding=4)
        linked_frame.columnconfigure(0, weight=1)
        linked_frame.rowconfigure(1, weight=1)
        self.detail_tabs.add(linked_frame, text="Linked Records")

        self.detail_text = tk.Text(detail_child_frame, wrap="word", font=("Consolas", 10))
        self.detail_text.grid(row=0, column=0, sticky="nsew")
        self.detail_text.configure(state="disabled")

        detail_scroll = ttk.Scrollbar(detail_child_frame, orient="vertical", command=self.detail_text.yview)
        detail_scroll.grid(row=0, column=1, sticky="ns")
        self.detail_text.configure(yscrollcommand=detail_scroll.set)

        self.linked_text = tk.Text(linked_frame, wrap="word", font=("Consolas", 10), height=16)
        self.linked_text.grid(row=0, column=0, sticky="nsew")
        self.linked_text.configure(state="disabled")

        linked_scroll = ttk.Scrollbar(linked_frame, orient="vertical", command=self.linked_text.yview)
        linked_scroll.grid(row=0, column=1, sticky="ns")
        self.linked_text.configure(yscrollcommand=linked_scroll.set)

        self.preview_tabs = ttk.Notebook(linked_frame)
        self.preview_tabs.grid(row=1, column=0, columnspan=2, sticky="nsew", pady=(8, 0))
        self.preview_tabs.bind("<<NotebookTabChanged>>", self._on_notebook_changed)

        nstpe_tab = ttk.Frame(self.preview_tabs, padding=4)
        nstpe_tab.columnconfigure(0, weight=1)
        nstpe_tab.rowconfigure(0, weight=1)
        self.preview_tabs.add(nstpe_tab, text="NStpe")
        self._nstpe_tab = nstpe_tab

        nspp_tab = ttk.Frame(self.preview_tabs, padding=4)
        nspp_tab.columnconfigure(0, weight=1)
        nspp_tab.rowconfigure(0, weight=1)
        self.preview_tabs.add(nspp_tab, text="NSpp")

        combined_tab = ttk.Frame(self.preview_tabs, padding=4)
        combined_tab.columnconfigure(0, weight=1)
        combined_tab.rowconfigure(0, weight=1)
        self.preview_tabs.add(combined_tab, text="Combined Guess")

        self.nstpe_canvas = tk.Canvas(nstpe_tab, background="#0d0f12", highlightthickness=0)
        self.nstpe_canvas.grid(row=0, column=0, sticky="nsew")
        nstpe_scrollbar = ttk.Scrollbar(nstpe_tab, orient="vertical", command=self.nstpe_canvas.yview)
        nstpe_scrollbar.grid(row=0, column=1, sticky="ns")
        self.nstpe_canvas.configure(yscrollcommand=nstpe_scrollbar.set)
        self.nstpe_canvas.bind("<MouseWheel>", self._on_nstpe_mousewheel)

        self.nspp_canvas = tk.Canvas(nspp_tab, background="#0d0f12", height=260, highlightthickness=0)
        self.nspp_canvas.grid(row=0, column=0, sticky="nsew")

        self.combined_canvas = tk.Canvas(combined_tab, background="#0d0f12", height=260, highlightthickness=0)
        self.combined_canvas.grid(row=0, column=0, sticky="nsew")

        self._bind_right_scroll_events(right_frame)

    def _build_composer_ui(self, parent: ttk.Frame) -> None:
        """Build the effect composer tab."""
        parent.columnconfigure(0, weight=1)
        parent.columnconfigure(1, weight=2)
        parent.rowconfigure(0, weight=1)

        self._composer_children: list[dict[str, Any]] = []
        self._composer_template = self._load_template_child()
        self._composer_texture_cache: dict[int, tk.PhotoImage] = {}

        # --- Left: Texture Picker ---
        picker_frame = ttk.LabelFrame(parent, text="Texture Picker (NStpe)", padding=8)
        picker_frame.grid(row=0, column=0, sticky="nsew", padx=(8, 4), pady=8)
        picker_frame.columnconfigure(0, weight=1)
        picker_frame.rowconfigure(2, weight=1)
        picker_frame.rowconfigure(4, weight=1)

        # Search + filter row
        search_row = ttk.Frame(picker_frame)
        search_row.grid(row=0, column=0, sticky="ew")
        search_row.columnconfigure(1, weight=1)
        ttk.Label(search_row, text="Search ID:").grid(row=0, column=0, sticky="w")
        self._picker_search_var = tk.StringVar()
        picker_search = ttk.Entry(search_row, textvariable=self._picker_search_var, width=16)
        picker_search.grid(row=0, column=1, sticky="ew", padx=(4, 4))
        picker_search.bind("<KeyRelease>", self._on_picker_search_changed)

        # Archive filter dropdown
        filter_row = ttk.Frame(picker_frame)
        filter_row.grid(row=1, column=0, sticky="ew", pady=(4, 4))
        filter_row.columnconfigure(1, weight=1)
        ttk.Label(filter_row, text="Archive:").grid(row=0, column=0, sticky="w")
        archive_names = ["All"] + [p.name for p in self.nstpe_resolver.paths] + [p.name for p in self.nstp_resolver.paths]
        self._picker_archive_var = tk.StringVar(value="All")
        archive_combo = ttk.Combobox(filter_row, textvariable=self._picker_archive_var, values=archive_names, state="readonly")
        archive_combo.grid(row=0, column=1, sticky="ew", padx=(4, 0))
        archive_combo.bind("<<ComboboxSelected>>", self._on_picker_search_changed)

        # Texture list
        self._picker_tree = ttk.Treeview(
            picker_frame,
            columns=("id", "file", "size"),
            show="headings",
            selectmode="browse",
        )
        self._picker_tree.heading("id", text="ID")
        self._picker_tree.heading("file", text="Archive")
        self._picker_tree.heading("size", text="Dimensions")
        self._picker_tree.column("id", width=110, anchor="e")
        self._picker_tree.column("file", width=130, anchor="w")
        self._picker_tree.column("size", width=80, anchor="center")
        self._picker_tree.grid(row=2, column=0, sticky="nsew")
        self._picker_tree.bind("<<TreeviewSelect>>", self._on_picker_texture_selected)

        picker_scroll = ttk.Scrollbar(picker_frame, orient="vertical", command=self._picker_tree.yview)
        picker_scroll.grid(row=2, column=1, sticky="ns")
        self._picker_tree.configure(yscrollcommand=picker_scroll.set)

        ttk.Button(picker_frame, text="Assign to selected child", command=self._composer_assign_texture).grid(
            row=3, column=0, sticky="ew", pady=(4, 4)
        )

        # Texture preview canvas
        self._picker_preview_canvas = tk.Canvas(picker_frame, background="#0d0f12", height=200, highlightthickness=0)
        self._picker_preview_canvas.grid(row=4, column=0, columnspan=2, sticky="nsew")

        # --- Right: Effect Editor ---
        editor_frame = ttk.LabelFrame(parent, text="Effect Editor", padding=8)
        editor_frame.grid(row=0, column=1, sticky="nsew", padx=(4, 8), pady=8)
        editor_frame.columnconfigure(0, weight=1)
        editor_frame.rowconfigure(3, weight=1)
        editor_frame.rowconfigure(6, weight=1)

        # Effect ID row
        id_row = ttk.Frame(editor_frame)
        id_row.grid(row=0, column=0, sticky="ew")
        id_row.columnconfigure(1, weight=1)
        ttk.Label(id_row, text="Effect ID:").grid(row=0, column=0, sticky="w")
        self._composer_id_var = tk.StringVar(value="9999")
        ttk.Entry(id_row, textvariable=self._composer_id_var, width=10).grid(row=0, column=1, sticky="w", padx=(4, 0))

        # Children treeview
        ttk.Label(editor_frame, text="Children:").grid(row=1, column=0, sticky="w", pady=(8, 2))

        child_frame = ttk.Frame(editor_frame)
        child_frame.grid(row=3, column=0, sticky="nsew")
        child_frame.columnconfigure(0, weight=1)
        child_frame.rowconfigure(0, weight=1)

        self._composer_tree = ttk.Treeview(
            child_frame,
            columns=("index", "render_key", "dims", "delay", "scale"),
            show="headings",
            selectmode="browse",
        )
        self._composer_tree.heading("index", text="#")
        self._composer_tree.heading("render_key", text="Render Key")
        self._composer_tree.heading("dims", text="Texture")
        self._composer_tree.heading("delay", text="Delay (ms)")
        self._composer_tree.heading("scale", text="Scale")
        self._composer_tree.column("index", width=30, anchor="e")
        self._composer_tree.column("render_key", width=120, anchor="e")
        self._composer_tree.column("dims", width=70, anchor="center")
        self._composer_tree.column("delay", width=80, anchor="e")
        self._composer_tree.column("scale", width=60, anchor="e")
        self._composer_tree.grid(row=0, column=0, sticky="nsew")
        self._composer_tree.bind("<<TreeviewSelect>>", self._on_composer_child_selected)

        comp_scroll = ttk.Scrollbar(child_frame, orient="vertical", command=self._composer_tree.yview)
        comp_scroll.grid(row=0, column=1, sticky="ns")
        self._composer_tree.configure(yscrollcommand=comp_scroll.set)

        # Buttons row
        btn_row = ttk.Frame(editor_frame)
        btn_row.grid(row=4, column=0, sticky="ew", pady=(4, 4))
        ttk.Button(btn_row, text="Add Child", command=self._composer_add_child).pack(side="left", padx=2)
        ttk.Button(btn_row, text="Remove", command=self._composer_remove_child).pack(side="left", padx=2)
        ttk.Button(btn_row, text="Move Up", command=lambda: self._composer_move_child(-1)).pack(side="left", padx=2)
        ttk.Button(btn_row, text="Move Down", command=lambda: self._composer_move_child(1)).pack(side="left", padx=2)
        ttk.Button(btn_row, text="Duplicate", command=self._composer_duplicate_child).pack(side="left", padx=2)

        # Properties
        props_frame = ttk.LabelFrame(editor_frame, text="Child Properties", padding=8)
        props_frame.grid(row=5, column=0, sticky="ew", pady=(4, 4))
        props_frame.columnconfigure(1, weight=1)

        self._prop_vars: dict[str, tk.StringVar] = {}
        prop_fields = [
            ("render_key", "Render Key (hex):"),
            ("start_delay_ms", "Start Delay (ms):"),
            ("scale", "Scale:"),
            ("family", "Family (u8_04):"),
            ("kind", "Kind (u8_18):"),
        ]
        for row_idx, (key, label) in enumerate(prop_fields):
            ttk.Label(props_frame, text=label).grid(row=row_idx, column=0, sticky="w", pady=1)
            var = tk.StringVar()
            self._prop_vars[key] = var
            entry = ttk.Entry(props_frame, textvariable=var, width=20)
            entry.grid(row=row_idx, column=1, sticky="w", padx=(4, 0), pady=1)
            entry.bind("<FocusOut>", self._on_composer_prop_changed)
            entry.bind("<Return>", self._on_composer_prop_changed)

        # Child texture preview
        self._composer_preview_canvas = tk.Canvas(editor_frame, background="#0d0f12", height=180, highlightthickness=0)
        self._composer_preview_canvas.grid(row=6, column=0, sticky="nsew")

        # Save buttons
        save_row = ttk.Frame(editor_frame)
        save_row.grid(row=7, column=0, sticky="ew", pady=(8, 0))
        ttk.Button(save_row, text="Save to NSeffData.NOS...", command=self._composer_save).pack(side="left", padx=2)
        ttk.Button(save_row, text="Export JSON...", command=self._composer_export_json).pack(side="left", padx=2)
        ttk.Button(save_row, text="Import JSON...", command=self._composer_import_json).pack(side="left", padx=2)

        # Populate texture picker
        self._picker_all_entries: list[tuple[int, str, str]] = []  # (id, filename, dimensions)
        self.root.after(100, self._populate_picker)

    # --- Composer: Texture Picker ---

    def _populate_picker(self) -> None:
        self._status_var.set("Loading NStpe texture index...")
        self.root.update_idletasks()
        self._picker_all_entries = []
        for resolver in (self.nstpe_resolver, self.nstp_resolver):
            for path in resolver.paths:
                ids = NtDataArchive.read_entry_ids(path)
                for eid in sorted(ids):
                    self._picker_all_entries.append((eid, path.name, ""))
        self._picker_all_entries.sort(key=lambda x: x[0])
        self._status_var.set(f"Loaded {len(self._picker_all_entries)} texture entries")
        self._refresh_picker_tree()

    def _refresh_picker_tree(self) -> None:
        self._picker_tree.delete(*self._picker_tree.get_children())
        search = self._picker_search_var.get().strip()
        archive_filter = self._picker_archive_var.get()
        count = 0
        for eid, fname, dims in self._picker_all_entries:
            if archive_filter != "All" and fname != archive_filter:
                continue
            if search and search not in str(eid):
                continue
            self._picker_tree.insert("", "end", iid=str(eid), values=(eid, fname, dims))
            count += 1
            if count >= 500:
                break

    def _on_picker_search_changed(self, _event: object = None) -> None:
        self._refresh_picker_tree()

    def _on_picker_texture_selected(self, _event: object = None) -> None:
        selection = self._picker_tree.selection()
        if not selection:
            return
        eid = int(selection[0])
        self._render_picker_preview(eid)

    def _render_picker_preview(self, entry_id: int) -> None:
        canvas = self._picker_preview_canvas
        canvas.delete("all")
        self._image_refs["picker"] = []

        found = self.nstpe_resolver.find_record(entry_id)
        if found is None:
            found = self.nstp_resolver.find_record(entry_id)
        if found is None:
            canvas.create_text(12, 12, anchor="nw", fill="#9aa4b2", text=f"No record for {entry_id}", font=("Consolas", 9))
            return

        path, record = found
        payload = record.payload
        if len(payload) < 8:
            return
        tex_w = _u16(payload, 0)
        tex_h = _u16(payload, 2)

        # Update the dims column in the tree
        try:
            self._picker_tree.set(str(entry_id), "size", f"{tex_w}x{tex_h}")
        except tk.TclError:
            pass

        canvas.create_text(12, 6, anchor="nw", fill="#9aa4b2",
            text=f"ID: {entry_id}  {tex_w}x{tex_h}  {path.name}", font=("Consolas", 9))

        raw_pixels = payload[8:8 + tex_w * tex_h * 2]
        if len(raw_pixels) < tex_w * tex_h * 2:
            return
        try:
            fmt = _pixel_format_for_archive(path.name)
            ppm = _nstpe_to_ppm(raw_pixels, tex_w, tex_h, fmt)
            image = tk.PhotoImage(data=ppm, format="PPM")
            zoom = max(1, min(180 // max(tex_w, 1), 180 // max(tex_h, 1)))
            if zoom > 1:
                image = image.zoom(zoom, zoom)
            self._image_refs["picker"].append(image)
            canvas.create_image(12, 24, anchor="nw", image=image)
        except Exception:
            pass

    def _composer_assign_texture(self) -> None:
        """Assign the selected picker texture to the selected composer child."""
        picker_sel = self._picker_tree.selection()
        comp_sel = self._composer_tree.selection()
        if not picker_sel or not comp_sel:
            return
        tex_id = int(picker_sel[0])
        child_idx = int(comp_sel[0])
        if 0 <= child_idx < len(self._composer_children):
            self._composer_children[child_idx]["render_key"] = tex_id
            self._refresh_composer_tree()
            self._composer_tree.selection_set(str(child_idx))
            self._show_composer_child_props(child_idx)

    # --- Composer: Effect Editor ---

    def _composer_add_child(self) -> None:
        child = {
            "render_key": 0x4F010005,  # default: shared particle
            "start_delay_ms": 0,
            "scale": 0.6,
            "family": 0,
            "kind": 2,
        }
        self._composer_children.append(child)
        self._refresh_composer_tree()
        idx = len(self._composer_children) - 1
        self._composer_tree.selection_set(str(idx))
        self._show_composer_child_props(idx)

    def _composer_remove_child(self) -> None:
        sel = self._composer_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        if 0 <= idx < len(self._composer_children):
            self._composer_children.pop(idx)
            self._refresh_composer_tree()

    def _composer_move_child(self, direction: int) -> None:
        sel = self._composer_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        new_idx = idx + direction
        if 0 <= new_idx < len(self._composer_children):
            self._composer_children[idx], self._composer_children[new_idx] = (
                self._composer_children[new_idx], self._composer_children[idx]
            )
            self._refresh_composer_tree()
            self._composer_tree.selection_set(str(new_idx))

    def _composer_duplicate_child(self) -> None:
        sel = self._composer_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        if 0 <= idx < len(self._composer_children):
            self._composer_children.insert(idx + 1, copy.deepcopy(self._composer_children[idx]))
            self._refresh_composer_tree()
            self._composer_tree.selection_set(str(idx + 1))

    def _refresh_composer_tree(self) -> None:
        self._composer_tree.delete(*self._composer_tree.get_children())
        for i, ch in enumerate(self._composer_children):
            rk = ch["render_key"]
            dims = self._get_texture_dims(rk)
            self._composer_tree.insert("", "end", iid=str(i), values=(
                i, f"0x{rk:08X}", dims, ch["start_delay_ms"], f"{ch['scale']:.2f}"
            ))

    def _get_texture_dims(self, render_key: int) -> str:
        found = self.nstpe_resolver.find_record(render_key)
        if found is None:
            found = self.nstp_resolver.find_record(render_key)
        if found is None:
            return "?"
        payload = found[1].payload
        if len(payload) < 4:
            return "?"
        return f"{_u16(payload, 0)}x{_u16(payload, 2)}"

    def _on_composer_child_selected(self, _event: object = None) -> None:
        sel = self._composer_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        self._show_composer_child_props(idx)

    def _show_composer_child_props(self, idx: int) -> None:
        if idx < 0 or idx >= len(self._composer_children):
            return
        ch = self._composer_children[idx]
        self._prop_vars["render_key"].set(f"0x{ch['render_key']:08X}")
        self._prop_vars["start_delay_ms"].set(str(ch["start_delay_ms"]))
        self._prop_vars["scale"].set(f"{ch['scale']:.4f}")
        self._prop_vars["family"].set(str(ch["family"]))
        self._prop_vars["kind"].set(str(ch["kind"]))
        # Render preview
        self._render_composer_child_preview(ch["render_key"])

    def _render_composer_child_preview(self, render_key: int) -> None:
        canvas = self._composer_preview_canvas
        canvas.delete("all")
        self._image_refs["composer_child"] = []
        if render_key <= 0:
            return
        found = self.nstpe_resolver.find_record(render_key)
        if found is None:
            found = self.nstp_resolver.find_record(render_key)
        if found is None:
            canvas.create_text(12, 12, anchor="nw", fill="#9aa4b2",
                text=f"No texture for 0x{render_key:08X}", font=("Consolas", 9))
            return
        path, record = found
        payload = record.payload
        if len(payload) < 8:
            return
        tex_w = _u16(payload, 0)
        tex_h = _u16(payload, 2)
        raw_pixels = payload[8:8 + tex_w * tex_h * 2]
        if len(raw_pixels) < tex_w * tex_h * 2:
            return
        try:
            fmt = _pixel_format_for_archive(path.name)
            ppm = _nstpe_to_ppm(raw_pixels, tex_w, tex_h, fmt)
            image = tk.PhotoImage(data=ppm, format="PPM")
            zoom = max(1, min(160 // max(tex_w, 1), 160 // max(tex_h, 1)))
            if zoom > 1:
                image = image.zoom(zoom, zoom)
            self._image_refs["composer_child"].append(image)
            canvas.create_text(12, 6, anchor="nw", fill="#9aa4b2",
                text=f"0x{render_key:08X}  {tex_w}x{tex_h}  {path.name}", font=("Consolas", 9))
            canvas.create_image(12, 24, anchor="nw", image=image)
        except Exception:
            pass

    def _on_composer_prop_changed(self, _event: object = None) -> None:
        sel = self._composer_tree.selection()
        if not sel:
            return
        idx = int(sel[0])
        if idx < 0 or idx >= len(self._composer_children):
            return
        ch = self._composer_children[idx]
        try:
            rk_str = self._prop_vars["render_key"].get().strip()
            ch["render_key"] = int(rk_str, 16) if rk_str.startswith("0x") else int(rk_str)
        except ValueError:
            pass
        try:
            ch["start_delay_ms"] = int(self._prop_vars["start_delay_ms"].get())
        except ValueError:
            pass
        try:
            ch["scale"] = float(self._prop_vars["scale"].get())
        except ValueError:
            pass
        try:
            ch["family"] = int(self._prop_vars["family"].get())
        except ValueError:
            pass
        try:
            ch["kind"] = int(self._prop_vars["kind"].get())
        except ValueError:
            pass
        self._refresh_composer_tree()
        self._composer_tree.selection_set(str(idx))
        self._render_composer_child_preview(ch["render_key"])

    # --- Composer: Save / Export / Import ---

    def _composer_build_effect_dict(self) -> dict[str, Any]:
        """Build an effect dict in the export JSON format from composer data."""
        template = self._composer_template
        if template is None:
            raise ArchiveParseError("No template child available — cannot build effect")

        try:
            effect_id = int(self._composer_id_var.get())
        except ValueError:
            raise ArchiveParseError("Invalid effect ID")

        children = []
        for i, ch in enumerate(self._composer_children):
            # Clone the template child and patch editable fields
            child = json.loads(json.dumps(template))  # deep copy
            child["index"] = i

            # Patch raw_prefix_hex at specific byte offsets
            prefix = bytearray(bytes.fromhex(child["raw_prefix_hex"].replace(" ", "")))
            prefix[0x04] = ch["family"]
            struct.pack_into("<I", prefix, 0x10, ch["render_key"])
            prefix[0x18] = ch["kind"]
            struct.pack_into("<f", prefix, 0x29, ch["scale"])
            struct.pack_into("<I", prefix, 0x50, ch["start_delay_ms"])
            child["raw_prefix_hex"] = _hex_full(bytes(prefix))

            # Update the decoded fields to match
            child["raw_u32_10"] = ch["render_key"]
            child["u8_04"] = ch["family"]
            child["kind_u8_18"] = ch["kind"]
            child["f32_29"] = ch["scale"]
            child["start_tick_offset_50"] = ch["start_delay_ms"]
            child["selector_u16_10"] = ch["render_key"] & 0xFFFF

            children.append(child)

        # Build raw_header
        try:
            src_rec = self.archive.get_record(812)
            src_eff = decode_nseff_effect(src_rec, export=True)
            raw_header = src_eff["raw_header"].copy()
        except (KeyError, ArchiveParseError):
            raw_header = {
                "effect_id_u32_00": effect_id,
                "raw_u32_04": 0,
                "raw_u32_08": 0,
                "child_count_u16_0c": len(children),
                "raw_0e_17_hex": "00 00 00 00 00 00 00 00 00 00",
            }

        raw_header["effect_id_u32_00"] = effect_id
        raw_header["child_count_u16_0c"] = len(children)

        return {
            "effect_id": effect_id,
            "entry_offset": 0,
            "record_header": {
                "type_tag": 0x20051104,
                "unpacked_size": 0,
                "stored_size": 0,
                "compression_flag": 0,
                "is_compressed": False,
            },
            "raw_header": raw_header,
            "runtime_layout": {},
            "children": children,
        }

    def _composer_save(self) -> None:
        try:
            effect = self._composer_build_effect_dict()
            target_id = effect["effect_id"]
            payload = encode_nseff_effect(effect, target_id=target_id)
            archive_bytes = build_nt_data_archive(self.archive, {target_id: payload})

            from tkinter import filedialog
            out_path = filedialog.asksaveasfilename(
                title="Save NSeffData.NOS",
                defaultextension=".NOS",
                filetypes=[("NOS archive", "*.NOS"), ("All files", "*.*")],
                initialfile="NSeffData.NOS",
            )
            if not out_path:
                return
            Path(out_path).write_bytes(archive_bytes)
            self._status_var.set(f"Saved effect {target_id} ({len(self._composer_children)} children) to {out_path}")
        except Exception as exc:
            if messagebox:
                messagebox.showerror("Save Error", str(exc))

    def _composer_export_json(self) -> None:
        try:
            effect = self._composer_build_effect_dict()
            from tkinter import filedialog
            out_path = filedialog.asksaveasfilename(
                title="Export Effect JSON",
                defaultextension=".json",
                filetypes=[("JSON", "*.json"), ("All files", "*.*")],
            )
            if not out_path:
                return
            Path(out_path).write_text(json.dumps(effect, indent=2, default=_json_default), encoding="utf-8")
            self._status_var.set(f"Exported effect JSON to {out_path}")
        except Exception as exc:
            if messagebox:
                messagebox.showerror("Export Error", str(exc))

    def _composer_import_json(self) -> None:
        from tkinter import filedialog
        in_path = filedialog.askopenfilename(
            title="Import Effect JSON",
            filetypes=[("JSON", "*.json"), ("All files", "*.*")],
        )
        if not in_path:
            return
        try:
            data = json.loads(Path(in_path).read_text(encoding="utf-8"))
            self._composer_id_var.set(str(data.get("effect_id", 9999)))
            self._composer_children.clear()
            for ch in data.get("children", []):
                self._composer_children.append({
                    "render_key": ch.get("raw_u32_10", 0),
                    "start_delay_ms": ch.get("start_tick_offset_50", 0),
                    "scale": ch.get("f32_29", 0.6),
                    "family": ch.get("u8_04", 0),
                    "kind": ch.get("kind_u8_18", 2),
                })
            self._refresh_composer_tree()
            self._status_var.set(f"Imported {len(self._composer_children)} children from {in_path}")
        except Exception as exc:
            if messagebox:
                messagebox.showerror("Import Error", str(exc))

    def _iter_effect_rows(self) -> Iterable[dict[str, Any]]:
        for entry in self.archive.iter_entries():
            yield self._load_effect_summary(entry.id)

    def _load_effect_summary(self, entry_id: int) -> dict[str, Any]:
        cached = self._effect_summary_cache.get(entry_id)
        if cached is not None:
            return cached

        record = self.archive.get_record(entry_id)
        row = _effect_summary_row(record)
        self._effect_summary_cache[entry_id] = row
        return row

    def _load_effect_detail(self, entry_id: int) -> dict[str, Any]:
        cached = self._effect_detail_cache.get(entry_id)
        if cached is not None:
            self._effect_detail_cache.pop(entry_id)
            self._effect_detail_cache[entry_id] = cached
            return cached

        record = self.archive.get_record(entry_id)
        effect = decode_nseff_effect(record)
        self._effect_detail_cache[entry_id] = effect
        _prune_oldest(self._effect_detail_cache, DETAIL_CACHE_LIMIT)
        return effect

    def _populate_effect_list(self, *_args: object) -> None:
        query = self._search_var.get().strip()
        self.effect_tree.delete(*self.effect_tree.get_children())
        self._visible_entry_ids.clear()

        for row in self._iter_effect_rows():
            effect_id = row["id"]
            if query and query not in str(effect_id):
                continue
            self._visible_entry_ids.append(effect_id)
            self.effect_tree.insert(
                "",
                "end",
                iid=str(effect_id),
                values=(
                    effect_id,
                    row["children"],
                    f"0x{row['size']:X}",
                    f"0x{row['offset']:X}",
                ),
            )

        self._status_var.set(f"Loaded {len(self._visible_entry_ids)} effect entries from {self.archive.path.name}")

    def _select_effect_id(self, effect_id: int) -> None:
        iid = str(effect_id)
        if not self.effect_tree.exists(iid):
            return
        self.effect_tree.selection_set(iid)
        self.effect_tree.focus(iid)
        self.effect_tree.see(iid)
        self._show_effect(effect_id)

    def _on_filter_changed(self, _event: object) -> None:
        previous = self._selected_effect_id
        self._populate_effect_list()
        if previous is not None and previous in self._visible_entry_ids:
            self._select_effect_id(previous)
        elif self._visible_entry_ids:
            self._select_effect_id(self._visible_entry_ids[0])

    def _on_right_frame_configure(self, _event: object) -> None:
        self.right_scroll_canvas.configure(scrollregion=self.right_scroll_canvas.bbox("all"))

    def _on_right_canvas_configure(self, event: object) -> None:
        self.right_scroll_canvas.itemconfigure(self._right_frame_window, width=event.width)

    def _bind_right_scroll_events(self, widget: tk.Misc) -> None:
        widget.bind("<MouseWheel>", self._on_right_mousewheel, add="+")
        widget.bind("<Button-4>", self._on_right_mousewheel, add="+")
        widget.bind("<Button-5>", self._on_right_mousewheel, add="+")
        for child in widget.winfo_children():
            self._bind_right_scroll_events(child)

    def _on_right_mousewheel(self, event: object) -> str:
        if hasattr(event, "delta") and event.delta:
            units = -int(event.delta / 120)
        elif getattr(event, "num", None) == 4:
            units = -1
        elif getattr(event, "num", None) == 5:
            units = 1
        else:
            units = 0

        if units != 0:
            self.right_scroll_canvas.yview_scroll(units, "units")
        return "break"

    def _on_nstpe_mousewheel(self, event: object) -> str:
        if hasattr(event, "delta") and event.delta:
            units = -int(event.delta / 120)
        elif getattr(event, "num", None) == 4:
            units = -1
        elif getattr(event, "num", None) == 5:
            units = 1
        else:
            units = 0

        if units != 0:
            self.nstpe_canvas.yview_scroll(units, "units")
        return "break"

    def _schedule_right_scroll_refresh(self) -> None:
        if self._right_scroll_refresh_job is not None:
            self.root.after_cancel(self._right_scroll_refresh_job)
        self._right_scroll_refresh_job = self.root.after_idle(self._refresh_right_scrollregion)

    def _refresh_right_scrollregion(self) -> None:
        self._right_scroll_refresh_job = None
        self.right_scroll_canvas.configure(scrollregion=self.right_scroll_canvas.bbox("all"))

    def _on_effect_selected(self, _event: object) -> None:
        selection = self.effect_tree.selection()
        if not selection:
            return
        self._show_effect(int(selection[0]))

    def _show_effect(self, effect_id: int) -> None:
        row = self._load_effect_summary(effect_id)
        effect = self._load_effect_detail(effect_id)
        self._selected_effect_id = effect_id

        summary_lines = [
            f"effect_id: {effect['effect_id']}",
            f"entry_offset: 0x{effect['entry_offset']:08X}",
            (
                "record_header: "
                f"tag=0x{effect['record_header']['type_tag']:08X} "
                f"size=0x{effect['record_header']['unpacked_size']:X} "
                f"stored=0x{effect['record_header']['stored_size']:X} "
                f"compressed={effect['record_header']['is_compressed']}"
            ),
            (
                "raw_header: "
                f"u32_00={effect['raw_header']['effect_id_u32_00']} "
                f"u32_04=0x{effect['raw_header']['raw_u32_04']:08X} "
                f"u32_08=0x{effect['raw_header']['raw_u32_08']:08X} "
                f"children={effect['raw_header']['child_count_u16_0c']}"
            ),
            (
                "runtime_layout: "
                f"child_array=0x{effect['runtime_layout']['child_array_offset']:X}..0x{effect['runtime_layout']['child_array_end']:X} "
                f"tail=0x{effect['runtime_layout']['tail_start']:X}..0x{effect['runtime_layout']['tail_consumed_end']:X} "
                f"remaining_tail={effect['runtime_layout']['tail_remaining_size']}"
            ),
            "note: NSeff is a composed effect definition. It references sub-assets, timing, and fixup blobs.",
        ]
        self._set_text(self.summary_text, "\n".join(summary_lines))

        self.child_tree.delete(*self.child_tree.get_children())
        for child in effect["children"]:
            self.child_tree.insert(
                "",
                "end",
                iid=f"child:{child['index']}",
                values=(
                    child["index"],
                    f"0x{child['raw_u32_10']:08X}",
                    child["selector_u16_10"],
                    child["kind_u8_18"],
                    child["start_tick_offset_50"],
                    str(child["fixup_60"]["counts"]),
                    child["fixup_84"]["count"],
                    child["fixup_90"]["count"],
                    str(child["fixup_9c"]["counts"]),
                ),
            )

        self._draw_timeline(effect)

        if effect["children"]:
            first_child_iid = "child:0"
            self._ignore_child_selection = True
            self.child_tree.selection_set(first_child_iid)
            self.child_tree.focus(first_child_iid)
            self.child_tree.see(first_child_iid)
            self._ignore_child_selection = False
            self._show_child(effect["children"][0])
        else:
            self._set_text(self.detail_text, "")
            self._set_text(self.linked_text, "")
            self._draw_canvas_message(self.nstpe_canvas, "No child selected")
            self._draw_canvas_message(self.nspp_canvas, "No child selected")
            self._draw_canvas_message(self.combined_canvas, "No child selected")
            self._current_child = None
            self._rendered_preview_signatures.clear()

        self._status_var.set(
            f"Selected effect {effect_id} with {effect['raw_header']['child_count_u16_0c']} children"
        )
        self._schedule_right_scroll_refresh()

    def _draw_timeline(self, effect: dict[str, Any]) -> None:
        canvas = self.timeline_canvas
        canvas.delete("all")
        canvas.update_idletasks()

        children = effect["children"]
        left_pad = 70
        right_pad = 24
        top_pad = 18
        row_height = 22
        needed_height = max(160, top_pad + 20 + len(children) * row_height + 16)
        canvas.configure(height=needed_height)

        width = max(canvas.winfo_width(), 600)
        height = max(canvas.winfo_height(), needed_height)
        usable_width = max(1, width - left_pad - right_pad)

        max_start = max((child["start_tick_offset_50"] for child in children), default=0)
        timeline_max = max(max_start, 1000)

        canvas.create_rectangle(0, 0, width, height, fill="#101114", outline="")
        canvas.create_text(12, 10, anchor="w", fill="#d7dce2", text="start_tick_offset_50 timeline", font=("Segoe UI", 10, "bold"))

        for tick in range(0, timeline_max + 1, 500):
            x = left_pad + int((tick / timeline_max) * usable_width)
            canvas.create_line(x, top_pad, x, height - 12, fill="#2d323a")
            canvas.create_text(x, height - 6, text=str(tick), fill="#9aa4b2", anchor="s", font=("Consolas", 9))

        for index, child in enumerate(children):
            y = top_pad + 14 + index * row_height
            start_tick = child["start_tick_offset_50"]
            x = left_pad + int((start_tick / timeline_max) * usable_width)
            color = "#7cc7ff" if child["kind_u8_18"] == 2 else "#ffd166"
            canvas.create_text(8, y, anchor="w", fill="#d7dce2", text=f"{index:02d}", font=("Consolas", 9))
            canvas.create_line(left_pad, y, left_pad + usable_width, y, fill="#1a1f26")
            canvas.create_oval(x - 4, y - 4, x + 4, y + 4, fill=color, outline="")
            canvas.create_text(
                min(x + 10, width - 10),
                y,
                anchor="w",
                fill="#c0c7d1",
                text=f"key=0x{child['raw_u32_10']:08X} sel={child['selector_u16_10']}",
                font=("Consolas", 9),
            )

    def _on_child_selected(self, _event: object) -> None:
        if self._ignore_child_selection:
            return
        if self._selected_effect_id is None:
            return
        selection = self.child_tree.selection()
        if not selection:
            return
        child_index = int(selection[0].split(":")[1])
        effect = self._load_effect_detail(self._selected_effect_id)
        child = effect["children"][child_index]
        self._show_child(child)

    def _on_notebook_changed(self, _event: object) -> None:
        if self._current_child is not None:
            self._schedule_preview_render(self._current_child)

    def _show_child(self, child: dict[str, Any]) -> None:
        self._current_child = child
        text = json.dumps(child, indent=2, default=_json_default)
        self._set_text(self.detail_text, text)
        self._set_text(self.linked_text, self._build_linked_record_text(child))
        self._schedule_preview_render(child)
        self._schedule_right_scroll_refresh()

    def _build_linked_record_text(self, child: dict[str, Any]) -> str:
        spawn = _classify_nseff_child_spawn(child)
        render_hits = self._resolve_portal_render_key_hits(child["raw_u32_10"])
        lines = [
            "Selected NSeff child spawn path.",
            "This browser no longer claims a direct NSmp/NSpp preview for NSeff children because that link is not proven from the client.",
            "",
            f"family_u8_04 = {child['u8_04']} ({spawn['family_name']})",
            f"u8_05 = {child['u8_05']}",
            f"motion_u8_06 = {child['attach_mode_06']} ({spawn['motion_desc']})",
            f"schedule_flag_u8_07 = {child['emit_flag_07']}",
            f"render_key_u32_10 = 0x{child['raw_u32_10']:08X}",
            f"kind_u8_18 = {child['kind_u8_18']}",
            f"start_tick_offset_50 = {child['start_tick_offset_50']}",
            f"timing_u32_54 = 0x{child['raw_u32_54']:08X}",
            f"logic_u8_5a = {child['logic_u8_5a']}",
            f"logic_u8_5b = {child['logic_u8_5b']}",
            f"logic_u8_5c = {child['logic_u8_5c']}",
            f"logic_u8_5d = {child['logic_u8_5d']}",
            "",
            f"constructor_family = {spawn['constructor_family']}",
            "",
        ]

        lines.append("What the client actually does")
        lines.append("  0x0049c658 resolves the NSeff effect entry from NSeffData.NOS.")
        lines.append("  0x0049caa4 iterates each 0xC0 child record and picks a constructor family from child+0x04 and child+0x18.")
        lines.append("  0x004994A8 later calls 0x00498C14 with the saved raw child pointer in eax, so the render path reads the raw child bytes directly.")
        lines.append("  0x00498C82 sends child+0x54 into 0x00498434 for timing/frame selection.")
        lines.append("  0x00499098 loads edx = dword ptr [child+0x10] and passes it to 0x004881DC as the render-resource key.")
        lines.append("  That render-resource path is separate from the sprite-bank path that uses NSmn/NSpn + NSmc/NSpc/NSpm + NSmp/NSpp.")
        lines.append("")
        lines.append("Confirmed archive lookup")
        lines.append("  The portal render key is the full 32-bit dword at child+0x10, not only selector_u16_10.")
        if render_hits:
            lines.extend(f"  {line}" for line in render_hits)
        else:
            lines.append("  No NStg/NStge archive record was resolved for this render key in the current data directory.")

        pixel_hit = self._resolve_nstpe_pixel_hit(child["raw_u32_10"])
        if pixel_hit:
            lines.append(f"  {pixel_hit}")
        else:
            lines.append("  No NStpe/NStp pixel record was resolved for this render key.")

        lines.append("  The old direct NSmp/NSpp preview was wrong because raw_u32_08/raw_u32_0c are not the loader key used by 0x00498C14.")
        lines.append("")
        lines.append("Separate sprite-bank system")
        lines.append(f"  NSmp archives found: {self.nsmp_resolver.describe()}")
        lines.append(f"  NSpp archives found: {self.nspp_resolver.describe()}")
        lines.append(f"  NSmn selector file loaded: {'yes' if self.nsmn_meta is not None else 'no'}")
        lines.append(f"  NSpn selector file loaded: {'yes' if self.nspn_meta is not None else 'no'}")
        lines.append("  Use `show-bank` if you want to inspect raw NSmp/NSpp records directly.")
        return "\n".join(lines)

    def _resolve_portal_render_key_hits(self, render_key: int) -> list[str]:
        hits: list[str] = []
        for resolver in (self.nstge_resolver, self.nstg_resolver):
            found = resolver.find_record(render_key)
            if found is None:
                continue
            path, record = found
            hits.append(
                f"{resolver.label}: {path.name} contains id 0x{render_key:08X} "
                f"(tag=0x{record.header.type_tag:08X} size=0x{record.header.unpacked_size:X})"
            )
        return hits

    def _resolve_nstpe_pixel_hit(self, render_key: int) -> Optional[str]:
        for resolver in (self.nstpe_resolver, self.nstp_resolver):
            found = resolver.find_record(render_key)
            if found is None:
                continue
            path, record = found
            payload = record.payload
            if len(payload) >= 8:
                tex_w = _u16(payload, 0)
                tex_h = _u16(payload, 2)
                return (
                    f"{resolver.label}: {path.name} contains pixel id 0x{render_key:08X} ({render_key}) "
                    f"texture={tex_w}x{tex_h} payload={record.header.unpacked_size} bytes"
                )
            return f"{resolver.label}: {path.name} contains id 0x{render_key:08X} (payload too small)"
        return None

    def _describe_resolved_record(self, resolver: ArchiveResolver, entry_id: int) -> str:
        found = resolver.find_record(entry_id)
        if found is None:
            return f"{resolver.label}: id {entry_id} not found"

        path, record = found
        preview = _hex_preview(record.payload, limit=64)
        return (
            f"{resolver.label}: {path.name} id={entry_id} "
            f"tag=0x{record.header.type_tag:08X} "
            f"size=0x{record.header.unpacked_size:X} "
            f"compressed={record.header.is_compressed}\n"
            f"preview: {preview}"
        )

    def _get_ccinf_entry(self, archive: Optional[CcInfArchive], selector: int) -> Optional[CcInfEntry]:
        if archive is None:
            return None
        if selector < 0 or selector >= len(archive.entries):
            return None
        return archive.entries[selector]

    def _resolve_nspn_candidates(self, child: dict[str, Any]) -> list[dict[str, Any]]:
        entry = self._get_ccinf_entry(self.nspn_meta, child["selector_u16_10"])
        if entry is None:
            return []

        candidates: list[dict[str, Any]] = []
        target_key = child["raw_u32_0c"]
        for table_index, table in enumerate(entry.tables):
            for item in table:
                if item.key != target_key:
                    continue
                found = self.nspp_resolver.find_record(item.value)
                if found is None:
                    continue
                path, record = found
                candidates.append(
                    {
                        "table_index": table_index,
                        "key": item.key,
                        "record_id": item.value,
                        "path": path,
                        "record": record,
                    }
                )
        return candidates

    def _summarize_ccinf_entry(self, label: str, entry: CcInfEntry) -> str:
        counts = [len(table) for table in entry.tables]
        header_hex = ", ".join(f"0x{word:08X}" for word in entry.header_words)
        return f"{label} selector {entry.index}: header=[{header_hex}] table_counts={counts}"

    def _get_bank_record(self, label: str, path: Path, record: NtDataRecord) -> BankRecord:
        key = (label, path, record.entry.id)
        cached = self._bank_record_cache.get(key)
        if cached is not None:
            self._bank_record_cache.pop(key)
            self._bank_record_cache[key] = cached
            return cached

        bank_record = decode_bank_record(record, label)
        self._bank_record_cache[key] = bank_record
        _prune_oldest(self._bank_record_cache, BANK_CACHE_LIMIT)
        return bank_record

    def _schedule_preview_render(self, child: dict[str, Any]) -> None:
        self._pending_preview_child = child
        if self._preview_render_job is not None:
            self.root.after_cancel(self._preview_render_job)
        self._preview_render_job = self.root.after(40, self._flush_preview_render)

    def _flush_preview_render(self) -> None:
        self._preview_render_job = None
        if self._pending_preview_child is None:
            return
        child = self._pending_preview_child
        self._pending_preview_child = None

        detail_tab = self.detail_tabs.tab(self.detail_tabs.select(), "text")
        if detail_tab != "Linked Records":
            return

        preview_tab = self.preview_tabs.tab(self.preview_tabs.select(), "text")
        signature = (child["raw_u32_10"], child["raw_u32_08"], child["raw_u32_0c"], child["selector_u16_10"])
        if self._rendered_preview_signatures.get(preview_tab) == signature:
            return

        self._render_linked_previews(child, preview_tab)
        self._rendered_preview_signatures[preview_tab] = signature
        self._schedule_right_scroll_refresh()

    def _render_linked_previews(self, child: dict[str, Any], preview_tab: str) -> None:
        if preview_tab == "NStpe":
            self._render_nstpe_preview(child)
            return
        if preview_tab == "NSpp":
            self._draw_nseff_preview_disabled(
                self.nspp_canvas,
                child,
                "NSpp preview disabled",
                "NSeff child records are not proven to map directly to NSpp ids. The old preview was showing unrelated sprite-bank records.",
            )
            return
        if preview_tab == "Combined Guess":
            self._draw_nseff_preview_disabled(
                self.combined_canvas,
                child,
                "Combined preview disabled",
                "The combined NSmp/NSpp preview was removed because the portal NSeff path is constructor-driven and does not prove a direct bank mapping.",
            )

    def _draw_nseff_preview_disabled(
        self,
        canvas: tk.Canvas,
        child: dict[str, Any],
        title: str,
        detail: str,
    ) -> None:
        spawn = _classify_nseff_child_spawn(child)
        message = (
            f"{title}\n\n"
            f"{detail}\n\n"
            f"confirmed render key: 0x{child['raw_u32_10']:08X}\n"
            f"timing value @+0x54: 0x{child['raw_u32_54']:08X}\n"
            f"child family: {child['u8_04']} ({spawn['family_name']})\n"
            f"child kind: {child['kind_u8_18']}\n"
            f"child motion mode: {child['attach_mode_06']}\n"
            f"constructor family: {spawn['constructor_family']}\n\n"
            "Relevant client path:\n"
            "  0x0049c658 -> resolve NSeffData effect\n"
            "  0x0049caa4 -> pick per-child constructor from child+0x04 and child+0x18\n"
            "  0x004994A8 -> pass the raw child pointer into 0x00498C14\n"
            "  0x00499098 -> read dword ptr [child+0x10] as the render-resource key\n"
            "  0x00498C82 -> use dword ptr [child+0x54] for timing/frame selection\n\n"
            "Use `show-bank` separately if you want to inspect raw NSmpData*.NOS or NSppData*.NOS entries."
        )
        self._draw_canvas_message(canvas, message)

    def _render_nstpe_preview(self, child: dict[str, Any]) -> None:
        canvas = self.nstpe_canvas
        canvas.delete("all")
        self._image_refs["nstpe"] = []

        render_key = child["raw_u32_10"]
        # Try NStpe first, then NStp for 0x01xxxxxx keys
        found = self.nstpe_resolver.find_record(render_key)
        resolver_label = "NStpe"
        if found is None:
            found = self.nstp_resolver.find_record(render_key)
            resolver_label = "NStp"
        if found is None:
            self._draw_canvas_message(
                canvas,
                f"No NStpe/NStp pixel record found for render key 0x{render_key:08X} ({render_key})",
            )
            return

        path, record = found
        payload = record.payload
        if len(payload) < 8:
            self._draw_canvas_message(canvas, f"NStpe record payload too small ({len(payload)} bytes)")
            return

        tex_w = _u16(payload, 0)
        tex_h = _u16(payload, 2)
        fmt_byte = _u8(payload, 4)
        pixel_data_size = tex_w * tex_h * 2
        pixel_start = 8

        width = max(canvas.winfo_width(), 800)
        y = 12
        canvas.create_text(
            12, y, anchor="w", fill="#d7dce2",
            text=f"{resolver_label} texture preview — {path.name}",
            font=("Segoe UI", 10, "bold"),
        )
        y += 22
        canvas.create_text(
            12, y, anchor="w", fill="#9aa4b2",
            text=f"render_key=0x{render_key:08X} ({render_key})  size={tex_w}x{tex_h}  fmt_byte={fmt_byte}  payload={len(payload)} bytes",
            font=("Consolas", 9),
        )
        y += 22

        if pixel_start + pixel_data_size > len(payload):
            # Multi-plane or large texture — try rendering just the first plane
            available = len(payload) - pixel_start
            if available >= pixel_data_size:
                pass  # we have enough
            else:
                canvas.create_text(
                    12, y, anchor="w", fill="#ff8c69",
                    text=f"Payload has {available} pixel bytes but {tex_w}x{tex_h}x2={pixel_data_size} expected. Rendering what's available.",
                    font=("Consolas", 9), width=width - 24,
                )
                y += 22
                # Adjust to render partial
                pixel_data_size = available
                tex_h = pixel_data_size // (tex_w * 2) if tex_w > 0 else 0

        if tex_w == 0 or tex_h == 0:
            self._draw_canvas_message(canvas, "Texture dimensions are zero")
            return

        raw_pixels = payload[pixel_start:pixel_start + tex_w * tex_h * 2]

        # Build PPM image
        try:
            fmt = _pixel_format_for_archive(path.name)
            ppm = _nstpe_to_ppm(raw_pixels, tex_w, tex_h, fmt)
            image = tk.PhotoImage(data=ppm, format="PPM")
            # Zoom small textures for visibility
            zoom = max(1, min(400 // max(tex_w, 1), 400 // max(tex_h, 1)))
            if zoom > 1:
                image = image.zoom(zoom, zoom)
            self._image_refs["nstpe"].append(image)
            canvas.create_image(12, y, anchor="nw", image=image)
            y += (tex_h * zoom) + 12
        except Exception as exc:
            canvas.create_text(
                12, y, anchor="nw", fill="#ff8c69",
                text=f"Failed to render texture: {exc}",
                font=("Consolas", 9), width=width - 24,
            )
            y += 22

        canvas.configure(scrollregion=(0, 0, width, y + 12))

    def _render_nspp_preview(self, child: dict[str, Any]) -> None:
        preview_sources: list[dict[str, Any]] = []
        direct_found = self.nspp_resolver.find_record(child["raw_u32_0c"])
        if direct_found is not None:
            path, record = direct_found
            preview_sources.append(
                {
                    "title": f"Direct NSpp raw_u32_0c -> id {child['raw_u32_0c']} ({path.name})",
                    "path": path,
                    "record": record,
                }
            )

        seen_ids = {child["raw_u32_0c"]}
        for candidate in self._resolve_nspn_candidates(child):
            record_id = candidate["record_id"]
            if record_id in seen_ids:
                continue
            seen_ids.add(record_id)
            preview_sources.append(
                {
                    "title": (
                        f"NSpn selector {child['selector_u16_10']} table {candidate['table_index']} "
                        f"key {candidate['key']} -> NSpp id {record_id} ({candidate['path'].name})"
                    ),
                    "path": candidate["path"],
                    "record": candidate["record"],
                }
            )

        if not preview_sources:
            self._draw_canvas_message(
                self.nspp_canvas,
                f"No NSpp preview source was resolved for raw_u32_0c={child['raw_u32_0c']} selector={child['selector_u16_10']}",
            )
            return

        self._render_bank_preview_records(
            self.nspp_canvas,
            "nspp",
            preview_sources[:6],
            "NSpp",
            "argb4444",
            max_frames_per_record=4,
        )

    def _make_preview_image(
        self,
        frame: BankFrame,
        mode: str,
        max_thumb_width: int = 150,
        max_thumb_height: int = 110,
    ) -> tk.PhotoImage:
        ppm = _frame_to_ppm(frame, mode)
        image = tk.PhotoImage(data=ppm, format="PPM")
        zoom = max(1, min(max_thumb_width // max(frame.width, 1), max_thumb_height // max(frame.height, 1)))
        if zoom > 1:
            image = image.zoom(zoom, zoom)
        return image

    def _render_bank_preview_records(
        self,
        canvas: tk.Canvas,
        image_key: str,
        preview_sources: list[dict[str, Any]],
        label: str,
        mode: str,
        max_frames_per_record: int,
    ) -> None:
        canvas.delete("all")
        self._image_refs[image_key] = []

        width = max(canvas.winfo_width(), 800)
        y = 12
        canvas.create_text(
            12,
            y,
            anchor="w",
            fill="#d7dce2",
            text=f"{label} preview as {mode}",
            font=("Segoe UI", 10, "bold"),
        )
        y += 24

        for source in preview_sources:
            path = source["path"]
            record = source["record"]
            try:
                bank_record = self._get_bank_record(label, path, record)
            except ArchiveParseError as exc:
                canvas.create_text(
                    12,
                    y,
                    anchor="nw",
                    fill="#ff8c69",
                    text=f"{source['title']}: decode failed: {exc}",
                    font=("Consolas", 9),
                    width=width - 24,
                )
                y += 36
                continue

            y = self._render_bank_group(
                canvas,
                image_key,
                y,
                source["title"],
                bank_record,
                mode,
                max_frames_per_record,
            )

        canvas.configure(height=max(260, y + 12))

    def _render_bank_group(
        self,
        canvas: tk.Canvas,
        image_key: str,
        start_y: int,
        title: str,
        bank_record: BankRecord,
        mode: str,
        max_frames: int,
    ) -> int:
        width = max(canvas.winfo_width(), 800)
        canvas.create_text(
            12,
            start_y,
            anchor="nw",
            fill="#d7dce2",
            text=(
                f"{title}\n"
                f"frames={bank_record.frame_count} unpacked=0x{bank_record.unpacked_size:X}"
            ),
            font=("Consolas", 9),
            width=width - 24,
        )

        thumb_x = 16
        thumb_y = start_y + 34
        row_height = 0
        shown = 0
        for frame in bank_record.frames[:max_frames]:
            if not frame.is_size_match:
                canvas.create_text(
                    thumb_x,
                    thumb_y,
                    anchor="nw",
                    fill="#ff8c69",
                    text=f"frame {frame.index}: expected 0x{frame.expected_size:X}, got 0x{len(frame.raw_pixels):X}",
                    font=("Consolas", 9),
                )
                thumb_y += 18
                continue

            image = self._make_preview_image(frame, mode)
            self._image_refs[image_key].append(image)
            shown += 1

            rendered_width = image.width()
            rendered_height = image.height()
            if thumb_x + rendered_width + 16 > width:
                thumb_x = 16
                thumb_y += row_height + 36
                row_height = 0

            canvas.create_rectangle(
                thumb_x - 2,
                thumb_y - 2,
                thumb_x + rendered_width + 2,
                thumb_y + rendered_height + 2,
                outline="#3a4350",
            )
            canvas.create_image(thumb_x, thumb_y, anchor="nw", image=image)
            canvas.create_text(
                thumb_x,
                thumb_y + rendered_height + 8,
                anchor="nw",
                fill="#c0c7d1",
                text=(
                    f"f{frame.index}  {frame.width}x{frame.height}\n"
                    f"origin=({frame.origin_x},{frame.origin_y})  off=0x{frame.data_offset:X}"
                ),
                font=("Consolas", 9),
                width=max(rendered_width, 120),
            )

            thumb_x += rendered_width + 24
            row_height = max(row_height, rendered_height + 36)

        footer_y = thumb_y + row_height + 18
        if shown == 0:
            canvas.create_text(
                16,
                footer_y,
                anchor="nw",
                fill="#9aa4b2",
                text="No size-matching frames were available for preview",
                font=("Consolas", 9),
            )
            footer_y += 18

        if bank_record.frame_count > max_frames:
            canvas.create_text(
                16,
                footer_y,
                anchor="nw",
                fill="#9aa4b2",
                text=f"Showing first {max_frames} of {bank_record.frame_count} frames",
                font=("Consolas", 9),
            )
            footer_y += 18

        return footer_y + 16

    def _render_combined_preview(self, child: dict[str, Any]) -> None:
        canvas = self.combined_canvas
        canvas.delete("all")
        self._image_refs["combined"] = []

        nsmp_found = self.nsmp_resolver.find_record(child["raw_u32_08"])
        nspp_found = self.nspp_resolver.find_record(child["raw_u32_0c"])
        if nsmp_found is None or nspp_found is None:
            self._draw_canvas_message(canvas, "Combined preview unavailable because NSmp or NSpp was not resolved")
            return

        nsmp_path, nsmp_record = nsmp_found
        try:
            nsmp_bank = self._get_bank_record("NSmp", nsmp_path, nsmp_record)
        except ArchiveParseError as exc:
            self._draw_canvas_message(canvas, f"Combined preview decode failed: {exc}")
            return

        width = max(canvas.winfo_width(), 800)
        canvas.create_text(
            12,
            12,
            anchor="w",
            fill="#d7dce2",
            text="Combined guess: direct NSmp RGB565 color with direct or selector-resolved NSpp alpha guess",
            font=("Segoe UI", 10, "bold"),
        )
        y = 36

        nspp_sources: list[dict[str, Any]] = []
        direct_nspp_path, direct_nspp_record = nspp_found
        nspp_sources.append(
            {
                "title": f"Direct NSpp raw_u32_0c -> id {child['raw_u32_0c']} ({direct_nspp_path.name})",
                "path": direct_nspp_path,
                "record": direct_nspp_record,
            }
        )

        seen_ids = {child["raw_u32_0c"]}
        for candidate in self._resolve_nspn_candidates(child):
            record_id = candidate["record_id"]
            if record_id in seen_ids:
                continue
            seen_ids.add(record_id)
            nspp_sources.append(
                {
                    "title": (
                        f"NSpn selector {child['selector_u16_10']} table {candidate['table_index']} "
                        f"key {candidate['key']} -> NSpp id {record_id} ({candidate['path'].name})"
                    ),
                    "path": candidate["path"],
                    "record": candidate["record"],
                }
            )

        rendered_any = False
        for source in nspp_sources[:6]:
            try:
                nspp_bank = self._get_bank_record("NSpp", source["path"], source["record"])
            except ArchiveParseError as exc:
                canvas.create_text(
                    12,
                    y,
                    anchor="nw",
                    fill="#ff8c69",
                    text=f"{source['title']}: decode failed: {exc}",
                    font=("Consolas", 9),
                    width=width - 24,
                )
                y += 36
                continue

            y, rendered_group = self._render_combined_group(canvas, y, source["title"], nsmp_bank, nspp_bank)
            rendered_any = rendered_any or rendered_group

        if not rendered_any:
            canvas.create_text(
                12,
                y,
                anchor="nw",
                fill="#9aa4b2",
                text="No same-size NSmp/NSpp frame pair was found for any resolved preview source",
                font=("Consolas", 9),
                width=width - 24,
            )
            y += 36

        canvas.configure(height=max(260, y + 12))

    def _render_combined_group(
        self,
        canvas: tk.Canvas,
        start_y: int,
        title: str,
        nsmp_bank: BankRecord,
        nspp_bank: BankRecord,
    ) -> tuple[int, bool]:
        width = max(canvas.winfo_width(), 800)
        canvas.create_text(
            12,
            start_y,
            anchor="nw",
            fill="#d7dce2",
            text=title,
            font=("Consolas", 9),
            width=width - 24,
        )

        matching_pairs: list[tuple[BankFrame, BankFrame]] = []
        for nsmp_frame in nsmp_bank.frames:
            for nspp_frame in nspp_bank.frames:
                if nsmp_frame.width == nspp_frame.width and nsmp_frame.height == nspp_frame.height:
                    matching_pairs.append((nsmp_frame, nspp_frame))
                    break

        if not matching_pairs:
            canvas.create_text(
                16,
                start_y + 18,
                anchor="nw",
                fill="#9aa4b2",
                text="No same-size NSmp/NSpp frame pair",
                font=("Consolas", 9),
            )
            return start_y + 42, False

        x = 16
        y = start_y + 24
        row_height = 0
        shown = 0
        for nsmp_frame, nspp_frame in matching_pairs[:4]:
            ppm = _combine_bank_frames_ppm(nsmp_frame, nspp_frame)
            if ppm is None:
                continue
            image = tk.PhotoImage(data=ppm, format="PPM")
            zoom = max(1, min(150 // max(nsmp_frame.width, 1), 110 // max(nsmp_frame.height, 1)))
            if zoom > 1:
                image = image.zoom(zoom, zoom)
            self._image_refs["combined"].append(image)
            shown += 1

            rendered_width = image.width()
            rendered_height = image.height()
            if x + rendered_width + 16 > width:
                x = 16
                y += row_height + 36
                row_height = 0

            canvas.create_rectangle(x - 2, y - 2, x + rendered_width + 2, y + rendered_height + 2, outline="#3a4350")
            canvas.create_image(x, y, anchor="nw", image=image)
            canvas.create_text(
                x,
                y + rendered_height + 8,
                anchor="nw",
                fill="#c0c7d1",
                text=(
                    f"NSmp f{nsmp_frame.index} + NSpp f{nspp_frame.index}\n"
                    f"{nsmp_frame.width}x{nsmp_frame.height}"
                ),
                font=("Consolas", 9),
                width=max(rendered_width, 120),
            )

            x += rendered_width + 24
            row_height = max(row_height, rendered_height + 36)

        footer_y = y + row_height + 18
        if shown == 0:
            canvas.create_text(
                16,
                footer_y,
                anchor="nw",
                fill="#9aa4b2",
                text="No renderable combined frames were produced",
                font=("Consolas", 9),
            )
            footer_y += 18
        if len(matching_pairs) > 4:
            canvas.create_text(
                16,
                footer_y,
                anchor="nw",
                fill="#9aa4b2",
                text=f"Showing first 4 of {len(matching_pairs)} matching same-size frame pairs",
                font=("Consolas", 9),
            )
            footer_y += 18
        return footer_y + 16, shown > 0

    def _draw_canvas_message(self, canvas: tk.Canvas, text: str) -> None:
        canvas.delete("all")
        canvas.configure(height=260)
        canvas.create_text(
            12,
            12,
            anchor="nw",
            fill="#d7dce2",
            text=text,
            font=("Consolas", 10),
            width=max(canvas.winfo_width() - 24, 400),
        )

    def _set_text(self, widget: tk.Text, value: str) -> None:
        widget.configure(state="normal")
        widget.delete("1.0", "end")
        widget.insert("1.0", value)
        widget.configure(state="disabled")

    def run(self) -> int:
        self.root.mainloop()
        return 0


class NsgtdBrowser:
    def __init__(self, archive: NsgtdArchive, initial_selector: Optional[str] = None) -> None:
        if tk is None or ttk is None or filedialog is None:
            raise ArchiveParseError("Tkinter is not available in this Python installation")

        self.archive = archive
        self.root = tk.Tk()
        self.root.title(f"NSgtdData Browser - {archive.path.name}")
        self.root.geometry("1420x900")
        self.root.minsize(980, 640)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)

        self._filter_var = tk.StringVar()
        self._status_var = tk.StringVar(value=f"Loaded {len(self.archive.entries)} entries from {self.archive.path.name}")
        self._entry_info_var = tk.StringVar(value="Select an entry to inspect and edit it.")
        self._strict_layout_var = tk.BooleanVar(value=True)
        self._selected_entry_id: Optional[int] = None
        self._visible_entry_ids: list[int] = []
        self._decoded_cache: dict[int, bytes] = {}
        self._modified_payloads: dict[int, bytes] = {}
        self._non_strict_entry_ids: set[int] = set()
        self._loading_editor = False
        self._current_text_dirty = False

        self._build_ui()
        self._filter_var.trace_add("write", self._on_filter_changed)
        self.root.bind("<Control-s>", self._on_ctrl_s, add="+")
        self.root.bind("<Control-S>", self._on_ctrl_s, add="+")
        self.root.bind("<Control-Return>", self._on_ctrl_enter, add="+")

        self._populate_entry_list()
        if initial_selector:
            self._select_entry(initial_selector)
        elif self.archive.entries:
            self._select_entry(self.archive.entries[0].entry_id)

    def _build_ui(self) -> None:
        self.root.columnconfigure(0, weight=1)
        self.root.rowconfigure(1, weight=1)

        toolbar = ttk.Frame(self.root, padding=8)
        toolbar.grid(row=0, column=0, sticky="ew")
        toolbar.columnconfigure(9, weight=1)

        ttk.Label(toolbar, text="Filter").grid(row=0, column=0, sticky="w")
        filter_entry = ttk.Entry(toolbar, textvariable=self._filter_var, width=22)
        filter_entry.grid(row=0, column=1, sticky="w", padx=(6, 8))
        filter_entry.focus_set()
        ttk.Button(toolbar, text="Reload", command=self._reload_entries).grid(row=0, column=2, sticky="w", padx=2)
        ttk.Button(toolbar, text="Apply Current", command=self._apply_current_entry).grid(row=0, column=3, sticky="w", padx=2)
        ttk.Button(toolbar, text="Revert Current", command=self._revert_current_entry).grid(row=0, column=4, sticky="w", padx=2)
        ttk.Button(toolbar, text="Export Entry...", command=self._export_current_entry).grid(row=0, column=5, sticky="w", padx=2)
        ttk.Button(toolbar, text="Import File...", command=self._import_current_entry).grid(row=0, column=6, sticky="w", padx=2)
        ttk.Checkbutton(toolbar, text="Strict Layout", variable=self._strict_layout_var).grid(row=0, column=7, sticky="w", padx=(12, 2))
        ttk.Button(toolbar, text="Save .NOS...", command=self._save_archive).grid(row=0, column=8, sticky="w", padx=(8, 2))
        ttk.Label(
            toolbar,
            text="Overwrite saves create .bak; blocked strict edits can be retried non-strict per entry.",
            foreground="#5c6570",
        ).grid(row=0, column=9, sticky="e")

        main_pane = ttk.Panedwindow(self.root, orient="horizontal")
        main_pane.grid(row=1, column=0, sticky="nsew")

        left_frame = ttk.Frame(main_pane, padding=(8, 0, 4, 8))
        right_frame = ttk.Frame(main_pane, padding=(4, 0, 8, 8))
        main_pane.add(left_frame, weight=1)
        main_pane.add(right_frame, weight=3)

        left_frame.columnconfigure(0, weight=1)
        left_frame.rowconfigure(1, weight=1)
        right_frame.columnconfigure(0, weight=1)
        right_frame.rowconfigure(1, weight=1)

        ttk.Label(left_frame, text="Archive Entries").grid(row=0, column=0, sticky="w", pady=(0, 6))
        self.entry_tree = ttk.Treeview(
            left_frame,
            columns=("id", "name", "flag", "size", "state"),
            show="headings",
            selectmode="browse",
        )
        self.entry_tree.heading("id", text="ID")
        self.entry_tree.heading("name", text="Name")
        self.entry_tree.heading("flag", text="Flag")
        self.entry_tree.heading("size", text="Size")
        self.entry_tree.heading("state", text="State")
        self.entry_tree.column("id", width=54, anchor="e")
        self.entry_tree.column("name", width=180, anchor="w")
        self.entry_tree.column("flag", width=52, anchor="center")
        self.entry_tree.column("size", width=88, anchor="e")
        self.entry_tree.column("state", width=80, anchor="center")
        self.entry_tree.grid(row=1, column=0, sticky="nsew")
        self.entry_tree.bind("<<TreeviewSelect>>", self._on_entry_selected)
        self.entry_tree.tag_configure("modified", foreground="#0b6aa2")

        entry_scroll = ttk.Scrollbar(left_frame, orient="vertical", command=self.entry_tree.yview)
        entry_scroll.grid(row=1, column=1, sticky="ns")
        self.entry_tree.configure(yscrollcommand=entry_scroll.set)

        info_frame = ttk.LabelFrame(right_frame, text="Entry Summary", padding=8)
        info_frame.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        info_frame.columnconfigure(0, weight=1)
        info_label = ttk.Label(info_frame, textvariable=self._entry_info_var, justify="left")
        info_label.grid(row=0, column=0, sticky="ew")

        editor_frame = ttk.LabelFrame(right_frame, text="Decoded Editor", padding=8)
        editor_frame.grid(row=1, column=0, sticky="nsew")
        editor_frame.columnconfigure(0, weight=1)
        editor_frame.rowconfigure(0, weight=1)

        self.editor_text = tk.Text(
            editor_frame,
            wrap="none",
            undo=True,
            font=("Consolas", 10),
            tabs=("1.4c",),
        )
        self.editor_text.grid(row=0, column=0, sticky="nsew")
        self.editor_text.bind("<<Modified>>", self._on_editor_modified)

        editor_scroll_y = ttk.Scrollbar(editor_frame, orient="vertical", command=self.editor_text.yview)
        editor_scroll_y.grid(row=0, column=1, sticky="ns")
        editor_scroll_x = ttk.Scrollbar(editor_frame, orient="horizontal", command=self.editor_text.xview)
        editor_scroll_x.grid(row=1, column=0, sticky="ew")
        self.editor_text.configure(yscrollcommand=editor_scroll_y.set, xscrollcommand=editor_scroll_x.set)

        status = ttk.Label(self.root, textvariable=self._status_var, anchor="w", padding=(8, 4))
        status.grid(row=2, column=0, sticky="ew")

    def _tree_row_values(self, entry: NsgtdEntry) -> tuple[int, str, int, str, str]:
        if entry.entry_id in self._modified_payloads:
            stored_payload, written_flag = prepare_nsgtd_replacement(
                entry,
                self._modified_payloads[entry.entry_id],
                original_stored_payload=self.archive.get_stored_payload(entry),
                strict_layout=False,
            )
            return entry.entry_id, entry.name, written_flag, str(len(stored_payload)), "modified"
        return entry.entry_id, entry.name, entry.encoding_flag, str(entry.stored_size), ""

    def _populate_entry_list(self) -> None:
        query = self._filter_var.get().strip().lower()
        previous = self._selected_entry_id
        self.entry_tree.delete(*self.entry_tree.get_children())
        self._visible_entry_ids.clear()

        for entry in self.archive.entries:
            if query and query not in entry.name.lower() and query not in str(entry.entry_id):
                continue
            self._visible_entry_ids.append(entry.entry_id)
            tags = ("modified",) if entry.entry_id in self._modified_payloads else ()
            self.entry_tree.insert(
                "",
                "end",
                iid=str(entry.entry_id),
                values=self._tree_row_values(entry),
                tags=tags,
            )

        if previous is not None and previous in self._visible_entry_ids:
            self._select_entry(previous)
        elif self._visible_entry_ids:
            self._select_entry(self._visible_entry_ids[0])
        else:
            self._selected_entry_id = None
            self._set_editor_text("")
            self._entry_info_var.set("No entries match the current filter.")

        modified_count = len(self._modified_payloads)
        self._status_var.set(
            f"Showing {len(self._visible_entry_ids)} / {len(self.archive.entries)} entries"
            + (f" ({modified_count} modified)" if modified_count else "")
        )

    def _reload_entries(self) -> None:
        if not self._commit_current_if_dirty():
            return
        self._populate_entry_list()

    def _select_entry(self, selector: int | str) -> None:
        entry = self.archive.get_entry(selector)
        iid = str(entry.entry_id)
        if not self.entry_tree.exists(iid):
            return
        self.entry_tree.selection_set(iid)
        self.entry_tree.focus(iid)
        self.entry_tree.see(iid)
        self._load_entry(entry.entry_id)

    def _load_entry(self, entry_id: int) -> None:
        entry = self.archive.get_entry(entry_id)
        payload = self._current_payload(entry)
        text = self._payload_to_editor_text(payload)

        self._selected_entry_id = entry_id
        self._set_editor_text(text)
        self._entry_info_var.set(self._format_entry_summary(entry, payload))
        self._status_var.set(f"Selected {entry.name} (id={entry.entry_id})")

    def _format_entry_summary(self, entry: NsgtdEntry, payload: bytes) -> str:
        original_payload = self._decoded_payload(entry)
        stored_payload, written_flag = prepare_nsgtd_replacement(
            entry,
            payload,
            original_stored_payload=self.archive.get_stored_payload(entry),
            strict_layout=False,
        )
        if entry.entry_id in self._modified_payloads:
            source = "modified editor buffer"
        else:
            source = "archive payload"

        preview = payload[:120].decode("cp1252", errors="replace").replace("\r\n", "\n").replace("\r", "\n")
        preview = preview.replace("\n", " ")
        return (
            f"name: {entry.name}\n"
            f"id: {entry.entry_id}    index: {entry.index}\n"
            f"original flag: {entry.encoding_flag}    original stored size: {entry.stored_size}    decoded size: {len(original_payload)}\n"
            f"current source: {source}    current written flag: {written_flag}    current stored bytes: {len(stored_payload)}\n"
            f"preview: {preview}"
        )

    def _decoded_payload(self, entry: NsgtdEntry) -> bytes:
        cached = self._decoded_cache.get(entry.entry_id)
        if cached is not None:
            return cached
        payload = self.archive.get_decoded_payload(entry)
        self._decoded_cache[entry.entry_id] = payload
        return payload

    def _current_payload(self, entry: NsgtdEntry) -> bytes:
        return self._modified_payloads.get(entry.entry_id, self._decoded_payload(entry))

    def _payload_to_editor_text(self, payload: bytes) -> str:
        return payload.decode("cp1252", errors="replace").replace("\r\n", "\n").replace("\r", "\n")

    def _editor_text_to_payload(self) -> bytes:
        text = self.editor_text.get("1.0", "end-1c")
        normalized = text.replace("\r\n", "\n").replace("\r", "\n").replace("\n", "\r\n")
        return normalized.encode("cp1252")

    def _set_editor_text(self, value: str) -> None:
        self._loading_editor = True
        self.editor_text.delete("1.0", "end")
        self.editor_text.insert("1.0", value)
        self.editor_text.edit_modified(False)
        self._current_text_dirty = False
        self._loading_editor = False

    def _is_strict_layout_rejection(self, exc: ArchiveParseError) -> bool:
        text = str(exc)
        return (
            "original NSgtd segment layout" in text
            or "structural NSgtd edits are blocked by the safe repacker" in text
        )

    def _entry_uses_strict_layout(self, entry: NsgtdEntry) -> bool:
        return self._strict_layout_var.get() and entry.entry_id not in self._non_strict_entry_ids

    def _prepare_entry_replacement(
        self,
        entry: NsgtdEntry,
        payload: bytes,
        *,
        action_label: str,
    ) -> tuple[tuple[bytes, int], bool]:
        use_strict_layout = self._entry_uses_strict_layout(entry)
        try:
            replacement = prepare_nsgtd_replacement(
                entry,
                payload,
                original_stored_payload=self.archive.get_stored_payload(entry),
                strict_layout=use_strict_layout,
            )
        except ArchiveParseError as exc:
            if (
                use_strict_layout
                and messagebox is not None
                and self._is_strict_layout_rejection(exc)
                and messagebox.askyesno(
                    "Strict Layout Blocked",
                    (
                        f"{entry.name} cannot be packed in Strict Layout mode:\n{exc}\n\n"
                        f"Retry this {action_label.lower()} with non-strict repacking for this entry?"
                    ),
                )
            ):
                replacement = prepare_nsgtd_replacement(
                    entry,
                    payload,
                    original_stored_payload=self.archive.get_stored_payload(entry),
                    strict_layout=False,
                )
                self._non_strict_entry_ids.add(entry.entry_id)
                return replacement, False
            raise

        if use_strict_layout:
            self._non_strict_entry_ids.discard(entry.entry_id)
        return replacement, use_strict_layout

    def _commit_current_if_dirty(self) -> bool:
        if self._selected_entry_id is None or not self._current_text_dirty:
            return True

        try:
            payload = self._editor_text_to_payload()
        except UnicodeEncodeError as exc:
            if messagebox is not None:
                messagebox.showerror("Encoding Error", f"Current text cannot be encoded as cp1252:\n{exc}")
            return False

        entry = self.archive.get_entry(self._selected_entry_id)
        try:
            _replacement, used_strict_layout = self._prepare_entry_replacement(
                entry,
                payload,
                action_label="Edit",
            )
        except ArchiveParseError as exc:
            if messagebox is not None:
                messagebox.showerror("Edit Rejected", str(exc))
            return False

        if payload == self._decoded_payload(entry):
            self._modified_payloads.pop(self._selected_entry_id, None)
            self._non_strict_entry_ids.discard(entry.entry_id)
        else:
            self._modified_payloads[self._selected_entry_id] = payload

        self.editor_text.edit_modified(False)
        self._current_text_dirty = False
        iid = str(entry.entry_id)
        if self.entry_tree.exists(iid):
            tags = ("modified",) if entry.entry_id in self._modified_payloads else ()
            self.entry_tree.item(iid, values=self._tree_row_values(entry), tags=tags)
        self._entry_info_var.set(self._format_entry_summary(entry, payload))
        if entry.entry_id in self._modified_payloads:
            repack_mode = "strict" if used_strict_layout else "non-strict"
            self._status_var.set(f"Applied edits for {entry.name} ({len(payload)} bytes, {repack_mode} repack)")
        else:
            self._status_var.set(f"{entry.name} matches the original archive again")
        return True

    def _apply_current_entry(self) -> None:
        self._commit_current_if_dirty()

    def _revert_current_entry(self) -> None:
        if self._selected_entry_id is None:
            return
        entry = self.archive.get_entry(self._selected_entry_id)
        if entry.entry_id in self._modified_payloads:
            self._modified_payloads.pop(entry.entry_id, None)
            self._non_strict_entry_ids.discard(entry.entry_id)
            iid = str(entry.entry_id)
            if self.entry_tree.exists(iid):
                self.entry_tree.item(iid, values=self._tree_row_values(entry), tags=())
        self._load_entry(entry.entry_id)
        self._status_var.set(f"Reverted {entry.name} to archive contents")

    def _export_current_entry(self) -> None:
        if self._selected_entry_id is None:
            return
        if not self._commit_current_if_dirty():
            return

        entry = self.archive.get_entry(self._selected_entry_id)
        out_path = filedialog.asksaveasfilename(
            title=f"Export {entry.name}",
            initialfile=entry.name,
            filetypes=[("Data files", "*.dat *.lst"), ("All files", "*.*")],
        )
        if not out_path:
            return

        Path(out_path).write_bytes(self._current_payload(entry))
        self._status_var.set(f"Exported {entry.name} to {out_path}")

    def _import_current_entry(self) -> None:
        if self._selected_entry_id is None:
            return

        in_path = filedialog.askopenfilename(
            title="Import replacement file",
            filetypes=[("Data files", "*.dat *.lst *.txt"), ("All files", "*.*")],
        )
        if not in_path:
            return

        entry = self.archive.get_entry(self._selected_entry_id)
        payload = Path(in_path).read_bytes()
        try:
            _replacement, used_strict_layout = self._prepare_entry_replacement(
                entry,
                payload,
                action_label="Import",
            )
        except ArchiveParseError as exc:
            if messagebox is not None:
                messagebox.showerror("Import Rejected", str(exc))
            return
        if payload == self._decoded_payload(entry):
            self._modified_payloads.pop(entry.entry_id, None)
            self._non_strict_entry_ids.discard(entry.entry_id)
        else:
            self._modified_payloads[entry.entry_id] = payload
        iid = str(entry.entry_id)
        if self.entry_tree.exists(iid):
            tags = ("modified",) if entry.entry_id in self._modified_payloads else ()
            self.entry_tree.item(iid, values=self._tree_row_values(entry), tags=tags)
        self._load_entry(entry.entry_id)
        repack_mode = "strict" if used_strict_layout else "non-strict"
        self._status_var.set(f"Imported replacement for {entry.name} from {in_path} ({repack_mode} repack)")

    def _save_archive(self) -> bool:
        try:
            if not self._commit_current_if_dirty():
                return False

            out_path = filedialog.asksaveasfilename(
                title="Save NSgtdData.NOS",
                defaultextension=".NOS",
                initialfile=self.archive.path.name,
                filetypes=[("NOS archive", "*.NOS"), ("All files", "*.*")],
            )
            if not out_path:
                return False

            replacements = {}
            non_strict_count = 0
            for entry_id, payload in self._modified_payloads.items():
                entry = self.archive.get_entry(entry_id)
                replacements[entry_id], used_strict_layout = self._prepare_entry_replacement(
                    entry,
                    payload,
                    action_label="Save",
                )
                if not used_strict_layout:
                    non_strict_count += 1
            archive_bytes = build_nsgtd_archive(self.archive, replacements)
            backup_path = _write_bytes_with_backup(Path(out_path), archive_bytes)
            status = (
                f"Saved {Path(out_path).name} with {len(self._modified_payloads)} modified entr"
                f"{'y' if len(self._modified_payloads) == 1 else 'ies'}"
            )
            if non_strict_count:
                status += f"; {non_strict_count} used non-strict repack"
            if backup_path is not None:
                status += f" (.bak: {backup_path.name})"
            self._status_var.set(status)
            return True
        except Exception as exc:
            if messagebox is not None:
                messagebox.showerror("Save Error", str(exc))
            return False

    def _on_filter_changed(self, *_args: object) -> None:
        if not self._commit_current_if_dirty():
            return
        self._populate_entry_list()

    def _on_entry_selected(self, _event: object = None) -> None:
        selection = self.entry_tree.selection()
        if not selection:
            return
        entry_id = int(selection[0])
        if entry_id == self._selected_entry_id:
            return
        if not self._commit_current_if_dirty():
            if self._selected_entry_id is not None:
                self._select_entry(self._selected_entry_id)
            return
        self._load_entry(entry_id)

    def _on_editor_modified(self, _event: object = None) -> None:
        if self._loading_editor:
            self.editor_text.edit_modified(False)
            return
        self._current_text_dirty = self.editor_text.edit_modified()
        if self._current_text_dirty and self._selected_entry_id is not None:
            entry = self.archive.get_entry(self._selected_entry_id)
            self._status_var.set(f"Editing {entry.name} - press Ctrl+Enter or Apply Current to store the change")

    def _on_ctrl_s(self, _event: object = None) -> str:
        self._save_archive()
        return "break"

    def _on_ctrl_enter(self, _event: object = None) -> str:
        self._apply_current_entry()
        return "break"

    def _on_close(self) -> None:
        has_changes = self._current_text_dirty or bool(self._modified_payloads)
        if not has_changes or messagebox is None:
            self.root.destroy()
            return

        answer = messagebox.askyesnocancel(
            "Unsaved Changes",
            "Save the modified NSgtd archive before closing?",
        )
        if answer is None:
            return
        if answer:
            if not self._save_archive():
                return
        self.root.destroy()

    def run(self) -> int:
        self.root.mainloop()
        return 0


def _run_browse(archive: NtDataArchive, args: argparse.Namespace) -> int:
    if tk is None or ttk is None:
        print("Error: Tkinter is not available in this Python installation", file=sys.stderr)
        return 1

    try:
        browser = NSeffBrowser(archive, initial_effect_id=args.entry_id, data_dir=args.data_dir)
    except ArchiveParseError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1

    return browser.run()


def _run_browse_gtd(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    if tk is None or ttk is None:
        print("Error: Tkinter is not available in this Python installation", file=sys.stderr)
        return 1

    try:
        browser = NsgtdBrowser(archive, initial_selector=args.selector)
    except ArchiveParseError as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1

    return browser.run()


def _run_export_effect(archive: NtDataArchive, args: argparse.Namespace) -> int:
    record = archive.get_record(args.entry_id)
    effect = decode_nseff_effect(record, export=True)
    json_text = json.dumps(effect, indent=2, default=_json_default)
    args.output.write_text(json_text, encoding="utf-8")
    child_count = len(effect["children"])
    print(f"Exported effect {args.entry_id} ({child_count} children) to {args.output}")
    return 0


def _run_import_effect(archive: NtDataArchive, args: argparse.Namespace) -> int:
    json_text = args.json_file.read_text(encoding="utf-8")
    effect = json.loads(json_text)

    target_id = args.target_id if args.target_id is not None else effect["effect_id"]
    payload = encode_nseff_effect(effect, target_id=target_id)

    type_tag = effect.get("record_header", {}).get("type_tag", 0x20051104)
    archive_bytes = build_nt_data_archive(archive, {target_id: payload}, type_tag=type_tag)
    args.output.write_bytes(archive_bytes)

    child_count = len(effect["children"])
    print(f"Imported effect {target_id} ({child_count} children, {len(payload)} bytes payload)")
    print(f"Archive written to {args.output} ({len(archive_bytes)} bytes, {len(archive.entries) + (0 if target_id in archive._id_to_entry else 1)} entries)")

    if args.verify:
        verify_archive = NtDataArchive.from_path(args.output)
        verify_record = verify_archive.get_record(target_id)
        if verify_record.payload != payload:
            print("VERIFY FAILED: re-read payload does not match encoded payload", file=sys.stderr)
            return 1
        verify_effect = decode_nseff_effect(verify_record, export=True)
        if len(verify_effect["children"]) != child_count:
            print(f"VERIFY FAILED: child count mismatch ({len(verify_effect['children'])} vs {child_count})", file=sys.stderr)
            return 1
        print("Verify OK: round-trip payload matches")

    return 0


def _nsgtd_entry_to_dict(archive: NsgtdArchive, entry: NsgtdEntry, *, include_decoded: bool = False) -> dict[str, Any]:
    record = {
        "index": entry.index,
        "entry_id": entry.entry_id,
        "name": entry.name,
        "encoding_flag": entry.encoding_flag,
        "stored_size": entry.stored_size,
        "payload_offset": entry.payload_offset,
    }
    if include_decoded:
        decoded = archive.get_decoded_payload(entry)
        record["decoded_size"] = len(decoded)
        record["decoded_preview"] = decoded[:128].decode("cp1252", errors="replace")
    return record


def _named_blob_entry_to_dict(
    archive: NamedBlobArchive,
    entry: NamedBlobEntry,
    *,
    include_decoded: bool = False,
    preview_size: int = 128,
) -> dict[str, Any]:
    record = {
        "index": entry.index,
        "name": entry.name,
        "encoding_flag": entry.encoding_flag,
        "stored_size": entry.stored_size,
        "payload_offset": entry.payload_offset,
    }
    if include_decoded:
        stored = archive.get_stored_payload(entry)
        decoded = try_decode_named_blob_payload(entry, stored)
        record["decoded_supported"] = decoded is not None
        if decoded is not None:
            record["decoded_size"] = len(decoded)
            record["decoded_preview"] = decoded[:preview_size].decode("cp1252", errors="replace")
    return record


def _print_gtd_list(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    rows = [_nsgtd_entry_to_dict(archive, entry) for entry in archive.entries[:args.limit]]
    if args.json:
        print(json.dumps({
            "archive": str(archive.path),
            "entry_count": len(archive.entries),
            "trailing_bytes": len(archive.trailing_bytes),
            "entries": rows,
        }, indent=2))
        return 0

    print(f"{archive.path} ({len(archive.entries)} entries, trailing={len(archive.trailing_bytes)} bytes)")
    for row in rows:
        print(
            f"[{row['index']:02d}] id={row['entry_id']:>2} "
            f"flag={row['encoding_flag']} size={row['stored_size']:>8} "
            f"off=0x{row['payload_offset']:X} {row['name']}"
        )
    if args.limit < len(archive.entries):
        print(f"... truncated to first {args.limit} entries")
    return 0


def _print_named_list(archive: NamedBlobArchive, args: argparse.Namespace) -> int:
    rows = [_named_blob_entry_to_dict(archive, entry) for entry in archive.entries[:args.limit]]
    if args.json:
        print(json.dumps({
            "archive": str(archive.path),
            "format_version": archive.format_version,
            "entry_count": len(archive.entries),
            "trailing_bytes": len(archive.trailing_bytes),
            "entries": rows,
        }, indent=2))
        return 0

    print(
        f"{archive.path} ({len(archive.entries)} entries, version={archive.format_version}, "
        f"trailing={len(archive.trailing_bytes)} bytes)"
    )
    for row in rows:
        print(
            f"[{row['index']:02d}] flag={row['encoding_flag']} size={row['stored_size']:>8} "
            f"off=0x{row['payload_offset']:X} {row['name']}"
        )
    if args.limit < len(archive.entries):
        print(f"... truncated to first {args.limit} entries")
    return 0


def _print_show_gtd(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    stored = archive.get_stored_payload(entry)
    decoded = archive.get_decoded_payload(entry)
    payload = stored if args.stored else decoded

    record = _nsgtd_entry_to_dict(archive, entry, include_decoded=True)
    record["stored_preview_hex"] = _hex_preview(stored, args.preview)
    record["selected_preview_hex"] = _hex_preview(payload, args.preview)
    if not args.stored:
        record["selected_preview_text"] = payload[:args.preview].decode("cp1252", errors="replace")

    if args.json:
        print(json.dumps(record, indent=2))
        return 0

    print(f"{archive.path.name}: {entry.name} (id={entry.entry_id}, index={entry.index})")
    print(f"flag={entry.encoding_flag} stored_size={entry.stored_size} decoded_size={len(decoded)}")
    print(f"stored preview:  {record['stored_preview_hex']}")
    if args.stored:
        print(f"stored text:     {stored[:args.preview].decode('cp1252', errors='replace')}")
    else:
        print(f"decoded preview: {record['selected_preview_hex']}")
        print(payload[:args.preview].decode("cp1252", errors="replace"))
    return 0


def _print_show_named(archive: NamedBlobArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    stored = archive.get_stored_payload(entry)
    decoded = try_decode_named_blob_payload(entry, stored)
    payload = stored if args.stored or decoded is None else decoded

    record = _named_blob_entry_to_dict(archive, entry, include_decoded=True, preview_size=args.preview)
    record["stored_preview_hex"] = _hex_preview(stored, args.preview)
    record["selected_preview_hex"] = _hex_preview(payload, args.preview)
    record["selected_mode"] = "stored" if args.stored or decoded is None else "decoded"
    if decoded is None:
        record["decode_error"] = "unsupported encoded payload"
    else:
        record["decoded_preview_text"] = decoded[:args.preview].decode("cp1252", errors="replace")

    if args.json:
        print(json.dumps(record, indent=2))
        return 0

    print(f"{archive.path.name}: {entry.name} (index={entry.index})")
    print(
        f"flag={entry.encoding_flag} stored_size={entry.stored_size} "
        f"decoded_size={'unsupported' if decoded is None else len(decoded)}"
    )
    print(f"stored preview:  {record['stored_preview_hex']}")
    if decoded is None:
        print("decoded preview: unsupported for this payload; use --stored for raw extraction/replacement")
    elif args.stored:
        print(f"stored text:     {stored[:args.preview].decode('cp1252', errors='replace')}")
    else:
        print(f"decoded preview: {record['selected_preview_hex']}")
        print(decoded[:args.preview].decode("cp1252", errors="replace"))
    return 0


def _run_export_gtd(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    payload = archive.get_stored_payload(entry) if args.stored else archive.get_decoded_payload(entry)
    args.output.write_bytes(payload)
    print(
        f"Exported {entry.name} (id={entry.entry_id}, flag={entry.encoding_flag}, "
        f"{'stored' if args.stored else 'decoded'} {len(payload)} bytes) to {args.output}"
    )
    return 0


def _run_export_named(archive: NamedBlobArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    stored = archive.get_stored_payload(entry)
    decoded = try_decode_named_blob_payload(entry, stored)
    if not args.stored and decoded is None:
        raise ArchiveParseError(
            f"{entry.name} uses an unsupported encoded payload; use --stored to export raw bytes"
        )

    payload = stored if args.stored else decoded
    assert payload is not None
    args.output.write_bytes(payload)
    print(
        f"Exported {entry.name} (index={entry.index}, flag={entry.encoding_flag}, "
        f"{'stored' if args.stored else 'decoded'} {len(payload)} bytes) to {args.output}"
    )
    return 0


def _run_replace_gtd(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    input_bytes = args.input.read_bytes()
    stored_payload, encoding_flag = prepare_nsgtd_replacement(
        entry,
        input_bytes,
        input_is_stored=args.stored,
        encoding_flag_override=args.encoding_flag,
        original_stored_payload=archive.get_stored_payload(entry),
        strict_layout=not args.no_strict_layout,
    )
    archive_bytes = build_nsgtd_archive(archive, {entry.entry_id: (stored_payload, encoding_flag)})
    backup_path = _write_bytes_with_backup(args.output, archive_bytes)

    print(
        f"Replaced {entry.name} (id={entry.entry_id}) in {archive.path.name}: "
        f"new flag={encoding_flag}, stored_size={len(stored_payload)}"
    )
    print(f"Archive written to {args.output} ({len(archive_bytes)} bytes)")
    if backup_path is not None:
        print(f"Backup written to {backup_path}")

    if args.verify:
        verify_archive = NsgtdArchive.from_path(args.output)
        verify_entry = verify_archive.get_entry(entry.entry_id)
        verify_payload = (
            verify_archive.get_stored_payload(verify_entry)
            if args.stored
            else verify_archive.get_decoded_payload(verify_entry)
        )
        expected_payload = stored_payload if args.stored else input_bytes
        if verify_payload != expected_payload:
            print("VERIFY FAILED: re-read payload does not match replacement bytes", file=sys.stderr)
            return 1
        print("Verify OK: replacement round-trip matches")

    return 0


def _load_replacement_batch(spec_path: Path) -> list[dict[str, Any]]:
    data = json.loads(spec_path.read_text(encoding="utf-8-sig"))
    if isinstance(data, dict):
        data = data.get("entries", [])
    if not isinstance(data, list):
        raise ArchiveParseError("batch replacement spec must be a JSON array or an object with an entries array")

    entries: list[dict[str, Any]] = []
    for index, item in enumerate(data):
        if not isinstance(item, dict):
            raise ArchiveParseError(f"batch entry #{index + 1} must be an object")
        selector = item.get("selector")
        input_path = item.get("input")
        if selector is None:
            raise ArchiveParseError(f"batch entry #{index + 1} is missing selector")
        if input_path is None:
            raise ArchiveParseError(f"batch entry #{index + 1} is missing input")

        input_path = Path(str(input_path))
        if not input_path.is_absolute():
            input_path = spec_path.parent / input_path
        entries.append(
            {
                "selector": str(selector),
                "input": input_path,
                "stored": bool(item.get("stored", False)),
                "encoding_flag": item.get("encoding_flag"),
            }
        )
    return entries


def _batch_encoding_flag(item: dict[str, Any], default: Optional[int]) -> Optional[int]:
    value = item.get("encoding_flag")
    if value is None:
        return default
    return int(value)


def _run_replace_gtd_batch(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    replacements: dict[int, tuple[bytes, int]] = {}
    verify_entries: list[tuple[NsgtdEntry, bytes, bytes, bool]] = []
    batch_entries = _load_replacement_batch(args.entries_json)
    for item in batch_entries:
        entry = archive.get_entry(item["selector"])
        input_bytes = item["input"].read_bytes()
        stored = args.stored or item["stored"]
        stored_payload, encoding_flag = prepare_nsgtd_replacement(
            entry,
            input_bytes,
            input_is_stored=stored,
            encoding_flag_override=_batch_encoding_flag(item, args.encoding_flag),
            original_stored_payload=archive.get_stored_payload(entry),
            strict_layout=not args.no_strict_layout,
        )
        replacements[entry.entry_id] = (stored_payload, encoding_flag)
        verify_entries.append((entry, input_bytes, stored_payload, stored))

    archive_bytes = build_nsgtd_archive(archive, replacements)
    backup_path = _write_bytes_with_backup(args.output, archive_bytes)

    print(
        f"Replaced {len(replacements)} entr{'y' if len(replacements) == 1 else 'ies'} "
        f"in {archive.path.name} in one pass"
    )
    print(f"Archive written to {args.output} ({len(archive_bytes)} bytes)")
    if backup_path is not None:
        print(f"Backup written to {backup_path}")

    if args.verify:
        verify_archive = NsgtdArchive.from_path(args.output)
        for entry, input_bytes, stored_payload, stored in verify_entries:
            verify_entry = verify_archive.get_entry(entry.entry_id)
            verify_payload = (
                verify_archive.get_stored_payload(verify_entry)
                if stored
                else verify_archive.get_decoded_payload(verify_entry)
            )
            expected_payload = stored_payload if stored else input_bytes
            if verify_payload != expected_payload:
                print(
                    f"VERIFY FAILED: {entry.name} re-read payload does not match replacement bytes",
                    file=sys.stderr,
                )
                return 1
        print("Verify OK: all replacement round-trips match")

    return 0


def _run_replace_named(archive: NamedBlobArchive, args: argparse.Namespace) -> int:
    entry = archive.get_entry(args.selector)
    input_bytes = args.input.read_bytes()
    stored_payload, encoding_flag = prepare_named_blob_replacement(
        entry,
        input_bytes,
        input_is_stored=args.stored,
        encoding_flag_override=args.encoding_flag,
        original_stored_payload=archive.get_stored_payload(entry),
        strict_layout=not args.no_strict_layout,
    )
    archive_bytes = build_named_blob_archive(archive, {entry.index: (stored_payload, encoding_flag)})
    backup_path = _write_bytes_with_backup(args.output, archive_bytes)

    print(
        f"Replaced {entry.name} (index={entry.index}) in {archive.path.name}: "
        f"new flag={encoding_flag}, stored_size={len(stored_payload)}"
    )
    print(f"Archive written to {args.output} ({len(archive_bytes)} bytes)")
    if backup_path is not None:
        print(f"Backup written to {backup_path}")

    if args.verify:
        verify_archive = NamedBlobArchive.from_path(args.output)
        verify_entry = verify_archive.get_entry(entry.index)
        verify_stored = verify_archive.get_stored_payload(verify_entry)
        if args.stored:
            verify_payload = verify_stored
            expected_payload = stored_payload
        else:
            verify_payload = try_decode_named_blob_payload(verify_entry, verify_stored)
            expected_payload = input_bytes
            if verify_payload is None:
                print("VERIFY FAILED: re-read payload is still not decodable", file=sys.stderr)
                return 1
        if verify_payload != expected_payload:
            print("VERIFY FAILED: re-read payload does not match replacement bytes", file=sys.stderr)
            return 1
        print("Verify OK: replacement round-trip matches")

    return 0


def _run_replace_named_batch(archive: NamedBlobArchive, args: argparse.Namespace) -> int:
    replacements: dict[int, tuple[bytes, int]] = {}
    verify_entries: list[tuple[NamedBlobEntry, bytes, bytes, bool]] = []
    batch_entries = _load_replacement_batch(args.entries_json)
    for item in batch_entries:
        entry = archive.get_entry(item["selector"])
        input_bytes = item["input"].read_bytes()
        stored = args.stored or item["stored"]
        stored_payload, encoding_flag = prepare_named_blob_replacement(
            entry,
            input_bytes,
            input_is_stored=stored,
            encoding_flag_override=_batch_encoding_flag(item, args.encoding_flag),
            original_stored_payload=archive.get_stored_payload(entry),
            strict_layout=not args.no_strict_layout,
        )
        replacements[entry.index] = (stored_payload, encoding_flag)
        verify_entries.append((entry, input_bytes, stored_payload, stored))

    archive_bytes = build_named_blob_archive(archive, replacements)
    backup_path = _write_bytes_with_backup(args.output, archive_bytes)

    print(
        f"Replaced {len(replacements)} entr{'y' if len(replacements) == 1 else 'ies'} "
        f"in {archive.path.name} in one pass"
    )
    print(f"Archive written to {args.output} ({len(archive_bytes)} bytes)")
    if backup_path is not None:
        print(f"Backup written to {backup_path}")

    if args.verify:
        verify_archive = NamedBlobArchive.from_path(args.output)
        for entry, input_bytes, stored_payload, stored in verify_entries:
            verify_entry = verify_archive.get_entry(entry.index)
            verify_stored = verify_archive.get_stored_payload(verify_entry)
            if stored:
                verify_payload = verify_stored
                expected_payload = stored_payload
            else:
                verify_payload = try_decode_named_blob_payload(verify_entry, verify_stored)
                expected_payload = input_bytes
                if verify_payload is None:
                    print(
                        f"VERIFY FAILED: {entry.name} re-read payload is still not decodable",
                        file=sys.stderr,
                    )
                    return 1
            if verify_payload != expected_payload:
                print(
                    f"VERIFY FAILED: {entry.name} re-read payload does not match replacement bytes",
                    file=sys.stderr,
                )
                return 1
        print("Verify OK: all replacement round-trips match")

    return 0


def _run_verify_gtd(archive: NsgtdArchive, args: argparse.Namespace) -> int:
    results: list[dict[str, Any]] = []
    failures = 0
    for entry in archive.entries:
        if args.only_dat and not (entry.name.lower().endswith(".dat") or entry.name.lower().endswith(".lst")):
            continue

        stored = archive.get_stored_payload(entry)
        decoded = archive.get_decoded_payload(entry)
        if entry.encoding_flag == 0:
            reencoded = decoded
            redecoded = reencoded
        else:
            reencoded = encode_nsgtd_payload(decoded, original_stored_payload=stored)
            redecoded = decode_nsgtd_payload(reencoded)

        row = {
            "entry_id": entry.entry_id,
            "name": entry.name,
            "encoding_flag": entry.encoding_flag,
            "stored_size": len(stored),
            "reencoded_size": len(reencoded),
            "stored_equal": stored == reencoded,
            "decoded_equal": decoded == redecoded,
        }
        results.append(row)
        if not row["stored_equal"] or not row["decoded_equal"]:
            failures += 1

    if args.json:
        print(json.dumps({
            "archive": str(archive.path),
            "checked_entries": len(results),
            "failures": failures,
            "results": results if args.show_all else [row for row in results if not row["stored_equal"] or not row["decoded_equal"]],
        }, indent=2))
        return 0 if failures == 0 else 1

    print(f"{archive.path} verify-gtd: checked {len(results)} entries, failures={failures}")
    for row in results:
        if not args.show_all and row["stored_equal"] and row["decoded_equal"]:
            continue
        status = "OK" if row["stored_equal"] and row["decoded_equal"] else "FAIL"
        print(
            f"[{status}] id={row['entry_id']:>2} {row['name']:<16} "
            f"flag={row['encoding_flag']} stored={row['stored_size']} reenc={row['reencoded_size']} "
            f"stored_equal={row['stored_equal']} decoded_equal={row['decoded_equal']}"
        )

    return 0 if failures == 0 else 1


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Inspect NSeffData.NOS, NSgtdData.NOS, and related archives using layouts reversed from NostaleClientX.exe.",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    list_parser = subparsers.add_parser("list", help="List archive entries")
    list_parser.add_argument("archive", type=Path, help="Path to an NT Data archive, for example NSeffData.NOS")
    list_parser.add_argument("--start-id", type=int, default=None, help="Only list entries with id >= this value")
    list_parser.add_argument("--end-id", type=int, default=None, help="Only list entries with id <= this value")
    list_parser.add_argument("--limit", type=int, default=50, help="Maximum number of rows to print")
    list_parser.add_argument("--with-headers", action="store_true", help="Load each record header while listing")
    list_parser.add_argument("--nseff", action="store_true", help="Decode each row as an NSeff effect and print child counts")
    list_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    record_parser = subparsers.add_parser("show-record", help="Show one generic NT Data record")
    record_parser.add_argument("archive", type=Path, help="Path to an NT Data archive")
    record_parser.add_argument("entry_id", type=int, help="Entry id to inspect")
    record_parser.add_argument("--preview", type=int, default=64, help="Hex preview size for the decoded payload")
    record_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    bank_parser = subparsers.add_parser("show-bank", help="Decode one NSmp/NSpp-style bank record")
    bank_parser.add_argument("archive", type=Path, help="Path to NSmpDataXX.NOS or NSppDataXX.NOS")
    bank_parser.add_argument("entry_id", type=int, help="Bank entry id to inspect")
    bank_parser.add_argument("--label", default=None, help="Override the bank label shown in output")
    bank_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    effect_parser = subparsers.add_parser("show-effect", help="Decode one NSeff effect entry")
    effect_parser.add_argument("archive", type=Path, help="Path to NSeffData.NOS")
    effect_parser.add_argument("entry_id", type=int, help="Effect id to inspect")
    effect_parser.add_argument("--verbose", action="store_true", help="Print more child fields in text mode")
    effect_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    browse_parser = subparsers.add_parser("browse", help="Open a Tkinter browser for NSeffData.NOS")
    browse_parser.add_argument("archive", type=Path, help="Path to NSeffData.NOS")
    browse_parser.add_argument("entry_id", type=int, nargs="?", default=None, help="Optional effect id to select on startup")
    browse_parser.add_argument(
        "--data-dir",
        type=Path,
        default=None,
        help="Directory containing NSmpData*.NOS and NSppData*.NOS. Defaults to the NSeff archive directory.",
    )

    export_parser = subparsers.add_parser("export-effect", help="Export one NSeff effect to a JSON file for editing")
    export_parser.add_argument("archive", type=Path, help="Path to NSeffData.NOS")
    export_parser.add_argument("entry_id", type=int, help="Effect id to export")
    export_parser.add_argument("-o", "--output", type=Path, required=True, help="Output JSON file path")

    import_parser = subparsers.add_parser("import-effect", help="Import a JSON effect file into an NT Data archive")
    import_parser.add_argument("archive", type=Path, help="Path to NSeffData.NOS (source archive)")
    import_parser.add_argument("json_file", type=Path, help="Path to the JSON effect file")
    import_parser.add_argument("--target-id", type=int, default=None, help="Override the effect id (for creating new entries)")
    import_parser.add_argument("-o", "--output", type=Path, required=True, help="Output archive path")
    import_parser.add_argument("--verify", action="store_true", help="Decode the produced payload and verify round-trip")

    gtd_list_parser = subparsers.add_parser("list-gtd", help="List NSgtdData.NOS entries")
    gtd_list_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_list_parser.add_argument("--limit", type=int, default=100, help="Maximum number of rows to print")
    gtd_list_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    gtd_verify_parser = subparsers.add_parser("verify-gtd", help="Verify that NSgtdData.NOS entries re-encode exactly")
    gtd_verify_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_verify_parser.add_argument("--only-dat", action="store_true", help="Only verify .dat/.lst entries")
    gtd_verify_parser.add_argument("--show-all", action="store_true", help="Print successful rows too")
    gtd_verify_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    gtd_browse_parser = subparsers.add_parser("browse-gtd", help="Open a Tkinter editor for NSgtdData.NOS")
    gtd_browse_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_browse_parser.add_argument("selector", nargs="?", default=None, help="Optional entry id or name to select on startup")

    gtd_show_parser = subparsers.add_parser("show-gtd", help="Inspect one NSgtdData.NOS entry")
    gtd_show_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_show_parser.add_argument("selector", help="Entry id or entry name, for example 5 or Item.dat")
    gtd_show_parser.add_argument("--stored", action="store_true", help="Preview the stored on-disk payload instead of the decoded payload")
    gtd_show_parser.add_argument("--preview", type=int, default=128, help="Preview size in bytes")
    gtd_show_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    gtd_export_parser = subparsers.add_parser("export-gtd", help="Export one NSgtdData.NOS entry")
    gtd_export_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_export_parser.add_argument("selector", help="Entry id or entry name, for example 5 or Item.dat")
    gtd_export_parser.add_argument("-o", "--output", type=Path, required=True, help="Output file path")
    gtd_export_parser.add_argument("--stored", action="store_true", help="Export the stored encoded/raw bytes instead of the decoded payload")

    gtd_replace_parser = subparsers.add_parser("replace-gtd", help="Replace one NSgtdData.NOS entry and save a new archive")
    gtd_replace_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_replace_parser.add_argument("selector", help="Entry id or entry name, for example 5 or Item.dat")
    gtd_replace_parser.add_argument("input", type=Path, help="Replacement file path")
    gtd_replace_parser.add_argument("-o", "--output", type=Path, required=True, help="Output NSgtdData.NOS path")
    gtd_replace_parser.add_argument("--stored", action="store_true", help="Treat the replacement file as already-stored bytes")
    gtd_replace_parser.add_argument("--encoding-flag", type=int, default=None, help="Override the written encoding flag")
    gtd_replace_parser.add_argument("--no-strict-layout", action="store_true", help="Allow changed lines to be generically re-encoded instead of preserving their original segment layout")
    gtd_replace_parser.add_argument("--verify", action="store_true", help="Re-read the produced archive and verify the replacement payload")

    gtd_replace_batch_parser = subparsers.add_parser("replace-gtd-batch", help="Replace multiple NSgtdData.NOS entries and save a new archive once")
    gtd_replace_batch_parser.add_argument("archive", type=Path, help="Path to NSgtdData.NOS")
    gtd_replace_batch_parser.add_argument("entries_json", type=Path, help="JSON array/object describing selector/input replacement entries")
    gtd_replace_batch_parser.add_argument("-o", "--output", type=Path, required=True, help="Output NSgtdData.NOS path")
    gtd_replace_batch_parser.add_argument("--stored", action="store_true", help="Treat every replacement file as already-stored bytes")
    gtd_replace_batch_parser.add_argument("--encoding-flag", type=int, default=None, help="Default written encoding flag override")
    gtd_replace_batch_parser.add_argument("--no-strict-layout", action="store_true", help="Allow changed lines to be generically re-encoded instead of preserving their original segment layout")
    gtd_replace_batch_parser.add_argument("--verify", action="store_true", help="Re-read the produced archive and verify all replacement payloads")

    named_list_parser = subparsers.add_parser("list-named", help="List NScliData.NOS or NSlangData*.NOS entries")
    named_list_parser.add_argument("archive", type=Path, help="Path to NScliData.NOS or NSlangData*.NOS")
    named_list_parser.add_argument("--limit", type=int, default=100, help="Maximum number of rows to print")
    named_list_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    named_show_parser = subparsers.add_parser("show-named", help="Inspect one NScliData/NSlangData entry")
    named_show_parser.add_argument("archive", type=Path, help="Path to NScliData.NOS or NSlangData*.NOS")
    named_show_parser.add_argument("selector", help="Entry index or entry name, for example 0 or conststring.dat")
    named_show_parser.add_argument("--stored", action="store_true", help="Preview the stored on-disk payload instead of a decoded payload")
    named_show_parser.add_argument("--preview", type=int, default=128, help="Preview size in bytes")
    named_show_parser.add_argument("--json", action="store_true", help="Emit JSON instead of text")

    named_export_parser = subparsers.add_parser("export-named", help="Export one NScliData/NSlangData entry")
    named_export_parser.add_argument("archive", type=Path, help="Path to NScliData.NOS or NSlangData*.NOS")
    named_export_parser.add_argument("selector", help="Entry index or entry name, for example 0 or _code_uk_item.txt")
    named_export_parser.add_argument("-o", "--output", type=Path, required=True, help="Output file path")
    named_export_parser.add_argument("--stored", action="store_true", help="Export the stored encoded/raw bytes instead of the decoded payload")

    named_replace_parser = subparsers.add_parser("replace-named", help="Replace one NScliData/NSlangData entry and save a new archive")
    named_replace_parser.add_argument("archive", type=Path, help="Path to NScliData.NOS or NSlangData*.NOS")
    named_replace_parser.add_argument("selector", help="Entry index or entry name")
    named_replace_parser.add_argument("input", type=Path, help="Replacement file path")
    named_replace_parser.add_argument("-o", "--output", type=Path, required=True, help="Output archive path")
    named_replace_parser.add_argument("--stored", action="store_true", help="Treat the replacement file as already-stored bytes")
    named_replace_parser.add_argument("--encoding-flag", type=int, default=None, help="Override the written encoding flag")
    named_replace_parser.add_argument("--no-strict-layout", action="store_true", help="Allow changed lines to be generically re-encoded instead of preserving their original segment layout")
    named_replace_parser.add_argument("--verify", action="store_true", help="Re-read the produced archive and verify the replacement payload")

    named_replace_batch_parser = subparsers.add_parser("replace-named-batch", help="Replace multiple NScliData/NSlangData entries and save a new archive once")
    named_replace_batch_parser.add_argument("archive", type=Path, help="Path to NScliData.NOS or NSlangData*.NOS")
    named_replace_batch_parser.add_argument("entries_json", type=Path, help="JSON array/object describing selector/input replacement entries")
    named_replace_batch_parser.add_argument("-o", "--output", type=Path, required=True, help="Output archive path")
    named_replace_batch_parser.add_argument("--stored", action="store_true", help="Treat every replacement file as already-stored bytes")
    named_replace_batch_parser.add_argument("--encoding-flag", type=int, default=None, help="Default written encoding flag override")
    named_replace_batch_parser.add_argument("--no-strict-layout", action="store_true", help="Allow changed lines to be generically re-encoded instead of preserving their original segment layout")
    named_replace_batch_parser.add_argument("--verify", action="store_true", help="Re-read the produced archive and verify all replacement payloads")

    return parser


def main(argv: Optional[list[str]] = None) -> int:
    parser = _build_parser()
    args = parser.parse_args(argv)

    try:
        if args.command == "list-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _print_gtd_list(archive, args)
        if args.command == "verify-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _run_verify_gtd(archive, args)
        if args.command == "browse-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _run_browse_gtd(archive, args)
        if args.command == "show-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _print_show_gtd(archive, args)
        if args.command == "export-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _run_export_gtd(archive, args)
        if args.command == "replace-gtd":
            archive = NsgtdArchive.from_path(args.archive)
            return _run_replace_gtd(archive, args)
        if args.command == "replace-gtd-batch":
            archive = NsgtdArchive.from_path(args.archive)
            return _run_replace_gtd_batch(archive, args)
        if args.command == "list-named":
            archive = NamedBlobArchive.from_path(args.archive)
            return _print_named_list(archive, args)
        if args.command == "show-named":
            archive = NamedBlobArchive.from_path(args.archive)
            return _print_show_named(archive, args)
        if args.command == "export-named":
            archive = NamedBlobArchive.from_path(args.archive)
            return _run_export_named(archive, args)
        if args.command == "replace-named":
            archive = NamedBlobArchive.from_path(args.archive)
            return _run_replace_named(archive, args)
        if args.command == "replace-named-batch":
            archive = NamedBlobArchive.from_path(args.archive)
            return _run_replace_named_batch(archive, args)

        archive = NtDataArchive.from_path(args.archive)
        if args.command == "list":
            return _print_list(archive, args)
        if args.command == "show-record":
            return _print_show_record(archive, args.entry_id, args)
        if args.command == "show-bank":
            return _print_show_bank(archive, args.entry_id, args)
        if args.command == "show-effect":
            return _print_show_effect(archive, args.entry_id, args)
        if args.command == "browse":
            return _run_browse(archive, args)
        if args.command == "export-effect":
            return _run_export_effect(archive, args)
        if args.command == "import-effect":
            return _run_import_effect(archive, args)
    except (ArchiveParseError, FileNotFoundError, KeyError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1

    parser.error(f"Unhandled command: {args.command}")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
