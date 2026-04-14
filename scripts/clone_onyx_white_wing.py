#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import struct
from pathlib import Path
from typing import Any, Optional

try:
    from PIL import Image, ImageChops, ImageFilter, ImageOps
except ImportError as exc:  # pragma: no cover
    raise SystemExit(f"Pillow is required for this tool: {exc}") from exc

try:
    from emote_archive_tool import LoadedArchive
    from nseff_inspector import ArchiveParseError, NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect
except ImportError:  # pragma: no cover
    from scripts.emote_archive_tool import LoadedArchive
    from scripts.nseff_inspector import ArchiveParseError, NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect


DEFAULT_DATA_DIR = Path(r"C:\Nostale\NostaleData")

ONYX_LEVELS_TO_EFFECTS = {
    1: 7146,
    2: 7146,
    3: 7147,
    4: 7147,
    5: 7148,
    6: 7148,
    7: 7149,
    8: 7149,
    9: 7150,
    10: 7150,
    11: 7151,
    12: 7152,
    13: 7153,
    14: 7154,
    15: 7155,
    16: 7155,
    17: 7155,
    18: 7155,
    19: 7155,
    20: 7155,
}

ONYX_EFFECT_IDS = [7146, 7147, 7148, 7149, 7150, 7151, 7152, 7153, 7154, 7155]
BODY_RENDER_KEY = 0x4FB000C6
HELPER_RENDER_KEYS = [0x4F010024, 0x4F010039, 0x4F01012C]


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Clone the stock Onyx wing family into new ids and recolor its body/effect assets "
            "without overwriting the original Onyx entries."
        )
    )
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR, help=f"NosTaleData directory (default: {DEFAULT_DATA_DIR})")
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=None,
        help="Directory where patched archives and manifest will be written (default: Debug/<clone-slug>_clone)",
    )
    parser.add_argument(
        "--clone-slug",
        default="white_onyx",
        help="Filesystem-friendly label used for the output folder and archive/manifest filenames.",
    )
    parser.add_argument("--effect-base", type=int, default=9100, help="First new NSeff id to allocate (10 ids will be reserved)")
    parser.add_argument(
        "--style-id",
        type=int,
        default=100,
        help=(
            "Existing default wing style id to override in the generated AdditionalWings snippet. "
            "The current WingManager hook only remaps styles that already exist in defaultWings."
        ),
    )
    parser.add_argument("--style-name", default="WHITE_ONYX_WING", help="Human-readable label for the generated manifest and snippet comment")
    parser.add_argument(
        "--tone-mode",
        choices=("max", "luma"),
        default="max",
        help="How to derive white intensity from the original pixel (default: max)",
    )
    parser.add_argument(
        "--boost",
        type=float,
        default=1.0,
        help="Brightness multiplier applied after whitening. 1.0 keeps the original intensity envelope.",
    )
    parser.add_argument(
        "--white-floor",
        type=int,
        default=192,
        help="Minimum RGB value for non-transparent white recoloring. Higher values make the wings much whiter.",
    )
    parser.add_argument("--tint-r", type=int, default=255, help="Final tint red channel for white recoloring.")
    parser.add_argument("--tint-g", type=int, default=255, help="Final tint green channel for white recoloring.")
    parser.add_argument("--tint-b", type=int, default=255, help="Final tint blue channel for white recoloring.")
    parser.add_argument(
        "--body-alpha-boost",
        type=float,
        default=1.0,
        help="Alpha multiplier for non-helper body tint tracks (fixup_84). Lower values reduce in-game flashiness.",
    )
    parser.add_argument(
        "--metallic-strength",
        type=float,
        default=0.0,
        help="Extra specular highlight pass strength. Use around 0.35-0.65 for metallic silver/white.",
    )
    parser.add_argument(
        "--sparkle-boost",
        type=float,
        default=1.15,
        help="Brightness multiplier for helper sparkle textures/tints. Higher values make the glint layers pop more.",
    )
    parser.add_argument(
        "--sparkle-white-floor",
        type=int,
        default=228,
        help="Minimum RGB value for helper sparkle layers.",
    )
    parser.add_argument("--sparkle-tint-r", type=int, default=255, help="Helper sparkle tint red channel.")
    parser.add_argument("--sparkle-tint-g", type=int, default=255, help="Helper sparkle tint green channel.")
    parser.add_argument("--sparkle-tint-b", type=int, default=255, help="Helper sparkle tint blue channel.")
    parser.add_argument(
        "--sparkle-alpha-boost",
        type=float,
        default=1.0,
        help="Alpha multiplier for helper sparkle tint tracks.",
    )
    parser.add_argument(
        "--sparkle-glow-strength",
        type=float,
        default=0.0,
        help="Extra bloom/glow strength for helper sparkle textures.",
    )
    parser.add_argument(
        "--ice-edge-strength",
        type=float,
        default=0.0,
        help="Extra cyan-white rim glow on body wing textures.",
    )
    parser.add_argument(
        "--ice-sparkle-strength",
        type=float,
        default=0.0,
        help="Tiny frost sparkle pass applied directly on body wing textures.",
    )
    parser.add_argument("--ice-tint-r", type=int, default=190, help="Body sparkle/glow red channel.")
    parser.add_argument("--ice-tint-g", type=int, default=255, help="Body sparkle/glow green channel.")
    parser.add_argument("--ice-tint-b", type=int, default=246, help="Body sparkle/glow blue channel.")
    parser.add_argument(
        "--body-shadow-lift",
        type=float,
        default=0.0,
        help="Brightens darker body regions toward the body tint without adding bloom.",
    )
    parser.add_argument(
        "--drop-helper-effects",
        action="store_true",
        help="Remove helper overlay children from the cloned effects entirely. Useful when the animated Onyx overlay is too flashy.",
    )
    parser.add_argument(
        "--clone-special-one",
        action="store_true",
        help=(
            "Deprecated compatibility flag. The corrected body clone path no longer relies on the old NSmp/NSpp helper theory."
        ),
    )
    return parser.parse_args()


