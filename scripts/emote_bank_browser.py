#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import struct
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Optional

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk
except ImportError:  # pragma: no cover
    tk = None
    ttk = None
    filedialog = None
    messagebox = None
    simpledialog = None

try:
    from PIL import Image, ImageOps, ImageTk
except ImportError as exc:  # pragma: no cover
    raise SystemExit(f"Pillow is required for this tool: {exc}") from exc

try:
    from nseff_inspector import ArchiveParseError, NT_DATA_ENTRY_SIZE, NT_DATA_HEADER_SIZE, NtDataArchive, decode_bank_record, _write_bytes_with_backup
except ImportError:  # pragma: no cover
    from scripts.nseff_inspector import ArchiveParseError, NT_DATA_ENTRY_SIZE, NT_DATA_HEADER_SIZE, NtDataArchive, decode_bank_record, _write_bytes_with_backup


DEFAULT_DATA_DIR = Path(r"C:\Nostale\NostaleData")


@dataclass(frozen=True)
class BankFrameImage:
    index: int
    width: int
    height: int
    origin_x: int
    origin_y: int
    image: Image.Image


@dataclass(frozen=True)
class BankRecordImage:
    entry_id: int
    label: str
    type_tag: int
    compression_flag: int
    frames: list[BankFrameImage]


@dataclass
class PendingBankRecord:
    meta: BankRecordImage
    frames: list[BankFrameImage]


