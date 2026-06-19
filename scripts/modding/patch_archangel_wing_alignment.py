#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import math
import struct
from pathlib import Path

from PIL import Image

try:
    from emote_archive_tool import LoadedArchive
    from nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect
    from center_custom_wing_attachment import fixup_segment, nstge_bounds, segment_payload, set_segment_payload, triplets
except ImportError:  # pragma: no cover
    from scripts.modding.emote_archive_tool import LoadedArchive
    from scripts.modding.nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect
    from scripts.modding.center_custom_wing_attachment import (
        fixup_segment,
        nstge_bounds,
        segment_payload,
        set_segment_payload,
        triplets,
    )


DEFAULT_DATA_DIR = Path(r"C:\Arcane\NostaleData")
DEFAULT_REFERENCE_DIR = Path(r"C:\Users\Erwann\Downloads\Server\Server\Already done (Wings)")
DEFAULT_OUTPUT_DIR = Path("Debug/archangel_wing_alignment")

ARCHANGEL_EFFECT_ID = 3988
RIGHT_TEXTURE_KEY = 0x4FB07546
LEFT_TEXTURE_KEY = 0x4FB07547
TEMPLATE_RIGHT_TEXTURE_KEY = 0x4FB0703E
TEMPLATE_LEFT_TEXTURE_KEY = 0x4FB0703F
TARGET_BBOX_256 = (10, 10, 256, 248)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Move Archangel Wings +15/+20 down and flatten their visual wing angle."
    )
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR)
    parser.add_argument("--reference-dir", type=Path, default=DEFAULT_REFERENCE_DIR)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR)
    parser.add_argument(
        "--delta-y",
        type=float,
        default=-0.12,
        help="Effect-space Y delta applied to child+0x60.part2. Negative moves the wings down.",
    )
    parser.add_argument(
        "--rotation-degrees",
        type=float,
        default=7.0,
        help="Visual flattening angle. Right wing rotates clockwise; left wing mirrors counter-clockwise.",
    )
    parser.add_argument(
        "--texture-margin",
        type=int,
        default=10,
        help="Inset used when fitting source art to avoid edge clipping.",
    )
    parser.add_argument(
        "--horizontal-inset",
        type=int,
        default=18,
        help="Mirrored horizontal inset matching the original Archangel texture packing.",
    )
    parser.add_argument(
        "--scale-multiplier",
        type=float,
        default=0.88,
        help="Scale multiplier matching the original Archangel texture packing.",
    )
    return parser.parse_args()


def archive_path_for_key(data_dir: Path, key: int) -> Path:
    return data_dir / f"NStpeData{key % 8:02d}.NOS"


def alpha_bbox(image: Image.Image) -> tuple[int, int, int, int]:
    bbox = image.convert("RGBA").getchannel("A").point(lambda value: 255 if value > 18 else 0).getbbox()
    if bbox is None:
        raise ValueError("texture is fully transparent")
    return bbox


def prepare_reference(image: Image.Image) -> Image.Image:
    image = image.convert("RGBA")
    data = bytearray(image.tobytes())
    for offset in range(0, len(data), 4):
        alpha = data[offset + 3]
        if alpha < 24:
            data[offset + 3] = 0
        elif alpha > 0:
            data[offset + 3] = max(alpha, 220)
    return Image.frombytes("RGBA", image.size, bytes(data))