def sanitize_clone_slug(raw_value: str) -> str:
    slug = "".join(char if (char.isalnum() or char in ("_", "-")) else "_" for char in raw_value.strip().lower())
    return slug or "onyx_clone"


def whiten_value(red: int, green: int, blue: int, *, tone_mode: str, boost: float, white_floor: int) -> int:
    if tone_mode == "luma":
        base = int(round(0.2126 * red + 0.7152 * green + 0.0722 * blue))
    else:
        base = max(red, green, blue)
    boosted = max(0, min(255, int(round(base * boost))))
    floor = max(0, min(255, white_floor))
    if floor == 0:
        return boosted
    return floor + (boosted * (255 - floor) // 255)


def tint_channel(intensity: int, tint_value: int) -> int:
    return max(0, min(255, intensity * max(0, min(255, tint_value)) // 255))


def boost_alpha(alpha: int, alpha_boost: float) -> int:
    return max(0, min(255, int(round(alpha * max(alpha_boost, 0.0)))))


def _build_directional_sheen_mask(size: tuple[int, int]) -> Image.Image:
    width, height = size
    mask = Image.new("L", size)
    pixels = mask.load()
    width_denom = max(width - 1, 1)
    height_denom = max(height - 1, 1)
    for y_pos in range(height):
        norm_y = y_pos / height_denom
        for x_pos in range(width):
            norm_x = x_pos / width_denom
            primary = 1.0 - abs((norm_x * 0.88 + (1.0 - norm_y) * 0.62) - 0.70) / 0.28
            secondary = 1.0 - abs((norm_x * 0.46 + norm_y * 0.54) - 0.38) / 0.52
            value = max(0.0, primary) * max(0.0, secondary)
            pixels[x_pos, y_pos] = int(round(max(0.0, min(1.0, value)) * 255))
    return mask


def apply_metallic_finish(
    original: Image.Image,
    recolored: Image.Image,
    *,
    metallic_strength: float,
) -> Image.Image:
    if metallic_strength <= 0:
        return recolored

    src = original.convert("RGBA")
    base = recolored.convert("RGBA")
    alpha = src.getchannel("A")
    gray = src.convert("L")

    bright_regions = Image.eval(
        gray,
        lambda value: max(0, min(255, int((max(0, value - 92) / 163.0) * 255))),
    )
    detail_edges = gray.filter(ImageFilter.FIND_EDGES).filter(ImageFilter.GaussianBlur(0.8))
    directional = _build_directional_sheen_mask(src.size)
    specular = ImageChops.multiply(bright_regions, directional)
    combined = ImageChops.lighter(detail_edges, specular)
    combined = ImageOps.autocontrast(combined).filter(ImageFilter.GaussianBlur(0.6))
    combined = ImageChops.multiply(combined, alpha)
    soft_mask = Image.eval(
        combined,
        lambda value: max(0, min(255, int(value * metallic_strength * 0.95))),
    )
    hard_mask = Image.eval(
        combined,
        lambda value: 0
        if value < 144
        else max(0, min(255, int((((value - 144) / 111.0) ** 1.2) * 255 * metallic_strength * 1.55))),
    ).filter(ImageFilter.GaussianBlur(0.35))

    screened = ImageChops.screen(base, Image.new("RGBA", src.size, (248, 250, 255, 255)))
    base = Image.composite(screened, base, soft_mask)
    glint_highlight = Image.new("RGBA", src.size, (255, 255, 255, 0))
    glint_highlight.putalpha(hard_mask)
    base.alpha_composite(glint_highlight)
    return base


def apply_sparkle_glow(
    original: Image.Image,
    recolored: Image.Image,
    *,
    glow_strength: float,
    glow_rgb: tuple[int, int, int],
) -> Image.Image:
    if glow_strength <= 0:
        return recolored

    src = original.convert("RGBA")
    base = recolored.convert("RGBA")
    alpha = src.getchannel("A")
    gray = src.convert("L")

    bloom_mask = ImageChops.screen(gray, alpha).filter(ImageFilter.GaussianBlur(2.2))
    bloom_mask = Image.eval(
        bloom_mask,
        lambda value: max(0, min(255, int(value * glow_strength))),
    )
    core_mask = gray.filter(ImageFilter.GaussianBlur(0.45))
    core_mask = Image.eval(
        core_mask,
        lambda value: 0 if value < 148 else max(0, min(255, int((((value - 148) / 107.0) ** 1.15) * 255 * glow_strength))),
    )
    bloom = Image.new("RGBA", src.size, (*glow_rgb, 0))
    bloom.putalpha(bloom_mask)
    core = Image.new("RGBA", src.size, (255, 255, 255, 0))
    core.putalpha(core_mask)
    base.alpha_composite(bloom)
    base.alpha_composite(core)
    return base


def recolor_image_to_white(
    image: Image.Image,
    *,
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    metallic_strength: float,
) -> Image.Image:
    src = image.convert("RGBA")
    raw = bytearray(src.tobytes())
    for index in range(0, len(raw), 4):
        alpha = raw[index + 3]
        if alpha == 0:
            continue
        white = whiten_value(
            raw[index + 0],
            raw[index + 1],
            raw[index + 2],
            tone_mode=tone_mode,
            boost=boost,
            white_floor=white_floor,
        )
        raw[index + 0] = tint_channel(white, tint_rgb[0])
        raw[index + 1] = tint_channel(white, tint_rgb[1])
        raw[index + 2] = tint_channel(white, tint_rgb[2])
    recolored = Image.frombytes("RGBA", src.size, bytes(raw))
    return apply_metallic_finish(src, recolored, metallic_strength=metallic_strength)


def recolor_helper_image(
    image: Image.Image,
    *,
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    metallic_strength: float,
    glow_strength: float,
) -> Image.Image:
    recolored = recolor_image_to_white(
        image,
        tone_mode=tone_mode,
        boost=boost,
        white_floor=white_floor,
        tint_rgb=tint_rgb,
        metallic_strength=metallic_strength,
    )
    return apply_sparkle_glow(
        image,
        recolored,
        glow_strength=glow_strength,
        glow_rgb=tint_rgb,
    )


def apply_body_shadow_lift(
    original: Image.Image,
    recolored: Image.Image,
    *,
    lift_strength: float,
    lift_rgb: tuple[int, int, int],
) -> Image.Image:
    if lift_strength <= 0:
        return recolored

    src = original.convert("RGBA")
    base = recolored.convert("RGBA")
    alpha = src.getchannel("A")
    gray = src.convert("L")

    dark_mask = Image.eval(
        gray,
        lambda value: 0
        if value >= 176
        else max(0, min(255, int((((176 - value) / 176.0) ** 0.9) * 255 * lift_strength))),
    ).filter(ImageFilter.GaussianBlur(0.9))
    dark_mask = ImageChops.multiply(dark_mask, alpha)

    screened = ImageChops.screen(base, Image.new("RGBA", src.size, (*lift_rgb, 255)))
    return Image.composite(screened, base, dark_mask)


def apply_icy_body_finish(
    original: Image.Image,
    recolored: Image.Image,
    *,
    edge_strength: float,
    sparkle_strength: float,
    ice_tint_rgb: tuple[int, int, int],
) -> Image.Image:
    if edge_strength <= 0 and sparkle_strength <= 0:
        return recolored

    src = original.convert("RGBA")
    base = recolored.convert("RGBA")
    alpha = src.getchannel("A")
    gray = src.convert("L")

    if edge_strength > 0:
        outer = alpha.filter(ImageFilter.MaxFilter(5))
        inner = alpha.filter(ImageFilter.MinFilter(5))
        rim_mask = ImageChops.subtract(outer, inner).filter(ImageFilter.GaussianBlur(0.8))
        wing_lift = Image.eval(
            gray,
            lambda value: 0 if value < 96 else max(0, min(255, int((((value - 96) / 159.0) ** 1.1) * 196 * edge_strength))),
        ).filter(ImageFilter.GaussianBlur(1.2))
        rim_mask = ImageChops.lighter(rim_mask, wing_lift)
        rim_mask = Image.eval(
            rim_mask,
            lambda value: max(0, min(255, int(value * edge_strength * 1.1))),
        )
        rim = Image.new("RGBA", src.size, (*ice_tint_rgb, 0))
        rim.putalpha(rim_mask)
        base.alpha_composite(rim)

    if sparkle_strength > 0:
        width, height = src.size
        spark = Image.new("L", src.size)
        spark_pixels = spark.load()
        alpha_pixels = alpha.load()
        gray_pixels = gray.load()
        threshold = max(232, min(252, int(round(252 - sparkle_strength * 20))))
        for y_pos in range(height):
            for x_pos in range(width):
                alpha_value = alpha_pixels[x_pos, y_pos]
                if alpha_value < 28:
                    continue
                gray_value = gray_pixels[x_pos, y_pos]
                if gray_value < 88:
                    continue
                hashed = (
                    (x_pos * 73856093)
                    ^ (y_pos * 19349663)
                    ^ ((x_pos + 11) * (y_pos + 17) * 83492791)
                ) & 0xFF
                if hashed < threshold:
                    continue
                intensity = min(255, int((hashed - threshold) * 18 * sparkle_strength))
                spark_pixels[x_pos, y_pos] = intensity

        soft_spark = spark.filter(ImageFilter.GaussianBlur(1.1))
        soft_spark = Image.eval(
            soft_spark,
            lambda value: max(0, min(255, int(value * 1.35))),
        )
        soft_layer = Image.new("RGBA", src.size, (*ice_tint_rgb, 0))
        soft_layer.putalpha(soft_spark)
        base.alpha_composite(soft_layer)

        hard_layer = Image.new("RGBA", src.size, (255, 255, 255, 0))
        hard_layer.putalpha(spark)
        base.alpha_composite(hard_layer)

    return base


def recolor_body_image(
    image: Image.Image,
    *,
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    metallic_strength: float,
    body_shadow_lift: float,
    ice_edge_strength: float,
    ice_sparkle_strength: float,
    ice_tint_rgb: tuple[int, int, int],
) -> Image.Image:
    recolored = recolor_image_to_white(
        image,
        tone_mode=tone_mode,
        boost=boost,
        white_floor=white_floor,
        tint_rgb=tint_rgb,
        metallic_strength=metallic_strength,
    )
    recolored = apply_body_shadow_lift(
        image,
        recolored,
        lift_strength=body_shadow_lift,
        lift_rgb=tint_rgb,
    )
    return apply_icy_body_finish(
        image,
        recolored,
        edge_strength=ice_edge_strength,
        sparkle_strength=ice_sparkle_strength,
        ice_tint_rgb=ice_tint_rgb,
    )


def next_free_id(existing: set[int], *, start: int = 0) -> int:
    candidate = max(start, 0)
    while candidate in existing:
        candidate += 1
    existing.add(candidate)
    return candidate


def next_free_id_with_mod(existing_sets: list[set[int]], *, start: int, modulo: int, remainder: int) -> int:
    candidate = max(start, 0)
    delta = (remainder - (candidate % modulo)) % modulo
    candidate += delta
    while any(candidate in ids for ids in existing_sets):
        candidate += modulo
    for ids in existing_sets:
        ids.add(candidate)
    return candidate


def load_nt_archive(path: Path) -> NtDataArchive:
    if not path.exists():
        raise ArchiveParseError(f"Missing archive: {path}")
    return NtDataArchive.from_path(path)


def render_key_archive_index(render_key: int) -> int:
    return render_key % 8


def texture_archive_path(data_dir: Path, render_key: int) -> Path:
    return data_dir / f"NStpeData{render_key_archive_index(render_key):02d}.NOS"


def recolor_argb_u32_to_white(
    value: int,
    *,
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    alpha_boost: float = 1.0,
) -> int:
    alpha = (value >> 24) & 0xFF
    red = (value >> 16) & 0xFF
    green = (value >> 8) & 0xFF
    blue = value & 0xFF
    white = whiten_value(red, green, blue, tone_mode=tone_mode, boost=boost, white_floor=white_floor)
    tinted_red = tint_channel(white, tint_rgb[0])
    tinted_green = tint_channel(white, tint_rgb[1])
    tinted_blue = tint_channel(white, tint_rgb[2])
    return (boost_alpha(alpha, alpha_boost) << 24) | (tinted_red << 16) | (tinted_green << 8) | tinted_blue


def patch_fixup_single_u32_values(
    child: dict[str, Any],
    fixup_key: str,
    transform,
) -> list[tuple[int, int]]:
    changed: list[tuple[int, int]] = []
    for segment in child[fixup_key]["segments"]:
        if segment["count"] == 0:
            continue
        data = bytearray(bytes.fromhex(segment["data_bytes_hex"]))
        for offset in range(0, len(data), 4):
            original = struct.unpack_from("<I", data, offset)[0]
            updated = transform(original)
            struct.pack_into("<I", data, offset, updated)
            changed.append((original, updated))
        segment["data_bytes_hex"] = data.hex(" ", 1)
    return changed


def collect_body_fixup_texture_keys(
    *,
    effect_archive: NtDataArchive,
    effect_ids: list[int],
) -> set[int]:
    keys: set[int] = set()
    for effect_id in effect_ids:
        effect = decode_nseff_effect(effect_archive.get_record(effect_id), export=True)
        for child in effect["children"]:
            if child["raw_u32_10"] != BODY_RENDER_KEY:
                continue
            for segment in child["fixup_90"]["segments"]:
                if segment["count"] == 0:
                    continue
                data = bytes.fromhex(segment["data_bytes_hex"])
                for offset in range(0, len(data), 4):
                    value = struct.unpack_from("<I", data, offset)[0]
                    if value not in (0, 0xFFFFFFFF):
                        keys.add(value)
    return keys


def duplicate_texture_keys(
    *,
    data_dir: Path,
    source_keys: list[int],
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    metallic_strength: float,
    body_shadow_lift: float,
    ice_edge_strength: float,
    ice_sparkle_strength: float,
    ice_tint_rgb: tuple[int, int, int],
    loaded_texture_archives: dict[Path, LoadedArchive],
    texture_used_ids_by_path: dict[Path, set[int]],
) -> tuple[dict[int, int], dict[int, dict[str, Any]]]:
    mapping: dict[int, int] = {}
    details: dict[int, dict[str, Any]] = {}

    for source_key in source_keys:
        texture_path = texture_archive_path(data_dir, source_key)
        texture_archive = loaded_texture_archives.get(texture_path)
        if texture_archive is None:
            texture_archive = LoadedArchive(texture_path)
            loaded_texture_archives[texture_path] = texture_archive
        texture_used_ids = texture_used_ids_by_path.setdefault(
            texture_path,
            {entry.id for entry in texture_archive.archive.entries},
        )
        start = max(texture_used_ids, default=source_key) + 1
        new_key = next_free_id_with_mod(
            [texture_used_ids],
            start=start,
            modulo=8,
            remainder=source_key % 8,
        )

        loaded = texture_archive.get_loaded_record(source_key)
        recolored = recolor_body_image(
            loaded.image,
            tone_mode=tone_mode,
            boost=boost,
            white_floor=white_floor,
            tint_rgb=tint_rgb,
            metallic_strength=metallic_strength,
            body_shadow_lift=body_shadow_lift,
            ice_edge_strength=ice_edge_strength,
            ice_sparkle_strength=ice_sparkle_strength,
            ice_tint_rgb=ice_tint_rgb,
        )
        texture_archive.upsert_from_image(
            new_key,
            recolored,
            meta_template=loaded.meta,
            compression_flag=loaded.meta.compression_flag,
            type_tag=loaded.meta.type_tag,
            nstpu_settings=loaded.meta.nstpu,
        )

        mapping[source_key] = new_key
        details[source_key] = {
            "texture_archive": texture_path.name,
            "source_texture_id": source_key,
            "new_texture_id": new_key,
        }

    return mapping, details


def duplicate_helper_render_keys(
    *,
    data_dir: Path,
    nstge_archive: NtDataArchive,
    helper_keys: list[int],
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    metallic_strength: float,
    sparkle_boost: float,
    sparkle_white_floor: int,
    sparkle_tint_rgb: tuple[int, int, int],
    sparkle_glow_strength: float,
    loaded_texture_archives: dict[Path, LoadedArchive],
    texture_used_ids_by_path: dict[Path, set[int]],
) -> tuple[dict[int, int], dict[int, bytes], dict[int, dict[str, Any]]]:
    nstge_used_ids = {entry.id for entry in nstge_archive.entries}
    replacements: dict[int, bytes] = {}
    mapping: dict[int, int] = {}
    render_details: dict[int, dict[str, Any]] = {}

    for source_key in helper_keys:
        texture_path = texture_archive_path(data_dir, source_key)
        texture_archive = loaded_texture_archives.get(texture_path)
        if texture_archive is None:
            texture_archive = LoadedArchive(texture_path)
            loaded_texture_archives[texture_path] = texture_archive
        texture_used_ids = texture_used_ids_by_path.setdefault(
            texture_path,
            {entry.id for entry in texture_archive.archive.entries},
        )
        start = max(max(nstge_used_ids, default=source_key), max(texture_used_ids, default=source_key)) + 1
        new_key = next_free_id_with_mod(
            [nstge_used_ids, texture_used_ids],
            start=start,
            modulo=8,
            remainder=source_key % 8,
        )

        loaded = texture_archive.get_loaded_record(source_key)
        recolored = recolor_helper_image(
            loaded.image,
            tone_mode=tone_mode,
            boost=sparkle_boost,
            white_floor=sparkle_white_floor,
            tint_rgb=sparkle_tint_rgb,
            metallic_strength=metallic_strength,
            glow_strength=sparkle_glow_strength,
        )
        texture_archive.upsert_from_image(
            new_key,
            recolored,
            meta_template=loaded.meta,
            compression_flag=loaded.meta.compression_flag,
            type_tag=loaded.meta.type_tag,
            nstpu_settings=loaded.meta.nstpu,
        )
        replacements[new_key] = nstge_archive.get_record(source_key).payload
        mapping[source_key] = new_key
        render_details[source_key] = {
            "source_geometry_id": source_key,
            "new_geometry_id": new_key,
            "texture_archive": texture_path.name,
            "source_texture_id": source_key,
            "new_texture_id": new_key,
        }

    return mapping, replacements, render_details


def clone_effect_family(
    *,
    effect_archive: NtDataArchive,
    effect_ids: list[int],
    effect_base: int,
    helper_render_map: dict[int, int],
    body_texture_map: dict[int, int],
    tone_mode: str,
    boost: float,
    white_floor: int,
    tint_rgb: tuple[int, int, int],
    body_alpha_boost: float,
    sparkle_boost: float,
    sparkle_white_floor: int,
    sparkle_tint_rgb: tuple[int, int, int],
    sparkle_alpha_boost: float,
    drop_helper_effects: bool,
) -> tuple[dict[int, int], dict[int, bytes], list[dict[str, Any]]]:
    used_effect_ids = {entry.id for entry in effect_archive.entries}
    effect_mapping: dict[int, int] = {}
    replacements: dict[int, bytes] = {}
    effect_summaries: list[dict[str, Any]] = []
    next_candidate = effect_base
    helper_render_keys_all = set(helper_render_map.keys()) | set(helper_render_map.values())

    for source_effect_id in effect_ids:
        source_record = effect_archive.get_record(source_effect_id)
        effect = decode_nseff_effect(source_record, export=True)
        patched = copy.deepcopy(effect)
        if drop_helper_effects:
            patched["children"] = [
                child for child in patched["children"]
                if child["raw_u32_10"] not in helper_render_keys_all
            ]

        for child in patched["children"]:
            render_key = child["raw_u32_10"]
            if render_key in helper_render_map:
                patch_child_prefix_u32(child, 0x10, helper_render_map[render_key])
            if render_key == BODY_RENDER_KEY:
                patch_fixup_single_u32_values(
                    child,
                    "fixup_90",
                    lambda value: body_texture_map.get(value, value),
                )
            if render_key in helper_render_map:
                patch_fixup_single_u32_values(
                    child,
                    "fixup_84",
                    lambda value: recolor_argb_u32_to_white(
                        value,
                        tone_mode=tone_mode,
                        boost=sparkle_boost,
                        white_floor=sparkle_white_floor,
                        tint_rgb=sparkle_tint_rgb,
                        alpha_boost=sparkle_alpha_boost,
                    ),
                )
            else:
                patch_fixup_single_u32_values(
                    child,
                    "fixup_84",
                    lambda value: recolor_argb_u32_to_white(
                        value,
                        tone_mode=tone_mode,
                        boost=boost,
                        white_floor=white_floor,
                        tint_rgb=tint_rgb,
                        alpha_boost=body_alpha_boost,
                    ),
                )

        new_effect_id = next_free_id(used_effect_ids, start=next_candidate)
        next_candidate = new_effect_id + 1
        effect_mapping[source_effect_id] = new_effect_id
        replacements[new_effect_id] = encode_nseff_effect(patched, target_id=new_effect_id)

        effect_summaries.append(
            {
                "source_effect_id": source_effect_id,
                "new_effect_id": new_effect_id,
                "body_child_fixup90_keys": [
                    {
                        "index": child["index"],
                        "fixup_90_values": [
                            struct.unpack_from("<I", bytes.fromhex(seg["data_bytes_hex"]), offset)[0]
                            for seg in child["fixup_90"]["segments"]
                            if seg["count"] > 0
                            for offset in range(0, len(bytes.fromhex(seg["data_bytes_hex"])), 4)
                        ],
                        "start_tick_offset_50": child["start_tick_offset_50"],
                    }
                    for child in patched["children"]
                    if child["raw_u32_10"] == BODY_RENDER_KEY
                ],
                "helper_render_keys": sorted(
                    {
                        child["raw_u32_10"]
                        for child in patched["children"]
                        if child["raw_u32_10"] in set(helper_render_map.values())
                    }
                ),
            }
        )

    return effect_mapping, replacements, effect_summaries


def build_level_mapping(effect_mapping: dict[int, int]) -> dict[int, int]:
    return {level: effect_mapping[source_effect] for level, source_effect in ONYX_LEVELS_TO_EFFECTS.items()}


def patch_child_prefix_u32(child: dict[str, Any], offset: int, value: int) -> None:
    prefix = bytearray(bytes.fromhex(child["raw_prefix_hex"]))
    struct.pack_into("<I", prefix, offset, value)
    child["raw_prefix_hex"] = prefix.hex(" ", 1)
    if offset == 0x08:
        child["raw_u32_08"] = value
    elif offset == 0x0C:
        child["raw_u32_0c"] = value
    elif offset == 0x10:
        child["raw_u32_10"] = value
        child["selector_u16_10"] = value & 0xFFFF
        child["u8_12"] = (value >> 16) & 0xFF
        child["u8_13"] = (value >> 24) & 0xFF


def build_cpp_snippet(style_name: str, style_id: int, level_mapping: dict[int, int]) -> str:
    lines = [
        f"// {style_name}",
        "// IMPORTANT: use an existing style slot from DefaultWing.h here.",
        f"// The current hook remaps already-resolved stock ids, so a brand-new style id will not display without deeper client work.",
        "",
        ".AdditionalWings = wingsMap",
        "{",
        f"    {{ {style_id}, levelToId",
        "        {",
    ]
    for level in range(1, 21):
        lines.append(f"            {{ {level}, {level_mapping[level]} }},")
    lines.extend(
        [
            "        }",
            "    },",
            "},",
        ]
    )
    return "\n".join(lines)


def write_json(path: Path, payload: Any) -> None:
    path.write_text(json.dumps(payload, indent=2), encoding="utf-8")


def decode_fixup_single_u32_values(fixup: dict[str, Any]) -> list[int]:
    values: list[int] = []
    for segment in fixup["segments"]:
        if segment["count"] == 0:
            continue
        data = bytes.fromhex(segment["data_bytes_hex"])
        for offset in range(0, len(data), 4):
            values.append(struct.unpack_from("<I", data, offset)[0])
    return values


def verify_effect_mapping(
    output_effect_archive: Path,
    expected_effects: dict[int, int],
    helper_render_map: dict[int, int],
    expected_helper_effect_ids: set[int],
    body_texture_map: dict[int, int],
) -> list[str]:
    archive = NtDataArchive.from_path(output_effect_archive)
    helper_targets = set(helper_render_map.values())
    body_targets = set(body_texture_map.values())
    errors: list[str] = []

    for source_effect_id, new_effect_id in expected_effects.items():
        try:
            record = archive.get_record(new_effect_id)
        except KeyError:
            errors.append(f"Missing cloned effect {new_effect_id} for source {source_effect_id}")
            continue
        decoded = decode_nseff_effect(record, export=True)
        if decoded["effect_id"] != new_effect_id:
            errors.append(f"Effect {new_effect_id} reloaded with mismatched header id {decoded['effect_id']}")
        helper_hits = [child["raw_u32_10"] for child in decoded["children"] if child["raw_u32_10"] in helper_targets]
        if new_effect_id in expected_helper_effect_ids and not helper_hits:
            errors.append(f"Effect {new_effect_id} lost its helper render keys after cloning")
        body_hits = [
            value
            for child in decoded["children"]
            if child["raw_u32_10"] == BODY_RENDER_KEY
            for value in decode_fixup_single_u32_values(child["fixup_90"])
            if value in body_targets
        ]
        if not body_hits:
            errors.append(f"Effect {new_effect_id} does not reference any cloned body fixup_90 texture ids")

    return errors


def main() -> int:
    args = parse_args()
    data_dir = args.data_dir
    clone_slug = sanitize_clone_slug(args.clone_slug)
    output_dir = args.output_dir if args.output_dir is not None else Path("Debug") / f"{clone_slug}_clone"
    output_dir.mkdir(parents=True, exist_ok=True)
    tint_rgb = (args.tint_r, args.tint_g, args.tint_b)
    sparkle_tint_rgb = (args.sparkle_tint_r, args.sparkle_tint_g, args.sparkle_tint_b)
    ice_tint_rgb = (args.ice_tint_r, args.ice_tint_g, args.ice_tint_b)

    nseff_path = data_dir / "NSeffData.NOS"
    nstge_path = data_dir / "NStgeData.NOS"

    effect_archive = load_nt_archive(nseff_path)
    nstge_archive = load_nt_archive(nstge_path)
    loaded_texture_archives: dict[Path, LoadedArchive] = {}
    texture_used_ids_by_path: dict[Path, set[int]] = {}

    helper_render_map, nstge_replacements, helper_details = duplicate_helper_render_keys(
        data_dir=data_dir,
        nstge_archive=nstge_archive,
        helper_keys=HELPER_RENDER_KEYS,
        tone_mode=args.tone_mode,
        boost=args.boost,
        white_floor=args.white_floor,
        tint_rgb=tint_rgb,
        metallic_strength=args.metallic_strength,
        sparkle_boost=args.sparkle_boost,
        sparkle_white_floor=args.sparkle_white_floor,
        sparkle_tint_rgb=sparkle_tint_rgb,
        sparkle_glow_strength=args.sparkle_glow_strength,
        loaded_texture_archives=loaded_texture_archives,
        texture_used_ids_by_path=texture_used_ids_by_path,
    )

    body_source_keys = sorted(collect_body_fixup_texture_keys(effect_archive=effect_archive, effect_ids=ONYX_EFFECT_IDS))
    body_texture_map, body_texture_details = duplicate_texture_keys(
        data_dir=data_dir,
        source_keys=body_source_keys,
        tone_mode=args.tone_mode,
        boost=args.boost,
        white_floor=args.white_floor,
        tint_rgb=tint_rgb,
        metallic_strength=args.metallic_strength,
        body_shadow_lift=args.body_shadow_lift,
        ice_edge_strength=args.ice_edge_strength,
        ice_sparkle_strength=args.ice_sparkle_strength,
        ice_tint_rgb=ice_tint_rgb,
        loaded_texture_archives=loaded_texture_archives,
        texture_used_ids_by_path=texture_used_ids_by_path,
    )

    effect_mapping, effect_replacements, effect_summaries = clone_effect_family(
        effect_archive=effect_archive,
        effect_ids=ONYX_EFFECT_IDS,
        effect_base=args.effect_base,
        helper_render_map=helper_render_map,
        body_texture_map=body_texture_map,
        tone_mode=args.tone_mode,
        boost=args.boost,
        white_floor=args.white_floor,
        tint_rgb=tint_rgb,
        body_alpha_boost=args.body_alpha_boost,
        sparkle_boost=args.sparkle_boost,
        sparkle_white_floor=args.sparkle_white_floor,
        sparkle_tint_rgb=sparkle_tint_rgb,
        sparkle_alpha_boost=args.sparkle_alpha_boost,
        drop_helper_effects=args.drop_helper_effects,
    )

    nstge_type_tag = nstge_archive.get_record(BODY_RENDER_KEY).header.type_tag
    nseff_type_tag = effect_archive.get_record(ONYX_EFFECT_IDS[0]).header.type_tag

    nstge_output = output_dir / f"NStgeData.{clone_slug}.NOS"
    nseff_output = output_dir / f"NSeffData.{clone_slug}.NOS"

    nstge_output.write_bytes(build_nt_data_archive(nstge_archive, nstge_replacements, type_tag=nstge_type_tag))
    for archive_path, archive in loaded_texture_archives.items():
        archive.save_as(output_dir / f"{archive_path.stem}.{clone_slug}{archive_path.suffix}")
    nseff_output.write_bytes(build_nt_data_archive(effect_archive, effect_replacements, type_tag=nseff_type_tag))

    level_mapping = build_level_mapping(effect_mapping)
    cpp_snippet = build_cpp_snippet(args.style_name, args.style_id, level_mapping)
    snippet_path = output_dir / "wing_config_snippet.txt"
    snippet_path.write_text(cpp_snippet, encoding="utf-8")
    manifest_path = output_dir / f"{clone_slug}_manifest.json"

    expected_helper_effect_ids = {
        row["new_effect_id"]
        for row in effect_summaries
        if row["helper_render_keys"]
    }
    verification_errors = verify_effect_mapping(
        nseff_output,
        effect_mapping,
        helper_render_map,
        expected_helper_effect_ids,
        body_texture_map,
    )

    manifest = {
        "source_family": "ONYX_WING",
        "clone_family": args.style_name,
        "style_id": args.style_id,
        "tone_mode": args.tone_mode,
        "boost": args.boost,
        "white_floor": args.white_floor,
        "tint_rgb": list(tint_rgb),
        "body_alpha_boost": args.body_alpha_boost,
        "metallic_strength": args.metallic_strength,
        "body_shadow_lift": args.body_shadow_lift,
        "ice_edge_strength": args.ice_edge_strength,
        "ice_sparkle_strength": args.ice_sparkle_strength,
        "ice_tint_rgb": list(ice_tint_rgb),
        "sparkle_boost": args.sparkle_boost,
        "sparkle_white_floor": args.sparkle_white_floor,
        "sparkle_tint_rgb": list(sparkle_tint_rgb),
        "sparkle_alpha_boost": args.sparkle_alpha_boost,
        "sparkle_glow_strength": args.sparkle_glow_strength,
        "drop_helper_effects": args.drop_helper_effects,
        "clone_special_one": args.clone_special_one,
        "archives": {
            "input": {
                "NSeffData.NOS": str(nseff_path),
                "NStgeData.NOS": str(nstge_path),
                **{path.name: str(path) for path in sorted(loaded_texture_archives)},
            },
            "output": {
                nseff_output.name: str(nseff_output),
                nstge_output.name: str(nstge_output),
                **{
                    f"{path.stem}.{clone_slug}{path.suffix}": str(output_dir / f"{path.stem}.{clone_slug}{path.suffix}")
                    for path in sorted(loaded_texture_archives)
                },
            },
        },
        "body_render_key": {
            "shared_geometry_key": BODY_RENDER_KEY,
            "shared_geometry_key_hex": f"0x{BODY_RENDER_KEY:08X}",
            "body_fixup90_texture_map": body_texture_map,
            "body_fixup90_texture_details": body_texture_details,
            "note": (
                "The corrected Onyx body path keeps the stock geometry render key and swaps the fixup_90 NStpe texture ids "
                "used by selector 198. The old NSmp/NSpp bank theory was a false lead."
            ),
        },
        "helper_render_keys": {
            "map": helper_render_map,
            "details": helper_details,
        },
        "effects": {
            "source_to_new": effect_mapping,
            "levels_to_new_effects": level_mapping,
            "summaries": effect_summaries,
        },
        "generated_files": {
            "manifest": str(manifest_path),
            "wing_config_snippet": str(snippet_path),
        },
        "verification_errors": verification_errors,
        "notes": [
            "These patched archives add new entries and do not overwrite the original Onyx ids.",
            "To make the client use this new wing family, merge the new entries into your deployed archives and map a style slot to the cloned effect ids.",
            "With the current WingManager hook, that style slot must already exist in defaultWings.",
            "Helper render keys must exist in both NStgeData.NOS and the matching NStpeDataXX.NOS archive under the same integer id.",
            "The main Onyx body colors come from fixup_90 texture keys plus fixup_84 tint tracks on BODY_RENDER_KEY children.",
            "clone_special_one is now ignored and only kept so old command lines still run.",
        ],
    }

    write_json(manifest_path, manifest)

    readme_lines = [
        f"{args.style_name} clone generated.",
        "",
        f"Style label: {args.style_name}",
        f"Target existing style slot: {args.style_id}",
        f"Effect ids: {effect_mapping}",
        f"white_floor: {args.white_floor}",
        f"tint_rgb: {tint_rgb}",
        f"body_alpha_boost: {args.body_alpha_boost}",
        f"metallic_strength: {args.metallic_strength}",
        f"body_shadow_lift: {args.body_shadow_lift}",
        f"ice_edge_strength: {args.ice_edge_strength}",
        f"ice_sparkle_strength: {args.ice_sparkle_strength}",
        f"ice_tint_rgb: {ice_tint_rgb}",
        f"sparkle_boost: {args.sparkle_boost}",
        f"sparkle_white_floor: {args.sparkle_white_floor}",
        f"sparkle_tint_rgb: {sparkle_tint_rgb}",
        f"sparkle_alpha_boost: {args.sparkle_alpha_boost}",
        f"sparkle_glow_strength: {args.sparkle_glow_strength}",
        f"drop_helper_effects: {args.drop_helper_effects}",
        f"clone_special_one: {args.clone_special_one}",
        "",
        "Output archives:",
        f"- {nseff_output}",
        f"- {nstge_output}",
    ]
    for path in sorted(loaded_texture_archives):
        readme_lines.append(f"- {output_dir / f'{path.stem}.{clone_slug}{path.suffix}'}")
    readme_lines.extend(
        [
            "",
            "Generated WingConfig snippet:",
            str(snippet_path),
            "",
            "Important note:",
            "This corrected build clones the real Onyx body textures referenced by fixup_90 and whitens the fixup_84 tint tracks.",
            "The old --clone-special-one path is obsolete and kept only for CLI compatibility.",
        ]
    )
    if verification_errors:
        readme_lines.extend(["", "Verification warnings:"])
        readme_lines.extend(f"- {line}" for line in verification_errors)
    (output_dir / "README.txt").write_text("\n".join(readme_lines), encoding="utf-8")

    print(f"{args.style_name} clone written to {output_dir}")
    print(f"Effect mapping: {effect_mapping}")
    print(f"Wing config snippet: {snippet_path}")
    if verification_errors:
        print("Verification warnings:")
        for line in verification_errors:
            print(f"- {line}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
