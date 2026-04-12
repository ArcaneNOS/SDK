#!/usr/bin/env python3
from __future__ import annotations

import argparse
import math
import struct
import sys
import zlib
from pathlib import Path
from typing import Iterable

from PIL import Image, ImageDraw, ImageFilter

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from nseff_inspector import NT_DATA_ENTRY_SIZE, NT_DATA_HEADER_SIZE, ArchiveParseError, NtDataArchive, _write_bytes_with_backup

DEFAULT_TARGET_ROOT = Path(r"C:\Nostale\NostaleData")
DEFAULT_PREVIEW = Path(__file__).resolve().parents[1] / "skull_emote_preview.bmp"
DEFAULT_REFERENCE_IMAGE = Path(__file__).resolve().parents[1] / "skull_emote_reference.png"

TARGETS = (
    ("NStpeData06.NOS", 0x4F11005E, "variant_a"),
    ("NStpeData07.NOS", 0x4F11005F, "variant_b"),
)

IMAGE_SIZE = 64
SUPERSAMPLE = 4
TYPE_TAG = 0x20050130
PIXEL_FORMAT_ARGB4444 = 0
SMOOTH_SCALING = 1
UNKNOWN_FLAG = 1
MIP_COUNT = 0

def inside_ellipse(x: float, y: float, cx: float, cy: float, rx: float, ry: float) -> bool:
    dx = (x - cx) / rx
    dy = (y - cy) / ry
    return dx * dx + dy * dy <= 1.0

def inside_circle(x: float, y: float, cx: float, cy: float, radius: float) -> bool:
    dx = x - cx
    dy = y - cy
    return dx * dx + dy * dy <= radius * radius

def inside_rounded_rect(x: float, y: float, left: float, top: float, right: float, bottom: float, radius: float) -> bool:
    if left + radius <= x <= right - radius and top <= y <= bottom:
        return True
    if left <= x <= right and top + radius <= y <= bottom - radius:
        return True
    return (
        inside_circle(x, y, left + radius, top + radius, radius)
        or inside_circle(x, y, right - radius, top + radius, radius)
        or inside_circle(x, y, left + radius, bottom - radius, radius)
        or inside_circle(x, y, right - radius, bottom - radius, radius)
    )

def inside_triangle(px: float, py: float, ax: float, ay: float, bx: float, by: float, cx: float, cy: float) -> bool:
    v0x = cx - ax
    v0y = cy - ay
    v1x = bx - ax
    v1y = by - ay
    v2x = px - ax
    v2y = py - ay

    dot00 = v0x * v0x + v0y * v0y
    dot01 = v0x * v1x + v0y * v1y
    dot02 = v0x * v2x + v0y * v2y
    dot11 = v1x * v1x + v1y * v1y
    dot12 = v1x * v2x + v1y * v2y

    denominator = dot00 * dot11 - dot01 * dot01
    if denominator == 0:
        return False

    inv_denom = 1.0 / denominator
    u = (dot11 * dot02 - dot01 * dot12) * inv_denom
    v = (dot00 * dot12 - dot01 * dot02) * inv_denom
    return u >= 0 and v >= 0 and u + v <= 1

def clamp_byte(value: float) -> int:
    return max(0, min(255, int(round(value))))

