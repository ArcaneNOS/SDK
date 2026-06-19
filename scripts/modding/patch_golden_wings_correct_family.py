#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import struct
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageDraw, ImageEnhance

try:
    from emote_archive_tool import LoadedArchive
    from nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect
except ImportError:  # pragma: no cover
    from scripts.modding.emote_archive_tool import LoadedArchive
    from scripts.modding.nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect


DEFAULT_DATA_DIR = Path(r"C:\Arcane\NostaleData")
DEFAULT_REFERENCE_DIR = Path(r"C:\Users\Erwann\Downloads\Server\Server\Already done (Wings)\Already done (Golden)")
DEFAULT_OUTPUT_DIR = Path("Debug/golden_wings_correct_family")
DEFAULT_VERTICAL_OFFSET_PX = 0
GOLDEN_TEMPLATE_EFFECT_ID = 1210
STOCK_RIGHT_GEOMETRY_KEY = 0x4FB00020
STOCK_LEFT_GEOMETRY_KEY = 0x4FB00021
MATERIAL_REF_OFFSET = 0x178
CUSTOM_RENDER_KEY_PREFIX = 0x4FB00000


@dataclass(frozen=True)
class TextureStage:
    label: str
    right_key: int
    left_key: int
    source_prefix: str
    template_right_key: int
    template_left_key: int
    target_height: int


@dataclass(frozen=True)
class EffectPatch:
    target_effect_id: int
    stage_label: str
    right_key: int
    left_key: int


# Texture/geometry keys use the same NStpe modulo slots as the Golden Eagle
# family, but are isolated from the stock 0x4FB070xx records.
TEXTURE_STAGES: tuple[TextureStage, ...] = (
    TextureStage("1-4", 0x4FB07406, 0x4FB07407, "1-8", 0x4FB07006, 0x4FB07007, 84),
    TextureStage("5-8", 0x4FB0740E, 0x4FB0740F, "1-8", 0x4FB0700E, 0x4FB0700F, 96),
    TextureStage("9-10", 0x4FB07416, 0x4FB07417, "9-12", 0x4FB07016, 0x4FB07017, 116),
    TextureStage("11", 0x4FB0741E, 0x4FB0741F, "9-12", 0x4FB0701E, 0x4FB0701F, 124),
    TextureStage("12", 0x4FB07426, 0x4FB07427, "9-12", 0x4FB07026, 0x4FB07027, 132),
    TextureStage("13", 0x4FB0742E, 0x4FB0742F, "13-14", 0x4FB0702E, 0x4FB0702F, 146),
    TextureStage("14", 0x4FB07436, 0x4FB07437, "13-14", 0x4FB07036, 0x4FB07037, 154),
    TextureStage("15-20", 0x4FB0743E, 0x4FB0743F, "15", 0x4FB0703E, 0x4FB0703F, 162),
)


# Verified in the client wing resolver (style 0x0B):
# +1/+2 -> 0x1BF4, +3/+4 -> 0x1BF5, +5/+6 -> 0x1BF6,
# +7/+8 -> 0x1BF7, +9/+10 -> 0x1BF8, +11 -> 0x1BF9,
# +12 -> 0x1BFA, +13 -> 0x1BFB, +14 -> 0x1BFC, +15..20 -> 0x1BFD.
GOLDEN_WING_EFFECTS: tuple[EffectPatch, ...] = (
    EffectPatch(7156, "1-4", 0x4FB07406, 0x4FB07407),
    EffectPatch(7157, "1-4", 0x4FB07406, 0x4FB07407),
    EffectPatch(7158, "5-8", 0x4FB0740E, 0x4FB0740F),
    EffectPatch(7159, "5-8", 0x4FB0740E, 0x4FB0740F),
    EffectPatch(7160, "9-10", 0x4FB07416, 0x4FB07417),
    EffectPatch(7161, "11", 0x4FB0741E, 0x4FB0741F),
    EffectPatch(7162, "12", 0x4FB07426, 0x4FB07427),
    EffectPatch(7163, "13", 0x4FB0742E, 0x4FB0742F),
    EffectPatch(7164, "14", 0x4FB07436, 0x4FB07437),
    EffectPatch(7165, "15-20", 0x4FB0743E, 0x4FB0743F),
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Replace Golden Wings style 11 native effects with Golden-layout "
            "one-body effects using the custom Golden wing artwork."
        )
    )
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR)
    parser.add_argument("--reference-dir", type=Path, default=DEFAULT_REFERENCE_DIR)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR)
    parser.add_argument(
        "--vertical-offset",
        type=int,
        default=DEFAULT_VERTICAL_OFFSET_PX,
        help="Texture-space pixels to move artwork down inside the render footprint.",
    )
    return parser.parse_args()