def rotate_and_fit_reference(
    image: Image.Image,
    *,
    degrees: float,
    margin: int,
    horizontal_offset: int,
    scale_multiplier: float,
) -> tuple[Image.Image, dict[str, object]]:
    image = prepare_reference(image)
    source_bbox = alpha_bbox(image)
    crop = image.crop(source_bbox)
    rotated = crop.rotate(degrees, resample=Image.Resampling.BICUBIC, expand=True)
    rotated_bbox = alpha_bbox(rotated)
    rotated_crop = rotated.crop(rotated_bbox)

    left, top, right, bottom = TARGET_BBOX_256
    target_left = max(0, left + margin)
    target_top = max(0, top + margin)
    target_right = min(256, right - margin)
    target_bottom = min(256, bottom - margin)
    if target_right <= target_left or target_bottom <= target_top:
        raise ValueError(f"invalid target bbox after margin {margin}: {TARGET_BBOX_256}")

    target_width = target_right - target_left
    target_height = target_bottom - target_top
    scale = min(target_width / rotated_crop.width, target_height / rotated_crop.height) * scale_multiplier
    resized = rotated_crop.resize(
        (
            max(1, round(rotated_crop.width * scale)),
            max(1, round(rotated_crop.height * scale)),
        ),
        Image.Resampling.LANCZOS,
    )

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x_pos = target_left + (target_width - resized.width) // 2 + horizontal_offset
    y_pos = target_top + (target_height - resized.height) // 2
    x_pos = max(0, min(canvas.width - resized.width, x_pos))
    y_pos = max(0, min(canvas.height - resized.height, y_pos))
    canvas.alpha_composite(resized, (x_pos, y_pos))
    output_bbox = alpha_bbox(canvas)
    return canvas, {
        "degrees": degrees,
        "source_bbox": list(source_bbox),
        "rotated_bbox": list(rotated_bbox),
        "target_bbox": [target_left, target_top, target_right, target_bottom],
        "output_bbox": list(output_bbox),
        "fit_scale": round(scale, 6),
    }


def patch_texture(
    *,
    data_dir: Path,
    key: int,
    template_key: int,
    reference_path: Path,
    degrees: float,
    margin: int,
    horizontal_offset: int,
    scale_multiplier: float,
    output_dir: Path,
) -> tuple[Path, dict[str, object]]:
    archive_path = archive_path_for_key(data_dir, key)
    archive = LoadedArchive(archive_path)
    template_archive = LoadedArchive(archive_path_for_key(data_dir, template_key))
    template_record = template_archive.get_loaded_record(template_key)
    source = Image.open(reference_path).convert("RGBA")
    image, summary = rotate_and_fit_reference(
        source,
        degrees=degrees,
        margin=margin,
        horizontal_offset=horizontal_offset,
        scale_multiplier=scale_multiplier,
    )
    archive.upsert_from_image(
        key,
        image,
        meta_template=template_record.meta,
        compression_flag=template_record.meta.compression_flag,
        type_tag=template_record.meta.type_tag,
        nstpu_settings=template_record.meta.nstpu,
    )
    output_path = output_dir / archive_path.name
    archive.save_as(output_path)
    image.save(output_dir / f"archangel_{key:08X}_rotated.png")
    summary["texture_key"] = f"0x{key:08X}"
    summary["archive"] = archive_path.name
    summary["source"] = str(reference_path)
    return output_path, summary


def average_triplet(values: list[tuple[float, float, float]]) -> tuple[float, float, float]:
    if not values:
        raise ValueError("empty triplets")
    return tuple(sum(value[axis] for value in values) / len(values) for axis in range(3))


def pack_triplets(values: list[tuple[float, float, float]]) -> bytes:
    flat = [component for item in values for component in item]
    return struct.pack("<" + "f" * len(flat), *flat)


def rendered_center(child: dict[str, object], bounds: dict[str, float | int]) -> tuple[float, float, float]:
    scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
    offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
    if scale_segment is None or offset_segment is None:
        raise ValueError("Archangel child is missing scale or offset fixups")
    scale = average_triplet(triplets(segment_payload(scale_segment)))
    offset = average_triplet(triplets(segment_payload(offset_segment)))
    return (
        float(bounds["center_x"]) * scale[0] + offset[0],
        float(bounds["center_y"]) * scale[1] + offset[1],
        float(bounds["center_z"]) * scale[2] + offset[2],
    )


