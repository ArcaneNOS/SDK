#!/usr/bin/env python3
from __future__ import annotations

import argparse
from collections import deque
from pathlib import Path

from PIL import Image, ImageDraw

from emote_archive_tool import LoadedArchive


SCRIPT_DIR = Path(__file__).resolve().parent
SDK_ROOT = SCRIPT_DIR.parent
DEFAULT_REFERENCE = SDK_ROOT / "skull_emote_reference.png"
DEFAULT_TARGETS = (
    Path(r"C:\Nostale\NostaleData\NSipData.NOS"),
    Path(r"C:\Users\Erwann\Documents\client-files\NSipData.NOS"),
)

SKULL_ICON_ID = 9000
BLANK_ICON_ID = 13000
ICON_SIZE = 36
TEMPLATE_ICON_ID = 5973
STOCK_TILE_FILL = (55, 121, 165, 255)
STOCK_TILE_TOP_HIGHLIGHT = (68, 136, 170, 255)
STOCK_TILE_BORDER = (17, 51, 85, 255)


def strip_edge_black_to_alpha(image: Image.Image, threshold: int = 24) -> Image.Image:
    rgba = image.convert("RGBA")
    width, height = rgba.size
    pixels = rgba.load()
    background = [[False] * width for _ in range(height)]
    queue: deque[tuple[int, int]] = deque()

    def is_dark(x: int, y: int) -> bool:
        red, green, blue, alpha = pixels[x, y]
        return alpha > 0 and red <= threshold and green <= threshold and blue <= threshold

    def enqueue(x: int, y: int) -> None:
        if not (0 <= x < width and 0 <= y < height):
            return
        if background[y][x] or not is_dark(x, y):
            return
        background[y][x] = True
        queue.append((x, y))

    for x in range(width):
        enqueue(x, 0)
        enqueue(x, height - 1)
    for y in range(height):
        enqueue(0, y)
        enqueue(width - 1, y)

    while queue:
        x, y = queue.popleft()
        enqueue(x - 1, y)
        enqueue(x + 1, y)
        enqueue(x, y - 1)
        enqueue(x, y + 1)

    for y in range(height):
        for x in range(width):
            if background[y][x]:
                red, green, blue, _alpha = pixels[x, y]
                pixels[x, y] = (red, green, blue, 0)

    return rgba


def build_skull_icon(reference_path: Path) -> Image.Image:
    skull = strip_edge_black_to_alpha(Image.open(reference_path))
    skull = skull.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)

    background = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), STOCK_TILE_FILL)
    draw = ImageDraw.Draw(background)
    draw.rectangle((0, 0, ICON_SIZE - 1, ICON_SIZE - 1), outline=STOCK_TILE_BORDER, width=1)
    draw.line((1, 1, ICON_SIZE - 2, 1), fill=STOCK_TILE_TOP_HIGHLIGHT, width=1)
    draw.line((1, 2, ICON_SIZE - 2, 2), fill=STOCK_TILE_TOP_HIGHLIGHT, width=1)

    background.alpha_composite(skull)
    return background


def build_blank_icon() -> Image.Image:
    return Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))


def patch_archive(path: Path, skull_icon: Image.Image, blank_icon: Image.Image) -> None:
    archive = LoadedArchive(path)
    template_meta = archive.get_loaded_record(TEMPLATE_ICON_ID).meta
    nsip_settings = template_meta.nsip

    archive.upsert_from_image(
        SKULL_ICON_ID,
        skull_icon,
        meta_template=template_meta,
        nsip_settings=nsip_settings,
    )
    archive.upsert_from_image(
        BLANK_ICON_ID,
        blank_icon,
        meta_template=template_meta,
        nsip_settings=nsip_settings,
    )
    archive.save_as(path)
    print(f"patched {path}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Patch Motion-slot NSip icons for the custom skull emote.")
    parser.add_argument("--reference", type=Path, default=DEFAULT_REFERENCE)
    parser.add_argument("targets", nargs="*", type=Path, default=list(DEFAULT_TARGETS))
    args = parser.parse_args()

    if not args.reference.exists():
        raise SystemExit(f"Reference PNG not found: {args.reference}")

    skull_icon = build_skull_icon(args.reference)
    blank_icon = build_blank_icon()

    for path in args.targets:
        if not path.exists():
            print(f"skipped missing {path}")
            continue
        patch_archive(path, skull_icon, blank_icon)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