def archive_path_for_key(data_dir: Path, key: int) -> Path:
    return data_dir / f"NStpeData{key % 8:02d}.NOS"


def strong_alpha_bbox(image: Image.Image) -> tuple[int, int, int, int]:
    image = image.convert("RGBA")
    alpha = image.getchannel("A")
    bbox = alpha.point(lambda value: 255 if value > 32 else 0).getbbox()
    if bbox is None:
        raise ValueError("reference image is fully transparent")
    return bbox


def prepare_reference(image: Image.Image) -> Image.Image:
    image = ImageEnhance.Contrast(image.convert("RGBA")).enhance(1.08)
    image = ImageEnhance.Color(image).enhance(1.08)
    image = ImageEnhance.Sharpness(image).enhance(1.16)

    data = bytearray(image.tobytes())
    for offset in range(0, len(data), 4):
        alpha = data[offset + 3]
        if alpha < 24:
            data[offset + 3] = 0
            continue
        data[offset + 3] = max(alpha, 224)
    return Image.frombytes("RGBA", image.size, bytes(data))


def fit_reference_to_layout(
    source: Image.Image,
    *,
    target_height: int,
    vertical_offset: int,
) -> Image.Image:
    source = prepare_reference(source)
    crop = source.crop(strong_alpha_bbox(source))
    scale = target_height / crop.height
    resized = crop.resize(
        (max(1, round(crop.width * scale)), max(1, round(crop.height * scale))),
        Image.Resampling.LANCZOS,
    )

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x_pos = (canvas.width - resized.width) // 2
    y_pos = (canvas.height - resized.height) // 2 + vertical_offset
    x_pos = max(0, min(canvas.width - resized.width, x_pos))
    y_pos = max(0, min(canvas.height - resized.height, y_pos))
    canvas.alpha_composite(resized, (x_pos, y_pos))
    return canvas


def update_texture(
    *,
    data_dir: Path,
    archives: dict[Path, LoadedArchive],
    key: int,
    template_key: int,
    image: Image.Image,
) -> None:
    archive_path = archive_path_for_key(data_dir, key)
    archive = archives.get(archive_path)
    if archive is None:
        archive = LoadedArchive(archive_path)
        archives[archive_path] = archive

    template_archive_path = archive_path_for_key(data_dir, template_key)
    template_archive = archives.get(template_archive_path)
    if template_archive is None:
        template_archive = LoadedArchive(template_archive_path)
        archives[template_archive_path] = template_archive
    template = template_archive.get_loaded_record(template_key).meta

    archive.upsert_from_image(
        key,
        image,
        meta_template=template,
        compression_flag=template.compression_flag,
        type_tag=template.type_tag,
        nstpu_settings=template.nstpu,
    )


def embedded_custom_refs(payload: bytes) -> list[tuple[int, int]]:
    refs: list[tuple[int, int]] = []
    for offset in range(0, len(payload) - 3):
        value = struct.unpack_from("<I", payload, offset)[0]
        if (value & 0xFFFF0000) == CUSTOM_RENDER_KEY_PREFIX:
            refs.append((offset, value))
    return refs


def embedded_material_ref(payload: bytes) -> int:
    refs = embedded_custom_refs(payload)
    if len(refs) != 1:
        raise ValueError(f"expected one embedded custom render/material ref, got {len(refs)}")
    offset, value = refs[0]
    if offset != MATERIAL_REF_OFFSET:
        raise ValueError(f"embedded custom ref moved to 0x{offset:X}; expected 0x{MATERIAL_REF_OFFSET:X}")
    return value


def bind_geometry_to_texture(payload: bytes, texture_key: int) -> bytes:
    before = embedded_material_ref(payload)
    if before == texture_key:
        return payload
    patched = bytearray(payload)
    struct.pack_into("<I", patched, MATERIAL_REF_OFFSET, texture_key)
    after = embedded_material_ref(bytes(patched))
    if after != texture_key:
        raise AssertionError(f"failed to bind geometry material to 0x{texture_key:08X}")
    return bytes(patched)


