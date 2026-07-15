#!/usr/bin/env python3

from __future__ import annotations

import argparse
import os
import struct
import tempfile
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageOps


SPLASH_WIDTH = 624
SPLASH_HEIGHT = 244
SPLASH_BMP_LENGTH = 456_822
SPLASH_MARKER = b"Picture.Data\x0a\x82\xf8\x06\x00\x07TBitmapv\xf8\x06\x00"


def render_splash(image_path: Path) -> bytes:
    with Image.open(image_path) as source:
        normalized = ImageOps.exif_transpose(source)
        resized = normalized.resize(
            (SPLASH_WIDTH, SPLASH_HEIGHT),
            Image.Resampling.LANCZOS,
        ).convert("RGB")
        output = BytesIO()
        resized.save(output, format="BMP")

    bitmap = output.getvalue()
    if len(bitmap) != SPLASH_BMP_LENGTH:
        raise ValueError(
            f"expected a {SPLASH_BMP_LENGTH}-byte splash BMP, got {len(bitmap)} bytes"
        )
    verify_bitmap(bitmap)
    return bitmap


def verify_bitmap(bitmap: bytes) -> None:
    if bitmap[:2] != b"BM":
        raise ValueError("splash payload is not a BMP")
    if len(bitmap) < 54:
        raise ValueError("splash BMP header is truncated")

    pixel_offset = struct.unpack_from("<I", bitmap, 10)[0]
    width = struct.unpack_from("<i", bitmap, 18)[0]
    height = struct.unpack_from("<i", bitmap, 22)[0]
    bits_per_pixel = struct.unpack_from("<H", bitmap, 28)[0]
    if (width, height, bits_per_pixel) != (SPLASH_WIDTH, SPLASH_HEIGHT, 24):
        raise ValueError(
            "unexpected splash BMP format: "
            f"{width}x{height} at {bits_per_pixel} bits per pixel"
        )
    if pixel_offset >= len(bitmap):
        raise ValueError("splash BMP pixel offset is outside the payload")


def patch_module(module: bytes, bitmap: bytes) -> tuple[bytes, int]:
    marker_offset = module.find(SPLASH_MARKER)
    if marker_offset < 0:
        raise ValueError("stock splash marker was not found")
    if module.find(SPLASH_MARKER, marker_offset + 1) >= 0:
        raise ValueError("stock splash marker is not unique")

    bitmap_offset = marker_offset + len(SPLASH_MARKER)
    bitmap_end = bitmap_offset + len(bitmap)
    if bitmap_end > len(module):
        raise ValueError("patched splash would extend past the stock module")

    existing = module[bitmap_offset:bitmap_end]
    if len(existing) != SPLASH_BMP_LENGTH or existing[:2] != b"BM":
        raise ValueError("stock splash marker does not point to the expected BMP payload")

    patched = bytearray(module)
    patched[bitmap_offset:bitmap_end] = bitmap
    return bytes(patched), bitmap_offset


def write_atomic(path: Path, payload: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    handle, temporary_name = tempfile.mkstemp(prefix=f".{path.name}.", dir=path.parent)
    try:
        with os.fdopen(handle, "wb") as temporary:
            temporary.write(payload)
            temporary.flush()
            os.fsync(temporary.fileno())
        os.replace(temporary_name, path)
    except BaseException:
        try:
            os.unlink(temporary_name)
        except FileNotFoundError:
            pass
        raise


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Patch the Arcane artwork into the stock EWSF splash module."
    )
    parser.add_argument("--module", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    module = args.module.read_bytes()
    bitmap = render_splash(args.image)
    patched, bitmap_offset = patch_module(module, bitmap)
    if len(patched) != len(module):
        raise ValueError("patching changed the stock module size")

    write_atomic(args.output, patched)
    written = args.output.read_bytes()
    if written != patched:
        raise ValueError("written stock module did not verify byte-for-byte")

    embedded = written[bitmap_offset : bitmap_offset + SPLASH_BMP_LENGTH]
    verify_bitmap(embedded)
    print(
        f"Patched {args.output} with a "
        f"{SPLASH_WIDTH}x{SPLASH_HEIGHT} Arcane splash ({len(written)} bytes)."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
