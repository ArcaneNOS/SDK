#!/usr/bin/env python3
from __future__ import annotations

import argparse
import math
import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except ImportError:  # pragma: no cover
    tk = None
    ttk = None
    filedialog = None
    messagebox = None

try:
    from PIL import Image, ImageOps, ImageTk
except ImportError as exc:  # pragma: no cover
    raise SystemExit(f"Pillow is required for this tool: {exc}") from exc

try:
    from nseff_inspector import ArchiveParseError, NT_DATA_ENTRY_SIZE, NT_DATA_HEADER_SIZE, NtDataArchive, _write_bytes_with_backup
except ImportError:  # pragma: no cover
    from scripts.nseff_inspector import ArchiveParseError, NT_DATA_ENTRY_SIZE, NT_DATA_HEADER_SIZE, NtDataArchive, _write_bytes_with_backup


EMOTE_HOTKEYS = (
    "Alt+Q",
    "Alt+W",
    "Alt+E",
    "Alt+R",
    "Alt+T",
    "Alt+Y",
    "Alt+U",
    "Alt+I",
    "Alt+O",
    "Alt+P",
    "Alt+A",
    "Alt+S",
    "Alt+D",
    "Alt+F",
    "Alt+G",
    "Alt+H",
    "Alt+J",
    "Alt+K",
    "Alt+L",
    "Alt+Z",
    "Alt+X",
    "Alt+C",
    "Alt+V",
    "Alt+B",
    "Alt+N",
    "Alt+M",
    "Alt+,",
    "Alt+-",
)

DEFAULT_DATA_DIR = Path(r"C:\Nostale\NostaleData")
DEFAULT_ARCHIVES = (
    DEFAULT_DATA_DIR / "NStpeData00.NOS",
    DEFAULT_DATA_DIR / "NStpeData01.NOS",
    DEFAULT_DATA_DIR / "NStpeData02.NOS",
    DEFAULT_DATA_DIR / "NStpeData03.NOS",
    DEFAULT_DATA_DIR / "NStpeData04.NOS",
    DEFAULT_DATA_DIR / "NStpeData05.NOS",
    DEFAULT_DATA_DIR / "NStpeData06.NOS",
    DEFAULT_DATA_DIR / "NStpeData07.NOS",
    DEFAULT_DATA_DIR / "NSipData.NOS",
)

NSIP_DEFAULT_TYPE_TAG = 0x20030822
NSTPU_DEFAULT_TYPE_TAG = 0x20050130

FORMAT_NAMES = {
    0: "ARGB4444",
    1: "ARGB1555",
    2: "BGRA8888",
    3: "Grayscale_1",
    4: "Grayscale_2",
}

EMOTE_ID_RANGES = (
    (0x4F100000, 0x4F11FFFF),
    (0x4F150000, 0x4F15FFFF),
)


def is_emote_texture_id(entry_id: int) -> bool:
    return any(start <= entry_id <= end for start, end in EMOTE_ID_RANGES)


def describe_emote_family(entry_id: int) -> str:
    if 0x4F100000 <= entry_id <= 0x4F11FFFF:
        return "TDefaultEmoticonFx"
    if 0x4F150000 <= entry_id <= 0x4F15FFFF:
        return "TDefaultFourEmoticonFx"
    return "Unknown"


@dataclass(frozen=True)
class NsipSettings:
    header_flag: int = 1
    center_x: int = 0
    center_y: int = 0
    trailer_value: int = 0x0D


@dataclass(frozen=True)
class NstpuSettings:
    pixel_format: int = 2
    smooth_scaling: bool = False
    unknown_flag: bool = False
    mip_count: int = 0


@dataclass(frozen=True)
class RecordMeta:
    entry_id: int
    kind: str
    type_tag: int
    compression_flag: int
    width: int
    height: int
    nsip: Optional[NsipSettings] = None
    nstpu: Optional[NstpuSettings] = None

    def describe(self) -> str:
        lines = [
            f"ID: {self.entry_id} ({self.entry_id:#010x})",
            f"Kind: {self.kind}",
            f"Size: {self.width}x{self.height}",
            f"Type tag: 0x{self.type_tag:08X}",
            f"Compressed: {bool(self.compression_flag)}",
        ]
        if self.nsip is not None:
            lines.extend(
                (
                    f"Header flag: {self.nsip.header_flag}",
                    f"Center: ({self.nsip.center_x}, {self.nsip.center_y})",
                    f"Trailer value: 0x{self.nsip.trailer_value:08X}",
                )
            )
        if self.nstpu is not None:
            lines.extend(
                (
                    f"Format: {FORMAT_NAMES.get(self.nstpu.pixel_format, str(self.nstpu.pixel_format))}",
                    f"Smooth scaling: {self.nstpu.smooth_scaling}",
                    f"Unknown flag: {self.nstpu.unknown_flag}",
                    f"Mip levels: {self.nstpu.mip_count}",
                )
            )
        return "\n".join(lines)


@dataclass
class LoadedImageRecord:
    meta: RecordMeta
    payload: bytes
    image: Image.Image


@dataclass
class PendingRecord:
    meta: RecordMeta
    payload: bytes
    image: Image.Image