def make_checker_color(x: int, y: int) -> tuple[int, int, int]:
    if ((x // 8) + (y // 8)) % 2 == 0:
        return (236, 236, 236)
    return (196, 196, 196)

def draw_skull_variant(_variant_name: str) -> bytes:
    if DEFAULT_REFERENCE_IMAGE.exists():
        image = Image.open(DEFAULT_REFERENCE_IMAGE).convert("RGBA")
        image = image.resize((IMAGE_SIZE, IMAGE_SIZE), Image.Resampling.LANCZOS)
        return image.tobytes("raw", "RGBA")

    scale = SUPERSAMPLE
    canvas_size = IMAGE_SIZE * scale
    base_mask = Image.new("L", (canvas_size, canvas_size), 0)
    mask_draw = ImageDraw.Draw(base_mask)
    mask_draw.ellipse((9 * scale, 4 * scale, 55 * scale, 36 * scale), fill=255)
    mask_draw.ellipse((10 * scale, 18 * scale, 28 * scale, 39 * scale), fill=255)
    mask_draw.ellipse((36 * scale, 18 * scale, 54 * scale, 39 * scale), fill=255)
    mask_draw.rounded_rectangle((21 * scale, 24 * scale, 43 * scale, 50 * scale), radius=5 * scale, fill=255)
    mask_draw.ellipse((7 * scale, 31 * scale, 20 * scale, 52 * scale), fill=0)
    mask_draw.ellipse((44 * scale, 31 * scale, 57 * scale, 52 * scale), fill=0)

    image = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    outline = (28, 28, 28, 255)
    fill = (248, 248, 248, 255)
    shade = (220, 220, 220, 120)
    cutout = (20, 20, 20, 255)

    inner_mask = base_mask.filter(ImageFilter.MinFilter(6 * scale + 1))
    image.paste(outline, (0, 0), base_mask)
    image.paste(fill, (0, 0), inner_mask)

    highlight = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    highlight_draw = ImageDraw.Draw(highlight)
    highlight_draw.ellipse((13 * scale, 4 * scale, 51 * scale, 20 * scale), fill=shade)
    highlight = highlight.filter(ImageFilter.GaussianBlur(radius=2 * scale))
    clipped_highlight = Image.new("RGBA", (canvas_size, canvas_size), (0, 0, 0, 0))
    clipped_highlight.paste(highlight, (0, 0), inner_mask)
    image = Image.alpha_composite(image, clipped_highlight)

    draw = ImageDraw.Draw(image)
    draw.ellipse((17 * scale, 21 * scale, 28 * scale, 36 * scale), fill=cutout)
    draw.ellipse((36 * scale, 21 * scale, 47 * scale, 36 * scale), fill=cutout)
    draw.polygon((32 * scale, 29 * scale, 26 * scale, 39 * scale, 38 * scale, 39 * scale), fill=cutout)

    mouth_mask = Image.new("L", (canvas_size, canvas_size), 0)
    mouth_draw = ImageDraw.Draw(mouth_mask)
    mouth_draw.rounded_rectangle((23 * scale, 37 * scale, 41 * scale, 49 * scale), radius=3 * scale, fill=255)
    mouth_inner_mask = mouth_mask.filter(ImageFilter.MinFilter(2 * scale + 1))
    image.paste(cutout, (0, 0), mouth_mask)
    image.paste(fill, (0, 0), mouth_inner_mask)

    draw = ImageDraw.Draw(image)
    for x in (28, 31, 34, 37):
        draw.rectangle((x * scale, 40 * scale, (x + 1) * scale, 48 * scale), fill=cutout)

    image = image.resize((IMAGE_SIZE, IMAGE_SIZE), Image.Resampling.LANCZOS)
    return image.tobytes("raw", "RGBA")

def downsample_rgba(source: bytes, width: int, height: int, factor: int) -> bytes:
    target_width = width // factor
    target_height = height // factor
    out = bytearray(target_width * target_height * 4)

    for ty in range(target_height):
        for tx in range(target_width):
            sums = [0, 0, 0, 0]
            for oy in range(factor):
                for ox in range(factor):
                    sx = tx * factor + ox
                    sy = ty * factor + oy
                    index = (sy * width + sx) * 4
                    for channel in range(4):
                        sums[channel] += source[index + channel]

            out_index = (ty * target_width + tx) * 4
            divisor = factor * factor
            for channel in range(4):
                out[out_index + channel] = clamp_byte(sums[channel] / divisor)

    return bytes(out)

def encode_argb4444(rgba: bytes) -> bytes:
    out = bytearray((len(rgba) // 4) * 2)
    target_index = 0
    for index in range(0, len(rgba), 4):
        red = rgba[index + 0] // 0x11
        green = rgba[index + 1] // 0x11
        blue = rgba[index + 2] // 0x11
        alpha = rgba[index + 3] // 0x11
        out[target_index + 0] = ((green & 0x0F) << 4) | (blue & 0x0F)
        out[target_index + 1] = ((alpha & 0x0F) << 4) | (red & 0x0F)
        target_index += 2
    return bytes(out)

def build_nstpe_payload(rgba: bytes) -> bytes:
    payload = bytearray()
    payload.extend(struct.pack("<H", IMAGE_SIZE))
    payload.extend(struct.pack("<H", IMAGE_SIZE))
    payload.append(PIXEL_FORMAT_ARGB4444)
    payload.append(SMOOTH_SCALING)
    payload.append(UNKNOWN_FLAG)
    payload.append(MIP_COUNT)
    payload.extend(encode_argb4444(rgba))
    return bytes(payload)

def build_nt_data_archive(source: NtDataArchive, replacements: dict[int, bytes]) -> bytes:
    all_ids = {entry.id for entry in source.entries} | set(replacements.keys())
    file_header = bytearray(source.raw_file_header)
    struct.pack_into("<I", file_header, 0x10, len(all_ids))
    entry_table = bytearray(len(all_ids) * NT_DATA_ENTRY_SIZE)
    records_blob = bytearray()
    data_start = NT_DATA_HEADER_SIZE + len(entry_table)

    source_records = {entry.id: source.get_record(entry.id) for entry in source.entries}

    for index, entry_id in enumerate(sorted(all_ids)):
        if entry_id in replacements:
            payload = replacements[entry_id]
            compression_flag = 0
            type_tag = TYPE_TAG
        else:
            record = source_records[entry_id]
            payload = record.payload
            compression_flag = record.header.compression_flag
            type_tag = record.header.type_tag

        stored_payload = zlib.compress(payload) if compression_flag else payload
        entry_offset = data_start + len(records_blob)
        struct.pack_into("<II", entry_table, index * NT_DATA_ENTRY_SIZE, entry_id, entry_offset)
        records_blob.extend(struct.pack("<IIIb", type_tag, len(payload), len(stored_payload), compression_flag))
        records_blob.extend(stored_payload)

    return bytes(file_header) + bytes(entry_table) + bytes(records_blob)

def write_bmp(path: Path, width: int, height: int, rgba: bytes) -> None:
    row_stride = width * 4
    pixel_bytes = bytearray()
    for y in range(height - 1, -1, -1):
        row = rgba[y * row_stride:(y + 1) * row_stride]
        for index in range(0, len(row), 4):
            red, green, blue, alpha = row[index:index + 4]
            pixel_bytes.extend((blue, green, red, alpha))

    pixel_offset = 14 + 40
    file_size = pixel_offset + len(pixel_bytes)
    bmp = bytearray()
    bmp.extend(b"BM")
    bmp.extend(struct.pack("<IHHI", file_size, 0, 0, pixel_offset))
    bmp.extend(struct.pack("<IIIHHIIIIII", 40, width, height, 1, 32, 0, len(pixel_bytes), 2835, 2835, 0, 0))
    bmp.extend(pixel_bytes)
    path.write_bytes(bmp)

def build_preview(variant_a: bytes, variant_b: bytes) -> tuple[int, int, bytes]:
    canvas_width = IMAGE_SIZE * 2 + 24
    canvas_height = IMAGE_SIZE + 16
    out = bytearray(canvas_width * canvas_height * 4)

    for y in range(canvas_height):
        for x in range(canvas_width):
            red, green, blue = make_checker_color(x, y)
            index = (y * canvas_width + x) * 4
            out[index + 0] = red
            out[index + 1] = green
            out[index + 2] = blue
            out[index + 3] = 255

    def blit_with_alpha(dest_x: int, dest_y: int, source: bytes) -> None:
        for sy in range(IMAGE_SIZE):
            for sx in range(IMAGE_SIZE):
                source_index = (sy * IMAGE_SIZE + sx) * 4
                dest_index = ((dest_y + sy) * canvas_width + (dest_x + sx)) * 4
                alpha = source[source_index + 3] / 255.0
                background = out[dest_index:dest_index + 4]
                red = clamp_byte(source[source_index + 0] * alpha + background[0] * (1 - alpha))
                green = clamp_byte(source[source_index + 1] * alpha + background[1] * (1 - alpha))
                blue = clamp_byte(source[source_index + 2] * alpha + background[2] * (1 - alpha))
                out[dest_index + 0] = red
                out[dest_index + 1] = green
                out[dest_index + 2] = blue
                out[dest_index + 3] = 255

    blit_with_alpha(8, 8, variant_a)
    blit_with_alpha(IMAGE_SIZE + 16, 8, variant_b)
    return canvas_width, canvas_height, bytes(out)

def verify_entries(archive_path: Path, entry_id: int) -> None:
    archive = NtDataArchive.from_path(archive_path)
    record = archive.get_record(entry_id)
    if record.header.type_tag != TYPE_TAG:
        raise ArchiveParseError(f"{archive_path.name} entry {entry_id:#010x} has unexpected tag {record.header.type_tag:#010x}")
    if len(record.payload) != 0x2008:
        raise ArchiveParseError(f"{archive_path.name} entry {entry_id:#010x} has unexpected payload size {len(record.payload)}")

def apply_records(target_root: Path, preview_path: Path) -> None:
    preview_path.parent.mkdir(parents=True, exist_ok=True)

    variant_a = draw_skull_variant("variant_a")
    variant_b = draw_skull_variant("variant_b")
    preview_width, preview_height, preview_rgba = build_preview(variant_a, variant_b)
    write_bmp(preview_path, preview_width, preview_height, preview_rgba)

    payloads = {
        0x4F11005E: build_nstpe_payload(variant_a),
        0x4F11005F: build_nstpe_payload(variant_b),
    }

    for archive_name, entry_id, _variant_name in TARGETS:
        archive_path = target_root / archive_name
        if not archive_path.exists():
            raise FileNotFoundError(f"Archive not found: {archive_path}")

        source = NtDataArchive.from_path(archive_path)
        archive_bytes = build_nt_data_archive(source, {entry_id: payloads[entry_id]})
        backup_path = _write_bytes_with_backup(archive_path, archive_bytes)
        print(f"patched {archive_path} -> entry {entry_id:#010x} ({'backup ' + str(backup_path) if backup_path else 'no backup'})")
        verify_entries(archive_path, entry_id)

    print(f"preview: {preview_path}")

def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Add a brand-new skull emote texture pair for eff 5117.")
    parser.add_argument("--target-root", type=Path, default=DEFAULT_TARGET_ROOT, help="Folder containing NStpeData06.NOS and NStpeData07.NOS")
    parser.add_argument("--preview-out", type=Path, default=DEFAULT_PREVIEW, help="Where to write a BMP preview of the new skull variants")
    return parser.parse_args()

def main() -> int:
    args = parse_args()
    apply_records(args.target_root, args.preview_out)
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