def patch_child_render_key(child: dict[str, object], value: int) -> None:
    prefix = bytearray(bytes.fromhex(str(child["raw_prefix_hex"])))
    struct.pack_into("<I", prefix, 0x10, value)
    child["raw_prefix_hex"] = prefix.hex(" ", 1)
    child["raw_u32_10"] = value
    child["selector_u16_10"] = value & 0xFFFF
    child["u8_12"] = (value >> 16) & 0xFF
    child["u8_13"] = (value >> 24) & 0xFF


def build_effect_from_template(
    template_effect: dict[str, object], *, target_effect_id: int, right_key: int, left_key: int
) -> bytes:
    patched = copy.deepcopy(template_effect)
    if len(patched["children"]) < 2:
        raise ValueError(f"template effect {template_effect['effect_id']} needs right and left children")
    patched["children"] = [patched["children"][0], patched["children"][1]]
    patch_child_render_key(patched["children"][0], right_key)
    patch_child_render_key(patched["children"][1], left_key)
    return encode_nseff_effect(patched, target_id=target_effect_id)


def make_preview(rows: list[tuple[str, Image.Image, Image.Image]], output_path: Path) -> None:
    cell_w, cell_h = 176, 150
    preview = Image.new("RGBA", (cell_w * len(rows), cell_h * 2), (24, 24, 24, 255))
    draw = ImageDraw.Draw(preview)
    for col, (label, right_image, left_image) in enumerate(rows):
        for row, image in enumerate((right_image, left_image)):
            thumb = image.copy()
            thumb.thumbnail((cell_w - 18, cell_h - 28), Image.Resampling.LANCZOS)
            x_pos = col * cell_w + (cell_w - thumb.width) // 2
            y_pos = row * cell_h + 8
            preview.alpha_composite(thumb, (x_pos, y_pos))
            suffix = "right" if row == 0 else "left record"
            draw.text((col * cell_w + 6, row * cell_h + cell_h - 18), f"{label} {suffix}", fill=(255, 255, 255, 255))
    output_path.parent.mkdir(parents=True, exist_ok=True)
    preview.convert("RGB").save(output_path)