def _u16(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<H", blob, offset)[0]


def _bytes_per_pixel(pixel_format: int) -> int:
    if pixel_format in (0, 1):
        return 2
    if pixel_format == 2:
        return 4
    if pixel_format in (3, 4):
        return 1
    raise ArchiveParseError(f"Unsupported texture pixel format {pixel_format}")


def _decode_gbar4444(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height * 2
    if len(raw_pixels) < expected:
        raise ArchiveParseError(f"ARGB4444 payload too short: have {len(raw_pixels)}, need {expected}")
    out = bytearray(width * height * 4)
    src = memoryview(raw_pixels)
    dst_index = 0
    for index in range(0, expected, 2):
        gb = src[index]
        ar = src[index + 1]
        out[dst_index + 0] = (ar & 0x0F) * 0x11
        out[dst_index + 1] = (gb >> 4) * 0x11
        out[dst_index + 2] = (gb & 0x0F) * 0x11
        out[dst_index + 3] = (ar >> 4) * 0x11
        dst_index += 4
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _encode_gbar4444(image: Image.Image) -> bytes:
    rgba = image.convert("RGBA").tobytes()
    out = bytearray((len(rgba) // 4) * 2)
    dst_index = 0
    for index in range(0, len(rgba), 4):
        red = rgba[index + 0] // 0x11
        green = rgba[index + 1] // 0x11
        blue = rgba[index + 2] // 0x11
        alpha = rgba[index + 3] // 0x11
        out[dst_index + 0] = ((green & 0x0F) << 4) | (blue & 0x0F)
        out[dst_index + 1] = ((alpha & 0x0F) << 4) | (red & 0x0F)
        dst_index += 2
    return bytes(out)


def _decode_argb1555(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height * 2
    if len(raw_pixels) < expected:
        raise ArchiveParseError(f"ARGB1555 payload too short: have {len(raw_pixels)}, need {expected}")
    out = bytearray(width * height * 4)
    values = struct.unpack(f"<{width * height}H", raw_pixels[:expected])
    dst_index = 0
    for value in values:
        out[dst_index + 0] = ((value >> 10) & 0x1F) * 255 // 31
        out[dst_index + 1] = ((value >> 5) & 0x1F) * 255 // 31
        out[dst_index + 2] = (value & 0x1F) * 255 // 31
        out[dst_index + 3] = 255 if (value & 0x8000) else 0
        dst_index += 4
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _encode_argb1555(image: Image.Image) -> bytes:
    rgba = image.convert("RGBA").tobytes()
    out = bytearray((len(rgba) // 4) * 2)
    dst_index = 0
    for index in range(0, len(rgba), 4):
        red = rgba[index + 0] // 8
        green = rgba[index + 1] // 8
        blue = rgba[index + 2] // 8
        alpha = 1 if rgba[index + 3] >= 0x80 else 0
        value = (alpha << 15) | ((red & 0x1F) << 10) | ((green & 0x1F) << 5) | (blue & 0x1F)
        struct.pack_into("<H", out, dst_index, value)
        dst_index += 2
    return bytes(out)


def _decode_bgra8888(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height * 4
    if len(raw_pixels) < expected:
        raise ArchiveParseError(f"BGRA8888 payload too short: have {len(raw_pixels)}, need {expected}")
    return Image.frombytes("RGBA", (width, height), raw_pixels[:expected], "raw", "BGRA")


def _encode_bgra8888(image: Image.Image) -> bytes:
    return image.convert("RGBA").tobytes("raw", "BGRA")


def _decode_grayscale(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height
    if len(raw_pixels) < expected:
        raise ArchiveParseError(f"Grayscale payload too short: have {len(raw_pixels)}, need {expected}")
    out = bytearray(width * height * 4)
    src = raw_pixels[:expected]
    dst_index = 0
    for value in src:
        out[dst_index + 0] = value
        out[dst_index + 1] = value
        out[dst_index + 2] = value
        out[dst_index + 3] = value
        dst_index += 4
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _encode_grayscale(image: Image.Image) -> bytes:
    rgba = image.convert("RGBA").tobytes()
    out = bytearray(len(rgba) // 4)
    dst_index = 0
    for index in range(0, len(rgba), 4):
        out[dst_index] = rgba[index + 1]
        dst_index += 1
    return bytes(out)


def decode_pixels(raw_pixels: bytes, width: int, height: int, pixel_format: int) -> Image.Image:
    if pixel_format == 0:
        return _decode_gbar4444(raw_pixels, width, height)
    if pixel_format == 1:
        return _decode_argb1555(raw_pixels, width, height)
    if pixel_format == 2:
        return _decode_bgra8888(raw_pixels, width, height)
    if pixel_format in (3, 4):
        return _decode_grayscale(raw_pixels, width, height)
    raise ArchiveParseError(f"Unsupported pixel format {pixel_format}")


def encode_pixels(image: Image.Image, pixel_format: int) -> bytes:
    if pixel_format == 0:
        return _encode_gbar4444(image)
    if pixel_format == 1:
        return _encode_argb1555(image)
    if pixel_format == 2:
        return _encode_bgra8888(image)
    if pixel_format in (3, 4):
        return _encode_grayscale(image)
    raise ArchiveParseError(f"Unsupported pixel format {pixel_format}")


def _default_mip_count(width: int) -> int:
    amount = 0
    current = width
    while current >= 2:
        current //= 2
        amount += 1
    return amount


def _encode_nstpu_payload(image: Image.Image, settings: NstpuSettings) -> bytes:
    image = image.convert("RGBA")
    width, height = image.size
    if width <= 0 or height <= 0:
        raise ArchiveParseError("Image dimensions must be positive")
    mip_count = max(0, settings.mip_count)
    payload = bytearray()
    payload.extend(struct.pack("<H", width))
    payload.extend(struct.pack("<H", height))
    payload.append(settings.pixel_format & 0xFF)
    payload.append(1 if settings.smooth_scaling else 0)
    payload.append(1 if settings.unknown_flag else 0)
    payload.append(mip_count & 0xFF)

    level_image = image
    for level_index in range(max(1, mip_count) if mip_count == 0 else mip_count):
        payload.extend(encode_pixels(level_image, settings.pixel_format))
        if mip_count == 0:
            break
        if level_index + 1 >= mip_count:
            continue
        next_width = max(1, level_image.width // 2)
        next_height = max(1, level_image.height // 2)
        level_image = level_image.resize((next_width, next_height), Image.Resampling.LANCZOS)
    return bytes(payload)


def _decode_nsip_record(entry_id: int, type_tag: int, compression_flag: int, payload: bytes) -> LoadedImageRecord:
    if len(payload) < 13:
        raise ArchiveParseError(f"NSip payload for entry {entry_id} is too short")
    width = _u16(payload, 1)
    height = _u16(payload, 3)
    center_x = _u16(payload, 5)
    center_y = _u16(payload, 7)
    trailer_value = struct.unpack_from("<I", payload, 9)[0]
    image = _decode_gbar4444(payload[13:], width, height)
    meta = RecordMeta(
        entry_id=entry_id,
        kind="NSip",
        type_tag=type_tag,
        compression_flag=compression_flag,
        width=width,
        height=height,
        nsip=NsipSettings(
            header_flag=payload[0],
            center_x=center_x,
            center_y=center_y,
            trailer_value=trailer_value,
        ),
    )
    return LoadedImageRecord(meta=meta, payload=payload, image=image)


def _encode_nsip_payload(image: Image.Image, settings: NsipSettings) -> bytes:
    image = image.convert("RGBA")
    width, height = image.size
    payload = bytearray()
    payload.append(settings.header_flag & 0xFF)
    payload.extend(struct.pack("<H", width))
    payload.extend(struct.pack("<H", height))
    payload.extend(struct.pack("<H", settings.center_x & 0xFFFF))
    payload.extend(struct.pack("<H", settings.center_y & 0xFFFF))
    payload.extend(struct.pack("<I", settings.trailer_value & 0xFFFFFFFF))
    payload.extend(_encode_gbar4444(image))
    return bytes(payload)


def _decode_nstpu_record(entry_id: int, type_tag: int, compression_flag: int, payload: bytes) -> LoadedImageRecord:
    if len(payload) < 8:
        raise ArchiveParseError(f"Texture payload for entry {entry_id} is too short")
    width = _u16(payload, 0)
    height = _u16(payload, 2)
    pixel_format = payload[4]
    smooth_scaling = bool(payload[5])
    unknown_flag = bool(payload[6])
    mip_count = payload[7]
    base_size = width * height * _bytes_per_pixel(pixel_format)
    image = decode_pixels(payload[8:8 + base_size], width, height, pixel_format)
    meta = RecordMeta(
        entry_id=entry_id,
        kind="NStpu",
        type_tag=type_tag,
        compression_flag=compression_flag,
        width=width,
        height=height,
        nstpu=NstpuSettings(
            pixel_format=pixel_format,
            smooth_scaling=smooth_scaling,
            unknown_flag=unknown_flag,
            mip_count=mip_count,
        ),
    )
    return LoadedImageRecord(meta=meta, payload=payload, image=image)


def decode_image_record(entry_id: int, type_tag: int, compression_flag: int, payload: bytes, kind: str) -> LoadedImageRecord:
    if kind == "NSip":
        return _decode_nsip_record(entry_id, type_tag, compression_flag, payload)
    if kind in ("NStpu", "NStpe"):
        loaded = _decode_nstpu_record(entry_id, type_tag, compression_flag, payload)
        if kind == "NStpe":
            loaded = LoadedImageRecord(
                meta=RecordMeta(
                    entry_id=loaded.meta.entry_id,
                    kind="NStpe",
                    type_tag=loaded.meta.type_tag,
                    compression_flag=loaded.meta.compression_flag,
                    width=loaded.meta.width,
                    height=loaded.meta.height,
                    nstpu=loaded.meta.nstpu,
                ),
                payload=loaded.payload,
                image=loaded.image,
            )
        return loaded
    raise ArchiveParseError(f"Unsupported archive kind: {kind}")


def build_nt_data_archive_with_specs(
    source: NtDataArchive,
    replacements: dict[int, PendingRecord],
) -> bytes:
    all_ids = {entry.id for entry in source.entries} | set(replacements.keys())
    file_header = bytearray(source.raw_file_header)
    struct.pack_into("<I", file_header, 0x10, len(all_ids))
    entry_table = bytearray(len(all_ids) * NT_DATA_ENTRY_SIZE)
    records_blob = bytearray()
    data_start = NT_DATA_HEADER_SIZE + len(entry_table)

    source_headers = {}
    for entry in source.entries:
        record = source.get_record(entry.id)
        source_headers[entry.id] = (record.header.type_tag, record.header.compression_flag, record.payload)

    for index, entry_id in enumerate(sorted(all_ids)):
        if entry_id in replacements:
            pending = replacements[entry_id]
            type_tag = pending.meta.type_tag
            compression_flag = pending.meta.compression_flag
            payload = pending.payload
        else:
            type_tag, compression_flag, payload = source_headers[entry_id]

        stored_payload = zlib.compress(payload) if compression_flag else payload
        record_offset = data_start + len(records_blob)
        struct.pack_into("<II", entry_table, index * NT_DATA_ENTRY_SIZE, entry_id, record_offset)
        records_blob.extend(struct.pack("<IIIb", type_tag, len(payload), len(stored_payload), compression_flag))
        records_blob.extend(stored_payload)

    return bytes(file_header) + bytes(entry_table) + bytes(records_blob)


class LoadedArchive:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.archive = NtDataArchive.from_path(path)
        self.kind = self._detect_kind()
        self.default_type_tag = self._detect_default_type_tag()
        self.pending: dict[int, PendingRecord] = {}
        self.cache: dict[int, LoadedImageRecord] = {}

    def _detect_kind(self) -> str:
        name = self.path.name.lower()
        if name.startswith("nsipdata"):
            return "NSip"
        if name.startswith("nstpudata"):
            return "NStpu"
        if name.startswith("nstpedata"):
            return "NStpe"
        if not self.archive.entries:
            raise ArchiveParseError(f"{self.path} has no entries")
        first = self.archive.get_record(self.archive.entries[0].id)
        if first.header.type_tag == NSIP_DEFAULT_TYPE_TAG:
            return "NSip"
        if first.header.type_tag == NSTPU_DEFAULT_TYPE_TAG:
            return "NStpu"
        raise ArchiveParseError(f"{self.path.name} is not a supported NSip/NStpu/NStpe archive")

    def _detect_default_type_tag(self) -> int:
        if self.archive.entries:
            return self.archive.get_record(self.archive.entries[0].id).header.type_tag
        return NSIP_DEFAULT_TYPE_TAG if self.kind == "NSip" else NSTPU_DEFAULT_TYPE_TAG

    def all_entry_ids(self) -> list[int]:
        ids = {entry.id for entry in self.archive.entries}
        ids.update(self.pending.keys())
        return sorted(ids)

    def get_loaded_record(self, entry_id: int) -> LoadedImageRecord:
        if entry_id in self.pending:
            pending = self.pending[entry_id]
            return LoadedImageRecord(meta=pending.meta, payload=pending.payload, image=pending.image.copy())
        cached = self.cache.get(entry_id)
        if cached is not None:
            return LoadedImageRecord(meta=cached.meta, payload=cached.payload, image=cached.image.copy())
        record = self.archive.get_record(entry_id)
        loaded = decode_image_record(entry_id, record.header.type_tag, record.header.compression_flag, record.payload, self.kind)
        self.cache[entry_id] = LoadedImageRecord(meta=loaded.meta, payload=loaded.payload, image=loaded.image.copy())
        return loaded

    def describe(self) -> str:
        pending_count = len(self.pending)
        return f"{self.path.name} ({self.kind})  emotes={len(self.visible_entry_ids())}  modified={pending_count}"

    def visible_entry_ids(self) -> list[int]:
        if self.kind != "NStpe":
            return []
        return [entry_id for entry_id in self.all_entry_ids() if is_emote_texture_id(entry_id)]

    def source_entry(self, entry_id: int):
        try:
            return self.archive.get_entry(entry_id)
        except KeyError:
            return None

    def source_offset(self, entry_id: int) -> Optional[int]:
        entry = self.source_entry(entry_id)
        return entry.offset if entry is not None else None

    def _base_meta(self, entry_id: Optional[int]) -> RecordMeta:
        if entry_id is not None and entry_id in self.all_entry_ids():
            return self.get_loaded_record(entry_id).meta
        if self.kind == "NSip":
            return RecordMeta(
                entry_id=-1,
                kind=self.kind,
                type_tag=self.default_type_tag,
                compression_flag=1,
                width=0,
                height=0,
                nsip=NsipSettings(),
            )
        return RecordMeta(
            entry_id=-1,
            kind=self.kind,
            type_tag=self.default_type_tag,
            compression_flag=0,
            width=0,
            height=0,
            nstpu=NstpuSettings(pixel_format=2, mip_count=0),
        )

    def upsert_from_image(
        self,
        entry_id: int,
        image: Image.Image,
        *,
        meta_template: Optional[RecordMeta] = None,
        compression_flag: Optional[int] = None,
        type_tag: Optional[int] = None,
        nsip_settings: Optional[NsipSettings] = None,
        nstpu_settings: Optional[NstpuSettings] = None,
    ) -> RecordMeta:
        base = meta_template or self._base_meta(entry_id if entry_id in self.all_entry_ids() else None)
        image = image.convert("RGBA")
        type_tag = base.type_tag if type_tag is None else type_tag
        compression_flag = base.compression_flag if compression_flag is None else int(bool(compression_flag))

        if self.kind == "NSip":
            settings = nsip_settings or base.nsip or NsipSettings(center_x=image.width // 2, center_y=image.height // 2)
            payload = _encode_nsip_payload(image, settings)
            meta = RecordMeta(
                entry_id=entry_id,
                kind=self.kind,
                type_tag=type_tag,
                compression_flag=compression_flag,
                width=image.width,
                height=image.height,
                nsip=settings,
            )
        else:
            settings = nstpu_settings or base.nstpu or NstpuSettings(pixel_format=2, mip_count=_default_mip_count(image.width))
            payload = _encode_nstpu_payload(image, settings)
            meta = RecordMeta(
                entry_id=entry_id,
                kind=self.kind,
                type_tag=type_tag,
                compression_flag=compression_flag,
                width=image.width,
                height=image.height,
                nstpu=settings,
            )

        self.pending[entry_id] = PendingRecord(meta=meta, payload=payload, image=image.copy())
        self.cache.pop(entry_id, None)
        return meta

    def save_as(self, output_path: Path) -> Optional[Path]:
        archive_bytes = build_nt_data_archive_with_specs(self.archive, self.pending)
        backup_path = _write_bytes_with_backup(output_path, archive_bytes)
        NtDataArchive.from_path(output_path)
        return backup_path


class AddRecordDialog(tk.Toplevel):
    def __init__(self, master: tk.Misc, archive: LoadedArchive, base_meta: RecordMeta, image_supplier: Callable[[], Optional[Image.Image]]) -> None:
        super().__init__(master)
        self.archive = archive
        self.base_meta = base_meta
        self.image_supplier = image_supplier
        self.result: Optional[tuple[int, Optional[NsipSettings], Optional[NstpuSettings], int, int]] = None

        self.title(f"Add Record to {archive.path.name}")
        self.transient(master)
        self.resizable(False, False)
        self.grab_set()

        self.entry_id_var = tk.StringVar()
        self.type_tag_var = tk.StringVar(value=f"{base_meta.type_tag:#010x}")
        self.compression_var = tk.IntVar(value=base_meta.compression_flag)
        self.image_path_var = tk.StringVar()
        self.center_x_var = tk.StringVar(value=str(base_meta.nsip.center_x if base_meta.nsip else 0))
        self.center_y_var = tk.StringVar(value=str(base_meta.nsip.center_y if base_meta.nsip else 0))
        self.header_flag_var = tk.StringVar(value=str(base_meta.nsip.header_flag if base_meta.nsip else 1))
        self.trailer_var = tk.StringVar(value=f"{(base_meta.nsip.trailer_value if base_meta.nsip else 0x0D):#010x}")
        self.pixel_format_var = tk.StringVar(value=str(base_meta.nstpu.pixel_format if base_meta.nstpu else 2))
        self.smooth_var = tk.IntVar(value=1 if base_meta.nstpu and base_meta.nstpu.smooth_scaling else 0)
        self.unknown_var = tk.IntVar(value=1 if base_meta.nstpu and base_meta.nstpu.unknown_flag else 0)
        default_mips = base_meta.nstpu.mip_count if base_meta.nstpu else 0
        self.mip_count_var = tk.StringVar(value=str(default_mips))

        body = ttk.Frame(self, padding=12)
        body.grid(sticky="nsew")
        body.columnconfigure(1, weight=1)

        row = 0
        ttk.Label(body, text="Record ID").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
        ttk.Entry(body, textvariable=self.entry_id_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
        row += 1

        ttk.Label(body, text="PNG File").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
        file_row = ttk.Frame(body)
        file_row.grid(row=row, column=1, sticky="ew", pady=2)
        file_row.columnconfigure(0, weight=1)
        ttk.Entry(file_row, textvariable=self.image_path_var).grid(row=0, column=0, sticky="ew")
        ttk.Button(file_row, text="Browse...", command=self._browse_file).grid(row=0, column=1, padx=(6, 0))
        row += 1

        ttk.Label(body, text="Type Tag").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
        ttk.Entry(body, textvariable=self.type_tag_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
        row += 1

        ttk.Checkbutton(body, text="Compress record", variable=self.compression_var).grid(row=row, column=1, sticky="w", pady=2)
        row += 1

        if archive.kind == "NSip":
            ttk.Label(body, text="Header Flag").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(body, textvariable=self.header_flag_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
            row += 1

            ttk.Label(body, text="Center X").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(body, textvariable=self.center_x_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
            row += 1

            ttk.Label(body, text="Center Y").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(body, textvariable=self.center_y_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
            row += 1

            ttk.Label(body, text="Trailer Value").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(body, textvariable=self.trailer_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
            row += 1
        else:
            ttk.Label(body, text="Pixel Format").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            format_box = ttk.Combobox(body, textvariable=self.pixel_format_var, state="readonly", values=[str(key) for key in sorted(FORMAT_NAMES)])
            format_box.grid(row=row, column=1, sticky="ew", pady=2)
            row += 1

            ttk.Checkbutton(body, text="Smooth scaling", variable=self.smooth_var).grid(row=row, column=1, sticky="w", pady=2)
            row += 1

            ttk.Checkbutton(body, text="Unknown flag", variable=self.unknown_var).grid(row=row, column=1, sticky="w", pady=2)
            row += 1

            ttk.Label(body, text="Mip Count").grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(body, textvariable=self.mip_count_var, width=24).grid(row=row, column=1, sticky="ew", pady=2)
            row += 1

        button_row = ttk.Frame(body)
        button_row.grid(row=row, column=0, columnspan=2, sticky="e", pady=(10, 0))
        ttk.Button(button_row, text="Cancel", command=self.destroy).grid(row=0, column=0, padx=(0, 6))
        ttk.Button(button_row, text="OK", command=self._confirm).grid(row=0, column=1)

        self.bind("<Return>", lambda _event: self._confirm())
        self.bind("<Escape>", lambda _event: self.destroy())

    def _browse_file(self) -> None:
        path = filedialog.askopenfilename(
            parent=self,
            title="Select PNG",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
        )
        if path:
            self.image_path_var.set(path)

    def _confirm(self) -> None:
        try:
            entry_id = int(self.entry_id_var.get().strip(), 0)
            type_tag = int(self.type_tag_var.get().strip(), 0)
            compression = 1 if self.compression_var.get() else 0
            if self.image_path_var.get().strip():
                image = Image.open(self.image_path_var.get().strip()).convert("RGBA")
            else:
                image = self.image_supplier()
                if image is None:
                    raise ValueError("Pick a PNG file or select a current record to duplicate")
            if image.width <= 0 or image.height <= 0:
                raise ValueError("The selected image is empty")

            if self.archive.kind == "NSip":
                nsip_settings = NsipSettings(
                    header_flag=int(self.header_flag_var.get().strip(), 0),
                    center_x=int(self.center_x_var.get().strip(), 0),
                    center_y=int(self.center_y_var.get().strip(), 0),
                    trailer_value=int(self.trailer_var.get().strip(), 0),
                )
                nstpu_settings = None
            else:
                nsip_settings = None
                nstpu_settings = NstpuSettings(
                    pixel_format=int(self.pixel_format_var.get().strip(), 0),
                    smooth_scaling=bool(self.smooth_var.get()),
                    unknown_flag=bool(self.unknown_var.get()),
                    mip_count=max(0, int(self.mip_count_var.get().strip(), 0)),
                )

            self.result = (entry_id, nsip_settings, nstpu_settings, compression, type_tag)
            self.image_supplier = lambda image=image: image.copy()
            self.destroy()
        except Exception as exc:
            messagebox.showerror("Invalid record", str(exc), parent=self)

    def take_image(self) -> Optional[Image.Image]:
        return self.image_supplier() if self.result is not None else None


class GalleryWindow(tk.Toplevel):
    def __init__(self, master: tk.Misc, ids: list[int], archive: LoadedArchive, on_pick: Callable[[int], None]) -> None:
        super().__init__(master)
        self.ids = ids
        self.archive = archive
        self.on_pick = on_pick
        self.page_index = 0
        self.page_size = 24
        self.photo_refs: list[ImageTk.PhotoImage] = []

        self.title(f"Gallery - {archive.path.name}")
        self.geometry("980x720")

        toolbar = ttk.Frame(self, padding=8)
        toolbar.pack(fill="x")
        self.status_var = tk.StringVar()
        ttk.Button(toolbar, text="Prev", command=self._prev_page).pack(side="left")
        ttk.Button(toolbar, text="Next", command=self._next_page).pack(side="left", padx=(6, 12))
        ttk.Label(toolbar, textvariable=self.status_var).pack(side="left")

        self.canvas = tk.Canvas(self, background="#202225", highlightthickness=0)
        scrollbar = ttk.Scrollbar(self, orient="vertical", command=self.canvas.yview)
        self.canvas.configure(yscrollcommand=scrollbar.set)
        scrollbar.pack(side="right", fill="y")
        self.canvas.pack(side="left", fill="both", expand=True)

        self.inner = ttk.Frame(self.canvas)
        self.canvas_window = self.canvas.create_window((0, 0), window=self.inner, anchor="nw")
        self.inner.bind("<Configure>", self._on_configure)
        self.canvas.bind("<Configure>", self._on_canvas_configure)

        self._render_page()

    def _on_configure(self, _event: tk.Event) -> None:
        self.canvas.configure(scrollregion=self.canvas.bbox("all"))

    def _on_canvas_configure(self, event: tk.Event) -> None:
        self.canvas.itemconfigure(self.canvas_window, width=event.width)

    def _prev_page(self) -> None:
        if self.page_index > 0:
            self.page_index -= 1
            self._render_page()

    def _next_page(self) -> None:
        max_page = max(0, math.ceil(len(self.ids) / self.page_size) - 1)
        if self.page_index < max_page:
            self.page_index += 1
            self._render_page()

    def _render_page(self) -> None:
        for child in self.inner.winfo_children():
            child.destroy()
        self.photo_refs.clear()

        start = self.page_index * self.page_size
        end = min(len(self.ids), start + self.page_size)
        current = self.ids[start:end]
        self.status_var.set(f"Entries {start + 1}-{end} / {len(self.ids)}")

        columns = 4
        for index, entry_id in enumerate(current):
            record = self.archive.get_loaded_record(entry_id)
            offset = self.archive.source_offset(entry_id)
            offset_label = f"0x{offset:08X}" if offset is not None else "pending/new"
            tile = ttk.Frame(self.inner, padding=8)
            tile.grid(row=index // columns, column=index % columns, sticky="nsew", padx=8, pady=8)
            thumb = ImageOps.contain(record.image, (180, 180))
            photo = ImageTk.PhotoImage(thumb)
            self.photo_refs.append(photo)
            button = ttk.Button(
                tile,
                text=f"{entry_id:#010x}\noff={offset_label}",
                image=photo,
                compound="top",
                command=lambda chosen=entry_id: self._pick(chosen),
            )
            button.pack(fill="both", expand=True)

    def _pick(self, entry_id: int) -> None:
        self.on_pick(entry_id)
        self.lift()


class EmoteArchiveBrowser(tk.Tk):
    def __init__(self, archive_paths: list[Path]) -> None:
        if tk is None or ttk is None or filedialog is None or messagebox is None:
            raise SystemExit("Tkinter is required for GUI mode")
        super().__init__()
        self.title("NosTale Emote Offset Browser")
        self.geometry("1460x930")
        self.minsize(1200, 760)

        self.archives: dict[str, LoadedArchive] = {}
        self.archive_order: list[str] = []
        self.filtered_ids: list[int] = []
        self.current_image: Optional[Image.Image] = None
        self.current_photo: Optional[ImageTk.PhotoImage] = None
        self.selection_rect_id: Optional[int] = None
        self.drag_start: Optional[tuple[int, int]] = None
        self.gallery_window: Optional[GalleryWindow] = None

        self.archive_var = tk.StringVar()
        self.filter_var = tk.StringVar()
        self.filter_var.trace_add("write", lambda *_args: self.refresh_entry_list())
        self.zoom_var = tk.DoubleVar(value=100.0)
        self.zoom_var.trace_add("write", lambda *_args: self._refresh_preview())
        self.status_var = tk.StringVar(value="Load an archive to begin.")
        self.selection_var = tk.StringVar(value="Selection: none")
        self.slice_x_var = tk.StringVar(value="0")
        self.slice_y_var = tk.StringVar(value="0")
        self.slice_w_var = tk.StringVar(value="0")
        self.slice_h_var = tk.StringVar(value="0")
        self.note_var = tk.StringVar(
            value=(
                "Stock emote hotkeys: "
                + ", ".join(EMOTE_HOTKEYS)
                + "\nThis browser only shows stock emote textures from NStpeData00-07.NOS."
                + "\nEach entry shows the source archive file and on-disk NT Data record offset."
                + "\nFamilies: 0x4F10/0x4F11 = TDefaultEmoticonFx, 0x4F15 = TDefaultFourEmoticonFx."
            )
        )

        self._build_ui()
        for path in archive_paths:
            self.load_archive(path, announce=False)
        if self.archive_order:
            self.archive_var.set(self._archive_label(self.archive_order[0]))
            self._on_archive_changed()
        else:
            self.status_var.set("No emote archives loaded yet.")

    def _build_ui(self) -> None:
        self.columnconfigure(1, weight=1)
        self.rowconfigure(1, weight=1)

        toolbar = ttk.Frame(self, padding=8)
        toolbar.grid(row=0, column=0, columnspan=2, sticky="ew")
        toolbar.columnconfigure(6, weight=1)

        ttk.Button(toolbar, text="Load Defaults", command=self.load_defaults).grid(row=0, column=0, padx=(0, 6))
        ttk.Button(toolbar, text="Open Archive...", command=self.open_archive_dialog).grid(row=0, column=1, padx=(0, 6))
        ttk.Button(toolbar, text="Save Current As...", command=self.save_current_archive).grid(row=0, column=2, padx=(0, 6))
        ttk.Button(toolbar, text="Gallery", command=self.open_gallery).grid(row=0, column=3, padx=(0, 12))
        ttk.Label(toolbar, text="Archive").grid(row=0, column=4, sticky="e", padx=(0, 4))
        self.archive_combo = ttk.Combobox(toolbar, state="readonly", textvariable=self.archive_var)
        self.archive_combo.grid(row=0, column=5, sticky="ew", padx=(0, 12))
        self.archive_combo.bind("<<ComboboxSelected>>", lambda _event: self._on_archive_changed())
        ttk.Label(toolbar, textvariable=self.status_var).grid(row=0, column=6, sticky="w")

        sidebar = ttk.Frame(self, padding=(8, 0, 8, 8))
        sidebar.grid(row=1, column=0, sticky="nsw")
        sidebar.rowconfigure(2, weight=1)

        ttk.Label(sidebar, text="Filter").grid(row=0, column=0, sticky="w")
        ttk.Entry(sidebar, textvariable=self.filter_var, width=34).grid(row=1, column=0, sticky="ew", pady=(2, 8))

        list_frame = ttk.Frame(sidebar)
        list_frame.grid(row=2, column=0, sticky="nsew")
        list_frame.rowconfigure(0, weight=1)
        list_frame.columnconfigure(0, weight=1)

        self.entry_listbox = tk.Listbox(list_frame, width=36, exportselection=False)
        self.entry_listbox.grid(row=0, column=0, sticky="nsew")
        list_scroll = ttk.Scrollbar(list_frame, orient="vertical", command=self.entry_listbox.yview)
        list_scroll.grid(row=0, column=1, sticky="ns")
        self.entry_listbox.configure(yscrollcommand=list_scroll.set)
        self.entry_listbox.bind("<<ListboxSelect>>", lambda _event: self._on_entry_selected())

        ttk.Label(sidebar, text="Notes").grid(row=3, column=0, sticky="w", pady=(8, 4))
        note = tk.Text(sidebar, width=36, height=8, wrap="word")
        note.insert("1.0", self.note_var.get())
        note.configure(state="disabled")
        note.grid(row=4, column=0, sticky="ew")

        main = ttk.Frame(self, padding=(0, 0, 8, 8))
        main.grid(row=1, column=1, sticky="nsew")
        main.columnconfigure(0, weight=3)
        main.columnconfigure(1, weight=2)
        main.rowconfigure(0, weight=1)

        preview_frame = ttk.LabelFrame(main, text="Preview", padding=8)
        preview_frame.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        preview_frame.columnconfigure(0, weight=1)
        preview_frame.rowconfigure(1, weight=1)

        zoom_row = ttk.Frame(preview_frame)
        zoom_row.grid(row=0, column=0, sticky="ew", pady=(0, 8))
        ttk.Label(zoom_row, textvariable=self.selection_var).pack(side="left")
        ttk.Label(zoom_row, text="Zoom").pack(side="right")
        ttk.Scale(zoom_row, from_=25, to=300, variable=self.zoom_var, orient="horizontal").pack(side="right", padx=(0, 8))

        self.preview_canvas = tk.Canvas(preview_frame, background="#202225", highlightthickness=0)
        self.preview_canvas.grid(row=1, column=0, sticky="nsew")
        self.preview_canvas.bind("<ButtonPress-1>", self._canvas_press)
        self.preview_canvas.bind("<B1-Motion>", self._canvas_drag)
        self.preview_canvas.bind("<ButtonRelease-1>", self._canvas_release)

        actions = ttk.Frame(preview_frame)
        actions.grid(row=2, column=0, sticky="ew", pady=(8, 0))
        ttk.Button(actions, text="Export PNG...", command=self.export_current_png).pack(side="left")
        ttk.Button(actions, text="Replace PNG...", command=self.replace_current_png).pack(side="left", padx=(6, 0))
        ttk.Button(actions, text="Add Record...", command=self.add_record).pack(side="left", padx=(6, 0))
        ttk.Button(actions, text="Duplicate Current...", command=self.duplicate_current).pack(side="left", padx=(6, 0))

        inspector = ttk.LabelFrame(main, text="Record", padding=8)
        inspector.grid(row=0, column=1, sticky="nsew")
        inspector.columnconfigure(1, weight=1)

        ttk.Label(inspector, text="Metadata").grid(row=0, column=0, sticky="w")
        meta = tk.Text(inspector, width=48, height=16, wrap="word")
        meta.grid(row=1, column=0, columnspan=2, sticky="nsew", pady=(4, 8))
        meta.configure(state="disabled")
        self.meta_widget = meta

        ttk.Label(inspector, text="Slice X").grid(row=2, column=0, sticky="w")
        ttk.Entry(inspector, textvariable=self.slice_x_var).grid(row=2, column=1, sticky="ew")
        ttk.Label(inspector, text="Slice Y").grid(row=3, column=0, sticky="w")
        ttk.Entry(inspector, textvariable=self.slice_y_var).grid(row=3, column=1, sticky="ew")
        ttk.Label(inspector, text="Slice W").grid(row=4, column=0, sticky="w")
        ttk.Entry(inspector, textvariable=self.slice_w_var).grid(row=4, column=1, sticky="ew")
        ttk.Label(inspector, text="Slice H").grid(row=5, column=0, sticky="w")
        ttk.Entry(inspector, textvariable=self.slice_h_var).grid(row=5, column=1, sticky="ew")

        slice_buttons = ttk.Frame(inspector)
        slice_buttons.grid(row=6, column=0, columnspan=2, sticky="ew", pady=(8, 0))
        ttk.Button(slice_buttons, text="Clear Slice", command=self.clear_slice).pack(side="left")
        ttk.Button(slice_buttons, text="Export Slice...", command=self.export_slice).pack(side="left", padx=(6, 0))
        ttk.Button(slice_buttons, text="Replace Slice...", command=self.replace_slice).pack(side="left", padx=(6, 0))

        edit_buttons = ttk.Frame(inspector)
        edit_buttons.grid(row=7, column=0, columnspan=2, sticky="ew", pady=(16, 0))
        ttk.Button(edit_buttons, text="Apply Metadata To Current", command=self.apply_metadata).pack(side="left")

    def current_archive(self) -> Optional[LoadedArchive]:
        key = self._archive_key_from_combo()
        if key is None:
            return None
        return self.archives.get(key)

    def current_entry_id(self) -> Optional[int]:
        selection = self.entry_listbox.curselection()
        if not selection or not self.filtered_ids:
            return None
        index = selection[0]
        if index < 0 or index >= len(self.filtered_ids):
            return None
        return self.filtered_ids[index]

    def load_defaults(self) -> None:
        loaded = 0
        for path in DEFAULT_ARCHIVES:
            if path.exists():
                loaded += int(self.load_archive(path, announce=False))
        if loaded:
            if not self.archive_var.get() and self.archive_order:
                self.archive_var.set(self._archive_label(self.archive_order[0]))
            self._on_archive_changed()
            self.status_var.set(f"Loaded {loaded} emote archive(s).")
        else:
            self.status_var.set("No default emote archives found in C:\\Nostale\\NostaleData.")

    def open_archive_dialog(self) -> None:
        paths = filedialog.askopenfilenames(
            parent=self,
            title="Open NosTale archive(s)",
            filetypes=[("NOS archive", "*.NOS"), ("All files", "*.*")],
        )
        for raw_path in paths:
            self.load_archive(Path(raw_path))
        if paths and not self.archive_var.get() and self.archive_order:
            self.archive_var.set(self._archive_label(self.archive_order[0]))
            self._on_archive_changed()

    def load_archive(self, path: Path, *, announce: bool = True) -> bool:
        key = str(path.resolve())
        if key in self.archives:
            if announce:
                self.status_var.set(f"{path.name} is already loaded.")
            return False
        try:
            archive = LoadedArchive(path)
        except Exception as exc:
            if announce:
                messagebox.showerror("Open archive failed", f"{path}:\n{exc}", parent=self)
            return False

        if archive.kind != "NStpe":
            if announce:
                self.status_var.set(f"Skipped {path.name}: this browser only shows NStpe emote textures.")
            return False

        if not archive.visible_entry_ids():
            if announce:
                self.status_var.set(f"Skipped {path.name}: no stock emote texture ids were found.")
            return False

        self.archives[key] = archive
        self.archive_order.append(key)
        self.archive_combo.configure(values=[self._archive_label(item) for item in self.archive_order])
        if announce:
            self.status_var.set(f"Loaded {archive.describe()}.")
        return True

    def _archive_label(self, key: str) -> str:
        archive = self.archives[key]
        return f"{archive.path.name} [{archive.kind}]"

    def _archive_key_from_combo(self) -> Optional[str]:
        current = self.archive_var.get()
        if current in self.archives:
            return current
        for key in self.archive_order:
            if self._archive_label(key) == current:
                return key
        return None

    def _on_archive_changed(self) -> None:
        key = self._archive_key_from_combo()
        if key is None:
            if self.archive_order:
                key = self.archive_order[0]
            else:
                return
        label = self._archive_label(key)
        if self.archive_var.get() != label:
            self.archive_var.set(label)
        self.archive_combo.configure(values=[self._archive_label(item) for item in self.archive_order])
        self.refresh_entry_list()

    def refresh_entry_list(self) -> None:
        archive = self.current_archive()
        self.entry_listbox.delete(0, tk.END)
        self.filtered_ids.clear()
        if archive is None:
            return

        needle = self.filter_var.get().strip().lower()
        for entry_id in archive.visible_entry_ids():
            label_hex = f"{entry_id:#010x}"
            label_dec = str(entry_id)
            offset = archive.source_offset(entry_id)
            offset_hex = f"0x{offset:08X}" if offset is not None else "pending/new"
            haystack = " ".join((label_hex.lower(), label_dec, offset_hex.lower(), archive.path.name.lower()))
            if needle and needle not in haystack:
                continue
            suffix = " *" if entry_id in archive.pending else ""
            self.entry_listbox.insert(tk.END, f"{label_hex}  off={offset_hex}{suffix}")
            self.filtered_ids.append(entry_id)

        if self.filtered_ids:
            self.entry_listbox.selection_set(0)
            self.entry_listbox.activate(0)
            self._on_entry_selected()
        else:
            self.current_image = None
            self._refresh_preview()
            self._set_meta_text("No stock emote records matched the current archive/filter.")
            self.selection_var.set("Selection: none")

    def _set_meta_text(self, text: str) -> None:
        self.meta_widget.configure(state="normal")
        self.meta_widget.delete("1.0", tk.END)
        self.meta_widget.insert("1.0", text)
        self.meta_widget.configure(state="disabled")

    def _on_entry_selected(self) -> None:
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        if archive is None or entry_id is None:
            return
        try:
            record = archive.get_loaded_record(entry_id)
        except Exception as exc:
            messagebox.showerror("Load entry failed", str(exc), parent=self)
            return

        self.current_image = record.image.copy()
        self._refresh_preview()
        source_entry = archive.source_entry(entry_id)
        offset_text = f"0x{source_entry.offset:08X}" if source_entry is not None else "pending/new"
        index_text = str(source_entry.index) if source_entry is not None else "pending/new"
        meta_lines = [
            f"File: {archive.path.name}",
            f"Path: {archive.path}",
            f"Entry table index: {index_text}",
            f"Record offset: {offset_text}",
            f"Emote family: {describe_emote_family(entry_id)}",
            "",
            record.meta.describe(),
        ]
        self._set_meta_text("\n".join(meta_lines))
        self.selection_var.set(f"Selection: {archive.path.name}  {entry_id:#010x}  off={offset_text}")
        self.clear_slice(update_canvas=False)
        self.status_var.set(f"Loaded emote {entry_id:#010x} from {archive.path.name} @ {offset_text}.")

    def _refresh_preview(self) -> None:
        self.preview_canvas.delete("all")
        self.selection_rect_id = None
        if self.current_image is None:
            return
        zoom = max(0.25, self.zoom_var.get() / 100.0)
        preview = self.current_image
        if zoom != 1.0:
            preview = preview.resize(
                (max(1, int(round(preview.width * zoom))), max(1, int(round(preview.height * zoom)))),
                Image.Resampling.NEAREST,
            )
        self.current_photo = ImageTk.PhotoImage(preview)
        self.preview_canvas.configure(scrollregion=(0, 0, preview.width, preview.height))
        self.preview_canvas.create_image(0, 0, anchor="nw", image=self.current_photo)
        self._draw_slice()

    def clear_slice(self, *, update_canvas: bool = True) -> None:
        self.slice_x_var.set("0")
        self.slice_y_var.set("0")
        self.slice_w_var.set("0")
        self.slice_h_var.set("0")
        if update_canvas:
            self._draw_slice()

    def _slice_rect(self) -> Optional[tuple[int, int, int, int]]:
        if self.current_image is None:
            return None
        try:
            x = int(self.slice_x_var.get().strip(), 0)
            y = int(self.slice_y_var.get().strip(), 0)
            w = int(self.slice_w_var.get().strip(), 0)
            h = int(self.slice_h_var.get().strip(), 0)
        except ValueError:
            return None
        if w <= 0 or h <= 0:
            return None
        x = max(0, min(x, self.current_image.width))
        y = max(0, min(y, self.current_image.height))
        w = max(0, min(w, self.current_image.width - x))
        h = max(0, min(h, self.current_image.height - y))
        if w == 0 or h == 0:
            return None
        return x, y, w, h

    def _draw_slice(self) -> None:
        if self.selection_rect_id is not None:
            self.preview_canvas.delete(self.selection_rect_id)
            self.selection_rect_id = None
        rect = self._slice_rect()
        if rect is None:
            return
        zoom = max(0.25, self.zoom_var.get() / 100.0)
        x, y, w, h = rect
        self.selection_rect_id = self.preview_canvas.create_rectangle(
            x * zoom,
            y * zoom,
            (x + w) * zoom,
            (y + h) * zoom,
            outline="#00E5FF",
            width=2,
        )

    def _canvas_press(self, event: tk.Event) -> None:
        if self.current_image is None:
            return
        zoom = max(0.25, self.zoom_var.get() / 100.0)
        self.drag_start = (int(event.x / zoom), int(event.y / zoom))

    def _canvas_drag(self, event: tk.Event) -> None:
        if self.current_image is None or self.drag_start is None:
            return
        zoom = max(0.25, self.zoom_var.get() / 100.0)
        end = (int(event.x / zoom), int(event.y / zoom))
        self._set_slice_from_drag(self.drag_start, end)

    def _canvas_release(self, event: tk.Event) -> None:
        if self.current_image is None or self.drag_start is None:
            return
        zoom = max(0.25, self.zoom_var.get() / 100.0)
        end = (int(event.x / zoom), int(event.y / zoom))
        self._set_slice_from_drag(self.drag_start, end)
        self.drag_start = None

    def _set_slice_from_drag(self, start: tuple[int, int], end: tuple[int, int]) -> None:
        if self.current_image is None:
            return
        x0 = max(0, min(start[0], end[0]))
        y0 = max(0, min(start[1], end[1]))
        x1 = min(self.current_image.width, max(start[0], end[0]))
        y1 = min(self.current_image.height, max(start[1], end[1]))
        self.slice_x_var.set(str(x0))
        self.slice_y_var.set(str(y0))
        self.slice_w_var.set(str(max(0, x1 - x0)))
        self.slice_h_var.set(str(max(0, y1 - y0)))
        self._draw_slice()

    def export_current_png(self) -> None:
        entry_id = self.current_entry_id()
        archive = self.current_archive()
        if archive is None or entry_id is None or self.current_image is None:
            return
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Export PNG",
            defaultextension=".png",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
            initialfile=f"{archive.path.stem}_{entry_id:08X}.png",
        )
        if not path:
            return
        self.current_image.save(path, "PNG")
        self.status_var.set(f"Exported {entry_id:#010x} to {path}.")

    def replace_current_png(self) -> None:
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        if archive is None or entry_id is None:
            return
        path = filedialog.askopenfilename(
            parent=self,
            title="Replace PNG",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
        )
        if not path:
            return
        image = Image.open(path).convert("RGBA")
        current_meta = archive.get_loaded_record(entry_id).meta
        if image.size != (current_meta.width, current_meta.height):
            answer = messagebox.askyesno(
                "Resolution changed",
                f"Imported image is {image.width}x{image.height}, current record is {current_meta.width}x{current_meta.height}.\nReplace anyway?",
                parent=self,
            )
            if not answer:
                return
        archive.upsert_from_image(entry_id, image, meta_template=current_meta)
        self.refresh_entry_list()
        self._select_entry(entry_id)
        self.status_var.set(f"Replaced record {entry_id:#010x}.")

    def add_record(self) -> None:
        archive = self.current_archive()
        if archive is None:
            return
        current_id = self.current_entry_id()
        base_meta = archive.get_loaded_record(current_id).meta if current_id is not None else archive._base_meta(None)
        dialog = AddRecordDialog(self, archive, base_meta, lambda: self.current_image.copy() if self.current_image is not None else None)
        self.wait_window(dialog)
        if dialog.result is None:
            return
        image = dialog.take_image()
        if image is None:
            return
        entry_id, nsip_settings, nstpu_settings, compression, type_tag = dialog.result
        if not is_emote_texture_id(entry_id):
            messagebox.showerror(
                "Unsupported emote id",
                "This browser only shows stock emote texture families.\nUse an id in the 0x4F10xxxx, 0x4F11xxxx, or 0x4F15xxxx ranges.",
                parent=self,
            )
            return
        archive.upsert_from_image(
            entry_id,
            image,
            meta_template=base_meta,
            compression_flag=compression,
            type_tag=type_tag,
            nsip_settings=nsip_settings,
            nstpu_settings=nstpu_settings,
        )
        self.refresh_entry_list()
        self._select_entry(entry_id)
        self.status_var.set(f"Added or updated record {entry_id:#010x}.")

    def duplicate_current(self) -> None:
        if self.current_image is None:
            return
        self.add_record()

    def _select_entry(self, entry_id: int) -> None:
        if entry_id not in self.filtered_ids:
            self.filter_var.set("")
            self.refresh_entry_list()
        try:
            index = self.filtered_ids.index(entry_id)
        except ValueError:
            return
        self.entry_listbox.selection_clear(0, tk.END)
        self.entry_listbox.selection_set(index)
        self.entry_listbox.activate(index)
        self.entry_listbox.see(index)
        self._on_entry_selected()

    def export_slice(self) -> None:
        rect = self._slice_rect()
        entry_id = self.current_entry_id()
        archive = self.current_archive()
        if rect is None or self.current_image is None or entry_id is None or archive is None:
            return
        x, y, w, h = rect
        cropped = self.current_image.crop((x, y, x + w, y + h))
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Export slice",
            defaultextension=".png",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
            initialfile=f"{archive.path.stem}_{entry_id:08X}_{x}_{y}_{w}_{h}.png",
        )
        if not path:
            return
        cropped.save(path, "PNG")
        self.status_var.set(f"Exported slice from {entry_id:#010x}.")

    def replace_slice(self) -> None:
        rect = self._slice_rect()
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        if rect is None or self.current_image is None or archive is None or entry_id is None:
            return
        path = filedialog.askopenfilename(
            parent=self,
            title="Replace slice with PNG",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
        )
        if not path:
            return
        x, y, w, h = rect
        imported = Image.open(path).convert("RGBA")
        if imported.size != (w, h):
            answer = messagebox.askyesno(
                "Resize imported slice",
                f"Imported image is {imported.width}x{imported.height}; selected slice is {w}x{h}.\nResize it to fit?",
                parent=self,
            )
            if not answer:
                return
            imported = imported.resize((w, h), Image.Resampling.LANCZOS)
        updated = self.current_image.copy()
        updated.paste(imported, (x, y))
        current_meta = archive.get_loaded_record(entry_id).meta
        archive.upsert_from_image(entry_id, updated, meta_template=current_meta)
        self.refresh_entry_list()
        self._select_entry(entry_id)
        self.slice_x_var.set(str(x))
        self.slice_y_var.set(str(y))
        self.slice_w_var.set(str(w))
        self.slice_h_var.set(str(h))
        self._draw_slice()
        self.status_var.set(f"Patched slice in {entry_id:#010x}.")

    def apply_metadata(self) -> None:
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        if archive is None or entry_id is None or self.current_image is None:
            return
        current = archive.get_loaded_record(entry_id).meta
        if current.kind == "NSip":
            settings = current.nsip or NsipSettings()
            response = self._ask_nsip_metadata(settings)
            if response is None:
                return
            center_x, center_y, header_flag, trailer_value = response
            nsip = NsipSettings(center_x=center_x, center_y=center_y, header_flag=header_flag, trailer_value=trailer_value)
            archive.upsert_from_image(entry_id, self.current_image.copy(), meta_template=current, nsip_settings=nsip)
        else:
            settings = current.nstpu or NstpuSettings()
            response = self._ask_nstpu_metadata(settings, self.current_image.width)
            if response is None:
                return
            pixel_format, smooth, unknown_flag, mip_count = response
            nstpu = NstpuSettings(pixel_format=pixel_format, smooth_scaling=smooth, unknown_flag=unknown_flag, mip_count=mip_count)
            archive.upsert_from_image(entry_id, self.current_image.copy(), meta_template=current, nstpu_settings=nstpu)
        self.refresh_entry_list()
        self._select_entry(entry_id)
        self.status_var.set(f"Updated metadata for {entry_id:#010x}.")

    def _ask_nsip_metadata(self, settings: NsipSettings) -> Optional[tuple[int, int, int, int]]:
        dialog = tk.Toplevel(self)
        dialog.title("Edit NSip Metadata")
        dialog.transient(self)
        dialog.grab_set()
        fields = {
            "Center X": tk.StringVar(value=str(settings.center_x)),
            "Center Y": tk.StringVar(value=str(settings.center_y)),
            "Header Flag": tk.StringVar(value=str(settings.header_flag)),
            "Trailer Value": tk.StringVar(value=f"{settings.trailer_value:#010x}"),
        }
        result: dict[str, tuple[int, int, int, int]] = {}
        frame = ttk.Frame(dialog, padding=12)
        frame.grid(sticky="nsew")
        for row, (label, var) in enumerate(fields.items()):
            ttk.Label(frame, text=label).grid(row=row, column=0, sticky="w", padx=(0, 8), pady=2)
            ttk.Entry(frame, textvariable=var).grid(row=row, column=1, sticky="ew", pady=2)

        def confirm() -> None:
            try:
                result["value"] = (
                    int(fields["Center X"].get().strip(), 0),
                    int(fields["Center Y"].get().strip(), 0),
                    int(fields["Header Flag"].get().strip(), 0),
                    int(fields["Trailer Value"].get().strip(), 0),
                )
                dialog.destroy()
            except Exception as exc:
                messagebox.showerror("Invalid metadata", str(exc), parent=dialog)

        button_row = ttk.Frame(frame)
        button_row.grid(row=len(fields), column=0, columnspan=2, sticky="e", pady=(8, 0))
        ttk.Button(button_row, text="Cancel", command=dialog.destroy).grid(row=0, column=0, padx=(0, 6))
        ttk.Button(button_row, text="OK", command=confirm).grid(row=0, column=1)
        self.wait_window(dialog)
        return result.get("value")

    def _ask_nstpu_metadata(self, settings: NstpuSettings, width: int) -> Optional[tuple[int, bool, bool, int]]:
        dialog = tk.Toplevel(self)
        dialog.title("Edit Texture Metadata")
        dialog.transient(self)
        dialog.grab_set()

        format_var = tk.StringVar(value=str(settings.pixel_format))
        smooth_var = tk.IntVar(value=1 if settings.smooth_scaling else 0)
        unknown_var = tk.IntVar(value=1 if settings.unknown_flag else 0)
        mip_var = tk.StringVar(value=str(settings.mip_count))
        result: dict[str, tuple[int, bool, bool, int]] = {}

        frame = ttk.Frame(dialog, padding=12)
        frame.grid(sticky="nsew")

        ttk.Label(frame, text="Pixel Format").grid(row=0, column=0, sticky="w", padx=(0, 8), pady=2)
        ttk.Combobox(frame, textvariable=format_var, state="readonly", values=[str(key) for key in sorted(FORMAT_NAMES)]).grid(row=0, column=1, sticky="ew", pady=2)
        ttk.Checkbutton(frame, text="Smooth scaling", variable=smooth_var).grid(row=1, column=1, sticky="w", pady=2)
        ttk.Checkbutton(frame, text="Unknown flag", variable=unknown_var).grid(row=2, column=1, sticky="w", pady=2)
        ttk.Label(frame, text="Mip Count").grid(row=3, column=0, sticky="w", padx=(0, 8), pady=2)
        ttk.Entry(frame, textvariable=mip_var).grid(row=3, column=1, sticky="ew", pady=2)
        ttk.Label(frame, text=f"Default for {width}px textures: {_default_mip_count(width)}").grid(row=4, column=0, columnspan=2, sticky="w", pady=(2, 0))

        def confirm() -> None:
            try:
                result["value"] = (
                    int(format_var.get().strip(), 0),
                    bool(smooth_var.get()),
                    bool(unknown_var.get()),
                    max(0, int(mip_var.get().strip(), 0)),
                )
                dialog.destroy()
            except Exception as exc:
                messagebox.showerror("Invalid metadata", str(exc), parent=dialog)

        button_row = ttk.Frame(frame)
        button_row.grid(row=5, column=0, columnspan=2, sticky="e", pady=(8, 0))
        ttk.Button(button_row, text="Cancel", command=dialog.destroy).grid(row=0, column=0, padx=(0, 6))
        ttk.Button(button_row, text="OK", command=confirm).grid(row=0, column=1)
        self.wait_window(dialog)
        return result.get("value")

    def save_current_archive(self) -> None:
        archive = self.current_archive()
        if archive is None:
            return
        if not archive.pending:
            messagebox.showinfo("Nothing to save", f"{archive.path.name} has no pending changes.", parent=self)
            return
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Save patched archive",
            defaultextension=".NOS",
            filetypes=[("NOS archive", "*.NOS"), ("All files", "*.*")],
            initialfile=archive.path.name,
        )
        if not path:
            return
        try:
            backup_path = archive.save_as(Path(path))
        except Exception as exc:
            messagebox.showerror("Save failed", str(exc), parent=self)
            return
        if backup_path is not None:
            self.status_var.set(f"Saved {archive.path.name} to {path} (backup: {backup_path.name}).")
        else:
            self.status_var.set(f"Saved {archive.path.name} to {path}.")

    def open_gallery(self) -> None:
        archive = self.current_archive()
        if archive is None or not self.filtered_ids:
            return
        if self.gallery_window is not None and self.gallery_window.winfo_exists():
            self.gallery_window.destroy()
        self.gallery_window = GalleryWindow(self, self.filtered_ids, archive, self._select_entry)


def scan_archives(paths: list[Path]) -> int:
    found = 0
    for path in paths:
        if not path.exists():
            continue
        archive = LoadedArchive(path)
        if archive.kind != "NStpe":
            continue
        ids = archive.visible_entry_ids()
        if not ids:
            continue
        print(archive.describe())
        sample = ids[:8]
        print(
            "  sample:",
            ", ".join(
                f"{entry_id:#010x}@0x{archive.source_offset(entry_id):08X}"
                for entry_id in sample
                if archive.source_offset(entry_id) is not None
            ),
        )
        found += 1
    if found == 0:
        print("No stock emote archives found.")
        return 1
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Browse stock NosTale emote texture ids and offsets from NStpeData archives.",
    )
    parser.add_argument(
        "archives",
        nargs="*",
        type=Path,
        help="Optional archive paths to open. Defaults to C:\\Nostale\\NostaleData\\NStpeData00-07.NOS.",
    )
    parser.add_argument(
        "--scan-defaults",
        action="store_true",
        help="Print only stock emote texture ids and offsets from the default NStpeData archives.",
    )
    return parser


def main(argv: Optional[list[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    archive_paths = list(args.archives) if args.archives else list(DEFAULT_ARCHIVES)
    if args.scan_defaults:
        return scan_archives(archive_paths)
    app = EmoteArchiveBrowser(archive_paths)
    app.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