def _u16(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<H", blob, offset)[0]


def _s16(blob: bytes, offset: int) -> int:
    return struct.unpack_from("<h", blob, offset)[0]


def _decode_rgb565(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height * 2
    if len(raw_pixels) != expected:
        raise ArchiveParseError(f"RGB565 frame size mismatch: expected {expected}, got {len(raw_pixels)}")
    out = bytearray(width * height * 4)
    values = struct.unpack(f"<{width * height}H", raw_pixels)
    dst_index = 0
    for value in values:
        out[dst_index + 0] = ((value >> 11) & 0x1F) * 255 // 31
        out[dst_index + 1] = ((value >> 5) & 0x3F) * 255 // 63
        out[dst_index + 2] = (value & 0x1F) * 255 // 31
        out[dst_index + 3] = 255
        dst_index += 4
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _encode_rgb565(image: Image.Image) -> bytes:
    rgba = image.convert("RGBA").tobytes()
    out = bytearray((len(rgba) // 4) * 2)
    dst_index = 0
    for index in range(0, len(rgba), 4):
        red = rgba[index + 0] * 31 // 255
        green = rgba[index + 1] * 63 // 255
        blue = rgba[index + 2] * 31 // 255
        value = (red << 11) | (green << 5) | blue
        struct.pack_into("<H", out, dst_index, value)
        dst_index += 2
    return bytes(out)


def _decode_argb4444(raw_pixels: bytes, width: int, height: int) -> Image.Image:
    expected = width * height * 2
    if len(raw_pixels) != expected:
        raise ArchiveParseError(f"ARGB4444 frame size mismatch: expected {expected}, got {len(raw_pixels)}")
    out = bytearray(width * height * 4)
    values = struct.unpack(f"<{width * height}H", raw_pixels)
    dst_index = 0
    for value in values:
        out[dst_index + 0] = ((value >> 8) & 0x0F) * 17
        out[dst_index + 1] = ((value >> 4) & 0x0F) * 17
        out[dst_index + 2] = (value & 0x0F) * 17
        out[dst_index + 3] = ((value >> 12) & 0x0F) * 17
        dst_index += 4
    return Image.frombytes("RGBA", (width, height), bytes(out))


def _encode_argb4444(image: Image.Image) -> bytes:
    rgba = image.convert("RGBA").tobytes()
    out = bytearray((len(rgba) // 4) * 2)
    dst_index = 0
    for index in range(0, len(rgba), 4):
        red = rgba[index + 0] // 17
        green = rgba[index + 1] // 17
        blue = rgba[index + 2] // 17
        alpha = rgba[index + 3] // 17
        value = ((alpha & 0x0F) << 12) | ((red & 0x0F) << 8) | ((green & 0x0F) << 4) | (blue & 0x0F)
        struct.pack_into("<H", out, dst_index, value)
        dst_index += 2
    return bytes(out)


def decode_bank_frame_image(label: str, raw_pixels: bytes, width: int, height: int) -> Image.Image:
    if label == "NSmp":
        return _decode_rgb565(raw_pixels, width, height)
    return _decode_argb4444(raw_pixels, width, height)


def encode_bank_frame_image(label: str, image: Image.Image) -> bytes:
    if label == "NSmp":
        return _encode_rgb565(image)
    return _encode_argb4444(image)


def encode_bank_payload(label: str, frames: list[BankFrameImage]) -> bytes:
    if not frames:
        raise ArchiveParseError("Bank record must have at least one frame")
    payload = bytearray()
    payload.append(len(frames) & 0xFF)
    table_size = 1 + len(frames) * 0x0C
    pixel_blobs: list[bytes] = []
    offset = table_size
    for frame in frames:
        raw_pixels = encode_bank_frame_image(label, frame.image)
        expected = frame.width * frame.height * 2
        if len(raw_pixels) != expected:
            raise ArchiveParseError(f"Frame {frame.index} pixel byte mismatch: expected {expected}, got {len(raw_pixels)}")
        payload.extend(struct.pack("<H", frame.width))
        payload.extend(struct.pack("<H", frame.height))
        payload.extend(struct.pack("<h", frame.origin_x))
        payload.extend(struct.pack("<h", frame.origin_y))
        payload.extend(struct.pack("<I", offset))
        pixel_blobs.append(raw_pixels)
        offset += len(raw_pixels)
    for blob in pixel_blobs:
        payload.extend(blob)
    return bytes(payload)


def build_nt_data_archive_from_payloads(
    source: NtDataArchive,
    replacements: dict[int, PendingBankRecord],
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
            payload = encode_bank_payload(pending.meta.label, pending.frames)
        else:
            type_tag, compression_flag, payload = source_headers[entry_id]

        stored_payload = zlib.compress(payload) if compression_flag else payload
        record_offset = data_start + len(records_blob)
        struct.pack_into("<II", entry_table, index * NT_DATA_ENTRY_SIZE, entry_id, record_offset)
        records_blob.extend(struct.pack("<IIIb", type_tag, len(payload), len(stored_payload), compression_flag))
        records_blob.extend(stored_payload)

    return bytes(file_header) + bytes(entry_table) + bytes(records_blob)


class LoadedBankArchive:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.archive = NtDataArchive.from_path(path)
        self.label = self._detect_label()
        self.pending: dict[int, PendingBankRecord] = {}
        self.cache: dict[int, BankRecordImage] = {}

    def _detect_label(self) -> str:
        lowered = self.path.name.lower()
        if "nsmp" in lowered:
            return "NSmp"
        if "nspp" in lowered:
            return "NSpp"
        raise ArchiveParseError(f"{self.path.name} is not an NSmp/NSpp archive")

    def describe(self) -> str:
        return f"{self.path.name} [{self.label}]  entries={len(self.all_entry_ids())}  modified={len(self.pending)}"

    def all_entry_ids(self) -> list[int]:
        ids = {entry.id for entry in self.archive.entries}
        ids.update(self.pending.keys())
        return sorted(ids)

    def get_record(self, entry_id: int) -> BankRecordImage:
        if entry_id in self.pending:
            pending = self.pending[entry_id]
            return BankRecordImage(
                entry_id=pending.meta.entry_id,
                label=pending.meta.label,
                type_tag=pending.meta.type_tag,
                compression_flag=pending.meta.compression_flag,
                frames=[copy.deepcopy(frame) for frame in pending.frames],
            )
        cached = self.cache.get(entry_id)
        if cached is not None:
            return BankRecordImage(
                entry_id=cached.entry_id,
                label=cached.label,
                type_tag=cached.type_tag,
                compression_flag=cached.compression_flag,
                frames=[copy.deepcopy(frame) for frame in cached.frames],
            )
        record = self.archive.get_record(entry_id)
        bank = decode_bank_record(record, self.label)
        frames = [
            BankFrameImage(
                index=frame.index,
                width=frame.width,
                height=frame.height,
                origin_x=frame.origin_x,
                origin_y=frame.origin_y,
                image=decode_bank_frame_image(self.label, frame.raw_pixels, frame.width, frame.height),
            )
            for frame in bank.frames
        ]
        loaded = BankRecordImage(
            entry_id=entry_id,
            label=self.label,
            type_tag=record.header.type_tag,
            compression_flag=record.header.compression_flag,
            frames=frames,
        )
        self.cache[entry_id] = loaded
        return self.get_record(entry_id)

    def replace_frame(self, entry_id: int, frame_index: int, image: Image.Image) -> None:
        record = self.get_record(entry_id)
        frames = [copy.deepcopy(frame) for frame in record.frames]
        current = frames[frame_index]
        image = image.convert("RGBA")
        if image.size != (current.width, current.height):
            raise ArchiveParseError(
                f"Frame size mismatch: got {image.width}x{image.height}, expected {current.width}x{current.height}"
            )
        frames[frame_index] = BankFrameImage(
            index=current.index,
            width=current.width,
            height=current.height,
            origin_x=current.origin_x,
            origin_y=current.origin_y,
            image=image,
        )
        self.pending[entry_id] = PendingBankRecord(meta=record, frames=frames)
        self.cache.pop(entry_id, None)

    def duplicate_record(self, source_entry_id: int, new_entry_id: int) -> None:
        source = self.get_record(source_entry_id)
        duplicated = BankRecordImage(
            entry_id=new_entry_id,
            label=source.label,
            type_tag=source.type_tag,
            compression_flag=source.compression_flag,
            frames=[copy.deepcopy(frame) for frame in source.frames],
        )
        self.pending[new_entry_id] = PendingBankRecord(meta=duplicated, frames=[copy.deepcopy(frame) for frame in source.frames])

    def save_as(self, output_path: Path) -> Optional[Path]:
        archive_bytes = build_nt_data_archive_from_payloads(self.archive, self.pending)
        backup_path = _write_bytes_with_backup(output_path, archive_bytes)
        NtDataArchive.from_path(output_path)
        return backup_path


class EmoteBankBrowser(tk.Tk):
    def __init__(self, archive_paths: list[Path]) -> None:
        if tk is None or ttk is None or filedialog is None or messagebox is None or simpledialog is None:
            raise SystemExit("Tkinter is required for GUI mode")
        super().__init__()
        self.title("NosTale Emote Bank Browser")
        self.geometry("1420x920")
        self.minsize(1160, 760)

        self.archives: dict[str, LoadedBankArchive] = {}
        self.archive_order: list[str] = []
        self.filtered_ids: list[int] = []
        self.current_record: Optional[BankRecordImage] = None
        self.current_frame_index: int = 0
        self.current_photo: Optional[ImageTk.PhotoImage] = None

        self.archive_var = tk.StringVar()
        self.filter_var = tk.StringVar()
        self.filter_var.trace_add("write", lambda *_args: self.refresh_entry_list())
        self.status_var = tk.StringVar(value="Load an NSmp/NSpp archive to inspect bank-style world effect sprites.")

        self._build_ui()
        for path in archive_paths:
            self.load_archive(path, announce=False)
        if self.archive_order:
            self.archive_var.set(self._archive_label(self.archive_order[0]))
            self._on_archive_changed()

    def _build_ui(self) -> None:
        self.columnconfigure(1, weight=1)
        self.rowconfigure(1, weight=1)

        toolbar = ttk.Frame(self, padding=8)
        toolbar.grid(row=0, column=0, columnspan=2, sticky="ew")
        toolbar.columnconfigure(6, weight=1)
        ttk.Button(toolbar, text="Load Defaults", command=self.load_defaults).grid(row=0, column=0, padx=(0, 6))
        ttk.Button(toolbar, text="Open Archive...", command=self.open_archive_dialog).grid(row=0, column=1, padx=(0, 6))
        ttk.Button(toolbar, text="Save Current As...", command=self.save_current_archive).grid(row=0, column=2, padx=(0, 6))
        ttk.Button(toolbar, text="Duplicate Record...", command=self.duplicate_current_record).grid(row=0, column=3, padx=(0, 12))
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
        self.entry_listbox = tk.Listbox(list_frame, width=38, exportselection=False)
        self.entry_listbox.grid(row=0, column=0, sticky="nsew")
        scrollbar = ttk.Scrollbar(list_frame, orient="vertical", command=self.entry_listbox.yview)
        scrollbar.grid(row=0, column=1, sticky="ns")
        self.entry_listbox.configure(yscrollcommand=scrollbar.set)
        self.entry_listbox.bind("<<ListboxSelect>>", lambda _event: self._on_entry_selected())

        info = tk.Text(sidebar, width=38, height=10, wrap="word")
        info.insert(
            "1.0",
            "This browser targets the bank-style sprite archives behind world-space effects and emoticons.\n\n"
            "NSmp = practical RGB565 color frames\n"
            "NSpp = practical ARGB4444 frames\n\n"
            "Stock face emoticons such as Alt+S are usually in NStpeData, not here.\n"
            "Use scripts\\emote_archive_tool.py for the proven NStpe/NSip/NStpu path.",
        )
        info.configure(state="disabled")
        info.grid(row=3, column=0, sticky="ew", pady=(8, 0))

        main = ttk.Frame(self, padding=(0, 0, 8, 8))
        main.grid(row=1, column=1, sticky="nsew")
        main.columnconfigure(0, weight=3)
        main.columnconfigure(1, weight=2)
        main.rowconfigure(0, weight=1)

        preview_frame = ttk.LabelFrame(main, text="Frame Preview", padding=8)
        preview_frame.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        preview_frame.columnconfigure(0, weight=1)
        preview_frame.rowconfigure(1, weight=1)

        self.record_label = ttk.Label(preview_frame, text="No record selected.")
        self.record_label.grid(row=0, column=0, sticky="w", pady=(0, 8))
        self.preview_canvas = tk.Canvas(preview_frame, background="#202225", highlightthickness=0)
        self.preview_canvas.grid(row=1, column=0, sticky="nsew")

        frame_controls = ttk.Frame(preview_frame)
        frame_controls.grid(row=2, column=0, sticky="ew", pady=(8, 0))
        self.frame_listbox = tk.Listbox(frame_controls, height=5, exportselection=False)
        self.frame_listbox.pack(side="left", fill="x", expand=True)
        self.frame_listbox.bind("<<ListboxSelect>>", lambda _event: self._on_frame_selected())
        ttk.Button(frame_controls, text="Export Frame...", command=self.export_frame).pack(side="left", padx=(8, 0))
        ttk.Button(frame_controls, text="Export Strip...", command=self.export_strip).pack(side="left", padx=(6, 0))
        ttk.Button(frame_controls, text="Replace Frame...", command=self.replace_frame).pack(side="left", padx=(6, 0))

        inspector = ttk.LabelFrame(main, text="Record Info", padding=8)
        inspector.grid(row=0, column=1, sticky="nsew")
        self.meta_widget = tk.Text(inspector, width=48, height=28, wrap="word")
        self.meta_widget.pack(fill="both", expand=True)
        self.meta_widget.configure(state="disabled")

    def _archive_label(self, key: str) -> str:
        archive = self.archives[key]
        return f"{archive.path.name} [{archive.label}]"

    def _archive_key_from_combo(self) -> Optional[str]:
        current = self.archive_var.get()
        if current in self.archives:
            return current
        for key in self.archive_order:
            if self._archive_label(key) == current:
                return key
        return None

    def current_archive(self) -> Optional[LoadedBankArchive]:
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
        for pattern in ("NSmpData*.NOS", "NSppData*.NOS"):
            for path in sorted(DEFAULT_DATA_DIR.glob(pattern)):
                loaded += int(self.load_archive(path, announce=False))
        if loaded:
            if not self.archive_var.get() and self.archive_order:
                self.archive_var.set(self._archive_label(self.archive_order[0]))
            self._on_archive_changed()
            self.status_var.set(f"Loaded {loaded} bank archive(s).")
        else:
            self.status_var.set("No NSmp/NSpp archives found in C:\\Nostale\\NostaleData.")

    def open_archive_dialog(self) -> None:
        paths = filedialog.askopenfilenames(
            parent=self,
            title="Open NSmp/NSpp archive(s)",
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
            archive = LoadedBankArchive(path)
        except Exception as exc:
            if announce:
                messagebox.showerror("Open archive failed", f"{path}:\n{exc}", parent=self)
            return False
        self.archives[key] = archive
        self.archive_order.append(key)
        self.archive_combo.configure(values=[self._archive_label(item) for item in self.archive_order])
        if announce:
            self.status_var.set(f"Loaded {archive.describe()}.")
        return True

    def _on_archive_changed(self) -> None:
        key = self._archive_key_from_combo()
        if key is None:
            if not self.archive_order:
                return
            key = self.archive_order[0]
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
        for entry_id in archive.all_entry_ids():
            label_hex = f"{entry_id:#010x}"
            label_dec = str(entry_id)
            if needle and needle not in label_hex.lower() and needle not in label_dec:
                continue
            suffix = " *" if entry_id in archive.pending else ""
            self.entry_listbox.insert(tk.END, f"{label_hex}{suffix}")
            self.filtered_ids.append(entry_id)
        if self.filtered_ids:
            self.entry_listbox.selection_set(0)
            self.entry_listbox.activate(0)
            self._on_entry_selected()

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
            self.current_record = archive.get_record(entry_id)
        except Exception as exc:
            messagebox.showerror("Load record failed", str(exc), parent=self)
            return
        self.current_frame_index = 0
        self._refresh_frame_list()
        self._refresh_preview()
        self.status_var.set(f"Loaded bank record {entry_id:#010x} from {archive.path.name}.")

    def _refresh_frame_list(self) -> None:
        self.frame_listbox.delete(0, tk.END)
        if self.current_record is None:
            return
        for frame in self.current_record.frames:
            self.frame_listbox.insert(
                tk.END,
                f"[{frame.index}] {frame.width}x{frame.height} origin=({frame.origin_x},{frame.origin_y})",
            )
        if self.current_record.frames:
            self.frame_listbox.selection_set(self.current_frame_index)
            self.frame_listbox.activate(self.current_frame_index)

    def _on_frame_selected(self) -> None:
        if self.current_record is None:
            return
        selection = self.frame_listbox.curselection()
        if not selection:
            return
        self.current_frame_index = selection[0]
        self._refresh_preview()

    def _current_frame(self) -> Optional[BankFrameImage]:
        if self.current_record is None:
            return None
        if self.current_frame_index < 0 or self.current_frame_index >= len(self.current_record.frames):
            return None
        return self.current_record.frames[self.current_frame_index]

    def _refresh_preview(self) -> None:
        self.preview_canvas.delete("all")
        if self.current_record is None:
            self.record_label.configure(text="No record selected.")
            self._set_meta_text("")
            return
        frame = self._current_frame()
        if frame is None:
            return
        preview = ImageOps.contain(frame.image, (700, 520))
        self.current_photo = ImageTk.PhotoImage(preview)
        self.preview_canvas.create_image(10, 10, anchor="nw", image=self.current_photo)
        self.record_label.configure(
            text=(
                f"{self.current_record.label} record {self.current_record.entry_id:#010x}  "
                f"frame {frame.index + 1}/{len(self.current_record.frames)}"
            )
        )
        lines = [
            f"Archive label: {self.current_record.label}",
            f"Entry id: {self.current_record.entry_id} ({self.current_record.entry_id:#010x})",
            f"Type tag: 0x{self.current_record.type_tag:08X}",
            f"Compressed: {bool(self.current_record.compression_flag)}",
            f"Frame count: {len(self.current_record.frames)}",
            "",
        ]
        for item in self.current_record.frames:
            lines.append(
                f"[{item.index}] {item.width}x{item.height} origin=({item.origin_x},{item.origin_y})"
            )
        self._set_meta_text("\n".join(lines))

    def export_frame(self) -> None:
        frame = self._current_frame()
        if frame is None or self.current_record is None:
            return
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Export frame",
            defaultextension=".png",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
            initialfile=f"{self.current_record.label}_{self.current_record.entry_id}_{frame.index}.png",
        )
        if not path:
            return
        frame.image.save(path, "PNG")
        self.status_var.set(f"Exported frame {frame.index} from {self.current_record.entry_id:#010x}.")

    def export_strip(self) -> None:
        if self.current_record is None or not self.current_record.frames:
            return
        total_width = sum(frame.width for frame in self.current_record.frames)
        max_height = max(frame.height for frame in self.current_record.frames)
        sheet = Image.new("RGBA", (total_width, max_height), (0, 0, 0, 0))
        cursor = 0
        for frame in self.current_record.frames:
            sheet.paste(frame.image, (cursor, 0), frame.image)
            cursor += frame.width
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Export strip",
            defaultextension=".png",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
            initialfile=f"{self.current_record.label}_{self.current_record.entry_id}_strip.png",
        )
        if not path:
            return
        sheet.save(path, "PNG")
        self.status_var.set(f"Exported strip for {self.current_record.entry_id:#010x}.")

    def replace_frame(self) -> None:
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        frame = self._current_frame()
        if archive is None or entry_id is None or frame is None:
            return
        path = filedialog.askopenfilename(
            parent=self,
            title="Replace frame with PNG",
            filetypes=[("PNG image", "*.png"), ("All files", "*.*")],
        )
        if not path:
            return
        image = Image.open(path).convert("RGBA")
        if image.size != (frame.width, frame.height):
            answer = messagebox.askyesno(
                "Resize frame",
                f"Imported image is {image.width}x{image.height}; frame is {frame.width}x{frame.height}.\nResize it to fit?",
                parent=self,
            )
            if not answer:
                return
            image = image.resize((frame.width, frame.height), Image.Resampling.LANCZOS)
        archive.replace_frame(entry_id, self.current_frame_index, image)
        self.current_record = archive.get_record(entry_id)
        self._refresh_frame_list()
        self._refresh_preview()
        self.status_var.set(f"Patched frame {self.current_frame_index} in {entry_id:#010x}.")

    def duplicate_current_record(self) -> None:
        archive = self.current_archive()
        entry_id = self.current_entry_id()
        if archive is None or entry_id is None or simpledialog is None:
            return
        new_id = simpledialog.askinteger(
            "Duplicate Record",
            "New record id:",
            parent=self,
            minvalue=0,
        )
        if new_id is None:
            return
        archive.duplicate_record(entry_id, new_id)
        self.refresh_entry_list()
        self._select_entry(new_id)
        self.status_var.set(f"Duplicated {entry_id:#010x} to {new_id:#010x}.")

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

    def save_current_archive(self) -> None:
        archive = self.current_archive()
        if archive is None:
            return
        if not archive.pending:
            messagebox.showinfo("Nothing to save", f"{archive.path.name} has no pending changes.", parent=self)
            return
        path = filedialog.asksaveasfilename(
            parent=self,
            title="Save patched bank archive",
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


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Browse NSmp/NSpp sprite-bank archives used by NosTale bank-style world effects.",
    )
    parser.add_argument(
        "archives",
        nargs="*",
        type=Path,
        help="Optional NSmp/NSpp archive paths to open.",
    )
    return parser


def main(argv: Optional[list[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    archive_paths = list(args.archives)
    app = EmoteBankBrowser(archive_paths)
    app.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
