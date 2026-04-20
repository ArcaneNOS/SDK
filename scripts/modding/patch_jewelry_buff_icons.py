#!/usr/bin/env python3
from __future__ import annotations

import argparse
import colorsys
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

from emote_archive_tool import LoadedArchive


SCRIPT_DIR = Path(__file__).resolve().parent
OUTPUT_CLIENT_DIR = Path(r"C:\Users\Erwann\Documents\client-files\buff-icons")
OUTPUT_SERVER_DIR = Path(r"C:\Users\Erwann\Documents\server-files\buff-icons")
CLIENT_ARCHIVE = Path(r"C:\Users\Erwann\Documents\client-files\NSipData.NOS")
ARCANE_ARCHIVE = Path(r"C:\Arcane\NostaleData\NSipData.NOS")

ICON_SIZE = 36
TEMPLATE_ICON_ID = 5973

ICON_MAP = {
    15003: ("dragon_crystal_bracelet_buff", 4650),
    15004: ("dragon_crystal_ring_buff", 4649),
    15005: ("white_dragon_necklace_buff", 4644),
    15012: ("steam_band_buff", 4970),
    15013: ("silver_gearwheel_ring_buff", 4975),
    15014: ("silver_gearwheel_necklace_buff", 4979),
}


def clamp(value: int) -> int:
    return max(0, min(255, int(value)))


def average_icon_color(icon: Image.Image) -> tuple[int, int, int]:
    rgba = icon.convert("RGBA")
    pixels = list(rgba.getdata())
    weighted = []
    for red, green, blue, alpha in pixels:
        if alpha < 32:
            continue
        weighted.append((red, green, blue, alpha))
    if not weighted:
        return (120, 150, 200)
    total_alpha = sum(alpha for _r, _g, _b, alpha in weighted)
    red = sum(red * alpha for red, _g, _b, alpha in weighted) / total_alpha
    green = sum(green * alpha for _r, green, _b, alpha in weighted) / total_alpha
    blue = sum(blue * alpha for _r, _g, blue, alpha in weighted) / total_alpha
    return (int(red), int(green), int(blue))


def accent_colors(icon: Image.Image) -> tuple[tuple[int, int, int], tuple[int, int, int]]:
    red, green, blue = average_icon_color(icon)
    hue, sat, val = colorsys.rgb_to_hsv(red / 255.0, green / 255.0, blue / 255.0)
    sat = max(0.35, min(0.85, sat * 1.1))
    bright = max(0.82, min(1.0, val * 1.12))
    glow = colorsys.hsv_to_rgb(hue, sat, bright)
    rim = colorsys.hsv_to_rgb(hue, max(0.18, sat * 0.55), max(0.48, bright * 0.65))
    glow_rgb = tuple(clamp(channel * 255) for channel in glow)
    rim_rgb = tuple(clamp(channel * 255) for channel in rim)
    return glow_rgb, rim_rgb


def build_background(icon: Image.Image) -> Image.Image:
    glow_rgb, rim_rgb = accent_colors(icon)
    tile = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
    draw = ImageDraw.Draw(tile)

    # Dark brushed-metal base.
    draw.rectangle((0, 0, ICON_SIZE - 1, ICON_SIZE - 1), fill=(26, 28, 34, 255))
    draw.rectangle((1, 1, ICON_SIZE - 2, ICON_SIZE - 2), fill=(34, 37, 44, 255))
    draw.rectangle((2, 2, ICON_SIZE - 3, ICON_SIZE - 3), fill=(41, 45, 54, 255))

    # Beveled frame to read cleanly in the buff bar.
    draw.rectangle((0, 0, ICON_SIZE - 1, ICON_SIZE - 1), outline=(12, 14, 18, 255), width=1)
    draw.rectangle((1, 1, ICON_SIZE - 2, ICON_SIZE - 2), outline=(78, 84, 96, 255), width=1)
    draw.line((2, 2, ICON_SIZE - 3, 2), fill=(116, 122, 136, 200), width=1)
    draw.line((2, 2, 2, ICON_SIZE - 3), fill=(108, 114, 128, 170), width=1)
    draw.line((2, ICON_SIZE - 3, ICON_SIZE - 3, ICON_SIZE - 3), fill=(10, 12, 18, 220), width=1)
    draw.line((ICON_SIZE - 3, 2, ICON_SIZE - 3, ICON_SIZE - 3), fill=(8, 10, 16, 220), width=1)

    # Soft tinted glow so transparent areas do not render as blank white blocks.
    glow = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
    glow_draw = ImageDraw.Draw(glow)
    glow_draw.ellipse((5, 5, ICON_SIZE - 6, ICON_SIZE - 6), fill=(*glow_rgb, 78))
    glow = glow.filter(ImageFilter.GaussianBlur(5.5))
    tile.alpha_composite(glow)

    # Subtle center plate and rim tint.
    plate = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
    plate_draw = ImageDraw.Draw(plate)
    plate_draw.rounded_rectangle((4, 4, ICON_SIZE - 5, ICON_SIZE - 5), radius=5, fill=(48, 52, 62, 168), outline=(*rim_rgb, 120), width=1)
    tile.alpha_composite(plate)

    # Tiny diagonal texture to avoid a flat block.
    texture = Image.new("RGBA", (ICON_SIZE, ICON_SIZE), (0, 0, 0, 0))
    texture_draw = ImageDraw.Draw(texture)
    for offset in range(-ICON_SIZE, ICON_SIZE, 4):
        texture_draw.line((offset, 0, offset + ICON_SIZE, ICON_SIZE), fill=(255, 255, 255, 10), width=1)
    texture = texture.filter(ImageFilter.GaussianBlur(0.3))
    tile.alpha_composite(texture)

    return tile