def patch_effect(data_dir: Path, *, delta_y: float, output_dir: Path) -> tuple[Path, dict[str, object]]:
    nseff_archive = NtDataArchive.from_path(data_dir / "NSeffData.NOS")
    nstge_archive = NtDataArchive.from_path(data_dir / "NStgeData.NOS")
    effect = decode_nseff_effect(nseff_archive.get_record(ARCHANGEL_EFFECT_ID), export=True)
    if len(effect["children"]) != 1:
        raise ValueError(f"expected one Archangel body child, got {len(effect['children'])}")

    patched = copy.deepcopy(effect)
    child = patched["children"][0]
    render_key = int(child["raw_u32_10"])
    bounds = nstge_bounds(nstge_archive.get_record(render_key).payload)
    before_center = rendered_center(child, bounds)
    offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
    if offset_segment is None:
        raise ValueError("Archangel child is missing fixup_60.part2")

    old_offsets = triplets(segment_payload(offset_segment))
    new_offsets = [(x_pos, y_pos + delta_y, z_pos) for x_pos, y_pos, z_pos in old_offsets]
    set_segment_payload(offset_segment, pack_triplets(new_offsets))
    after_center = rendered_center(child, bounds)

    nseff_output = output_dir / "NSeffData.NOS"
    nseff_output.write_bytes(
        build_nt_data_archive(
            nseff_archive,
            {ARCHANGEL_EFFECT_ID: encode_nseff_effect(patched, target_id=ARCHANGEL_EFFECT_ID)},
        )
    )
    return nseff_output, {
        "effect_id": ARCHANGEL_EFFECT_ID,
        "render_key": f"0x{render_key:08X}",
        "delta_y": delta_y,
        "before_center": [round(value, 6) for value in before_center],
        "after_center": [round(value, 6) for value in after_center],
        "before_offsets": [[round(component, 6) for component in item] for item in old_offsets],
        "after_offsets": [[round(component, 6) for component in item] for item in new_offsets],
        "bounds": {
            key: round(float(value), 6)
            for key, value in bounds.items()
            if isinstance(value, (int, float))
        },
    }


def make_preview(output_dir: Path) -> None:
    paths = [output_dir / f"archangel_{key:08X}_rotated.png" for key in (RIGHT_TEXTURE_KEY, LEFT_TEXTURE_KEY)]
    images = [Image.open(path).convert("RGBA") for path in paths]
    preview = Image.new("RGBA", (512, 256), (24, 24, 24, 255))
    preview.alpha_composite(images[0], (0, 0))
    preview.alpha_composite(images[1], (256, 0))
    preview.convert("RGB").save(output_dir / "preview.png")


def main() -> None:
    args = parse_args()
    data_dir = args.data_dir.resolve()
    reference_dir = args.reference_dir.resolve()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    output_paths: dict[str, str] = {}
    texture_summaries: list[dict[str, object]] = []
    for key, template_key, source_name, degrees, horizontal_offset in (
        (RIGHT_TEXTURE_KEY, TEMPLATE_RIGHT_TEXTURE_KEY, "Already done (Archangel 1).png", -abs(args.rotation_degrees), -args.horizontal_inset),
        (LEFT_TEXTURE_KEY, TEMPLATE_LEFT_TEXTURE_KEY, "Already done (Archangel 2).png", abs(args.rotation_degrees), args.horizontal_inset),
    ):
        path, summary = patch_texture(
            data_dir=data_dir,
            key=key,
            template_key=template_key,
            reference_path=reference_dir / source_name,
            degrees=degrees,
            margin=args.texture_margin,
            horizontal_offset=horizontal_offset,
            scale_multiplier=args.scale_multiplier,
            output_dir=output_dir,
        )
        output_paths[path.name] = str(path)
        texture_summaries.append(summary)

    nseff_output, effect_summary = patch_effect(data_dir, delta_y=args.delta_y, output_dir=output_dir)
    output_paths[nseff_output.name] = str(nseff_output)
    make_preview(output_dir)

    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(
        json.dumps(
            {
                "note": (
                    "Archangel Wings +15/+20 effect 3988 only. Ghidra FUN_00498c14 calls "
                    "FUN_004987dc(child+0x60); FUN_004987dc writes part2 into matrix translation "
                    "slots and consumes part0 as the rotation/matrix block. This patch lowers "
                    "part2.y and visually flattens the Archangel-only texture sheets."
                ),
                "source_data_dir": str(data_dir),
                "reference_dir": str(reference_dir),
                "outputs": output_paths,
                "textures": texture_summaries,
                "effect": effect_summary,
            },
            indent=2,
        ),
        encoding="utf-8",
    )

    for path in sorted(output_paths.values()):
        print(f"Wrote {path}")
    print(f"Preview: {output_dir / 'preview.png'}")
    print(f"Manifest: {manifest_path}")


if __name__ == "__main__":
    main()