def main() -> None:
    args = parse_args()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    archives: dict[Path, LoadedArchive] = {}
    preview_rows: list[tuple[str, Image.Image, Image.Image]] = []
    texture_manifest: list[dict[str, object]] = []
    geometry_replacements: dict[int, bytes] = {}

    nstge_path = args.data_dir / "NStgeData.NOS"
    nstge_archive = NtDataArchive.from_path(nstge_path)
    right_geometry = nstge_archive.get_record(STOCK_RIGHT_GEOMETRY_KEY)
    left_geometry = nstge_archive.get_record(STOCK_LEFT_GEOMETRY_KEY)

    for stage in TEXTURE_STAGES:
        right_ref = Image.open(args.reference_dir / f"{stage.source_prefix} right.png").convert("RGBA")
        left_ref = Image.open(args.reference_dir / f"{stage.source_prefix} left.png").convert("RGBA")
        right_image = fit_reference_to_layout(
            right_ref,
            target_height=stage.target_height,
            vertical_offset=args.vertical_offset,
        )
        left_image = fit_reference_to_layout(
            left_ref,
            target_height=stage.target_height,
            vertical_offset=args.vertical_offset,
        )

        update_texture(data_dir=args.data_dir, archives=archives, key=stage.right_key, template_key=stage.template_right_key, image=right_image)
        update_texture(data_dir=args.data_dir, archives=archives, key=stage.left_key, template_key=stage.template_left_key, image=left_image)
        geometry_replacements[stage.right_key] = bind_geometry_to_texture(right_geometry.payload, stage.right_key)
        geometry_replacements[stage.left_key] = bind_geometry_to_texture(left_geometry.payload, stage.left_key)

        right_image.save(output_dir / f"golden_wing_{stage.label}_right_{stage.right_key:08X}.png")
        left_image.save(output_dir / f"golden_wing_{stage.label}_left_{stage.left_key:08X}.png")
        preview_rows.append((stage.label, right_image, left_image))
        texture_manifest.append(
            {
                "stage": stage.label,
                "right_key": f"0x{stage.right_key:08X}",
                "left_key": f"0x{stage.left_key:08X}",
                "source_prefix": stage.source_prefix,
                "target_height": stage.target_height,
                "vertical_offset_px": args.vertical_offset,
                "right_alpha_bbox": list(right_image.getchannel("A").getbbox() or ()),
                "left_alpha_bbox": list(left_image.getchannel("A").getbbox() or ()),
            }
        )

    outputs: dict[str, str] = {}
    for source_path, archive in sorted(archives.items()):
        output_path = output_dir / source_path.name
        archive.save_as(output_path)
        outputs[source_path.name] = str(output_path)
        print(f"Wrote {output_path}")

    nstge_output = output_dir / "NStgeData.NOS"
    nstge_output.write_bytes(build_nt_data_archive(nstge_archive, geometry_replacements, type_tag=right_geometry.header.type_tag))
    outputs["NStgeData.NOS"] = str(nstge_output)
    print(f"Wrote {nstge_output}")

    nseff_path = args.data_dir / "NSeffData.NOS"
    nseff_archive = NtDataArchive.from_path(nseff_path)
    replacements: dict[int, bytes] = {}
    effect_manifest: list[dict[str, object]] = []
    template_effect = decode_nseff_effect(nseff_archive.get_record(GOLDEN_TEMPLATE_EFFECT_ID), export=True)
    for patch in GOLDEN_WING_EFFECTS:
        replacements[patch.target_effect_id] = build_effect_from_template(
            template_effect,
            target_effect_id=patch.target_effect_id,
            right_key=patch.right_key,
            left_key=patch.left_key,
        )
        effect_manifest.append(
            {
                "target_effect_id": patch.target_effect_id,
                "template_effect_id": GOLDEN_TEMPLATE_EFFECT_ID,
                "stage": patch.stage_label,
                "right_render_key": f"0x{patch.right_key:08X}",
                "left_render_key": f"0x{patch.left_key:08X}",
            }
        )

    nseff_output = output_dir / "NSeffData.NOS"
    nseff_output.write_bytes(build_nt_data_archive(nseff_archive, replacements))
    outputs["NSeffData.NOS"] = str(nseff_output)
    print(f"Wrote {nseff_output}")

    verify_archive = NtDataArchive.from_path(nseff_output)
    verify_nstge = NtDataArchive.from_path(nstge_output)
    verify = {}
    for patch in GOLDEN_WING_EFFECTS:
        effect = decode_nseff_effect(verify_archive.get_record(patch.target_effect_id), export=True)
        right_material_ref = embedded_material_ref(verify_nstge.get_record(patch.right_key).payload)
        left_material_ref = embedded_material_ref(verify_nstge.get_record(patch.left_key).payload)
        if right_material_ref != patch.right_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} right NStge 0x{patch.right_key:08X} "
                f"material ref 0x{right_material_ref:08X} does not match"
            )
        if left_material_ref != patch.left_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} left NStge 0x{patch.left_key:08X} "
                f"material ref 0x{left_material_ref:08X} does not match"
            )
        verify[str(patch.target_effect_id)] = {
            "children": len(effect["children"]),
            "right_render_key": f"0x{effect['children'][0]['raw_u32_10']:08X}",
            "left_render_key": f"0x{effect['children'][1]['raw_u32_10']:08X}",
            "right_material_ref": f"0x{right_material_ref:08X}",
            "left_material_ref": f"0x{left_material_ref:08X}",
        }

    preview_path = output_dir / "preview.png"
    make_preview(preview_rows, preview_path)
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(
        json.dumps(
            {
                "note": "Golden Wings style 11 only. Ghidra-confirmed effects 7156..7165 are rebuilt on the two-child Golden template 1210, with per-stage Golden geometry records whose embedded material refs are rebound to the matching Golden texture keys.",
                "source_data_dir": str(args.data_dir),
                "reference_dir": str(args.reference_dir),
                "geometry_template_right": f"0x{STOCK_RIGHT_GEOMETRY_KEY:08X}",
                "geometry_template_left": f"0x{STOCK_LEFT_GEOMETRY_KEY:08X}",
                "outputs": outputs,
                "preview": str(preview_path),
                "textures": texture_manifest,
                "effects": effect_manifest,
                "verify": verify,
            },
            indent=2,
        ),
        encoding="utf-8",
    )
    print(f"Preview: {preview_path}")
    print(f"Manifest: {manifest_path}")


if __name__ == "__main__":
    main()