def crop_visible_bounds(icon: Image.Image) -> Image.Image:
    alpha = icon.getchannel("A")
    bbox = alpha.getbbox()
    return icon.crop(bbox) if bbox else icon


def compose_icon(base_icon: Image.Image) -> Image.Image:
    icon = crop_visible_bounds(base_icon.convert("RGBA"))
    background = build_background(icon)

    # Drop shadow for definition on top of the darker plate.
    shadow_mask = icon.getchannel("A")
    shadow = Image.new("RGBA", icon.size, (0, 0, 0, 160))
    shadow.putalpha(shadow_mask)
    shadow = shadow.filter(ImageFilter.GaussianBlur(2.4))

    max_art = 28
    scale = min(max_art / max(1, icon.width), max_art / max(1, icon.height))
    resized_size = (
        max(1, round(icon.width * scale)),
        max(1, round(icon.height * scale)),
    )
    icon = icon.resize(resized_size, Image.Resampling.LANCZOS)
    shadow = shadow.resize(resized_size, Image.Resampling.LANCZOS)

    x = (ICON_SIZE - icon.width) // 2
    y = (ICON_SIZE - icon.height) // 2
    background.alpha_composite(shadow, (x + 1, y + 2))
    background.alpha_composite(icon, (x, y))
    return background


def patch_archive(path: Path, rendered_icons: dict[int, Image.Image]) -> None:
    archive = LoadedArchive(path)
    template_meta = archive.get_loaded_record(TEMPLATE_ICON_ID).meta
    nsip_settings = template_meta.nsip
    for entry_id, image in rendered_icons.items():
        archive.upsert_from_image(
            entry_id,
            image,
            meta_template=template_meta,
            nsip_settings=nsip_settings,
        )
    archive.save_as(path)
    print(f"patched {path}")


def export_icons(rendered_icons: dict[int, Image.Image], output_dir: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    for entry_id, (name, _source_id) in ICON_MAP.items():
        rendered_icons[entry_id].save(output_dir / f"{entry_id}_{name}.png")


def build_icons(source_archive: Path) -> dict[int, Image.Image]:
    archive = LoadedArchive(source_archive)
    rendered: dict[int, Image.Image] = {}
    for target_id, (_name, source_id) in ICON_MAP.items():
        source_image = archive.get_loaded_record(source_id).image
        rendered[target_id] = compose_icon(source_image)
    return rendered


def main() -> int:
    parser = argparse.ArgumentParser(description="Create dark-background buff-only jewelry icons and patch NSipData archives.")
    parser.add_argument("--source-archive", type=Path, default=CLIENT_ARCHIVE)
    parser.add_argument("--client-archive", type=Path, default=CLIENT_ARCHIVE)
    parser.add_argument("--arcane-archive", type=Path, default=ARCANE_ARCHIVE)
    parser.add_argument("--client-output-dir", type=Path, default=OUTPUT_CLIENT_DIR)
    parser.add_argument("--server-output-dir", type=Path, default=OUTPUT_SERVER_DIR)
    args = parser.parse_args()

    rendered_icons = build_icons(args.source_archive)
    export_icons(rendered_icons, args.client_output_dir)
    export_icons(rendered_icons, args.server_output_dir)

    for archive_path in (args.client_archive, args.arcane_archive):
        if archive_path.exists():
            patch_archive(archive_path, rendered_icons)
        else:
            print(f"skipped missing {archive_path}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
