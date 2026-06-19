#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import math
import struct
from dataclasses import dataclass
from pathlib import Path

from PIL import Image, ImageDraw, ImageEnhance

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
DEFAULT_REFERENCE_DIR = Path(r"C:\Users\Erwann\Downloads\Server\Server\Already done (Wings)\Already done (Golden)")
DEFAULT_OUTPUT_DIR = Path("Debug/golden_wings_correct_family")
DEFAULT_VERTICAL_OFFSET_PX = 0
GOLDEN_TEMPLATE_EFFECT_ID = 1210
STOCK_RIGHT_GEOMETRY_KEY = 0x4FB00020
STOCK_LEFT_GEOMETRY_KEY = 0x4FB00021
MATERIAL_REF_OFFSET = 0x178
CUSTOM_RENDER_KEY_PREFIX = 0x4FB00000
UV_COORD_MAX = 32767
VERTEX_COUNT_OFFSET = 0x34
VERTEX_ARRAY_OFFSET = 0x36
VERTEX_POSITION_STRIDE = 12
SIDE_LOCAL_HALF_SIZE = 0.24
COMPOSITE_LOCAL_HALF_WIDTH = 0.42
GEOMETRY_DEPTH_SCALE = 0.04
TEXTURE_EDGE_MARGIN = 16
TEXTURE_BOTTOM_MARGIN = 24
MIN_UV_COVERAGE = 32000
MIN_GEOMETRY_DEPTH = 0.003


@dataclass(frozen=True)
class TextureStage:
    label: str
    right_key: int
    left_key: int
    source_prefix: str
    template_right_key: int
    template_left_key: int
    target_height: int
    render_scale: float
    right_center: tuple[float, float, float]
    left_center: tuple[float, float, float]


@dataclass(frozen=True)
class EffectPatch:
    target_effect_id: int
    stage_label: str
    right_key: int
    left_key: int


# Texture/geometry keys use the same NStpe modulo slots as the Golden Eagle
# family, but are isolated from the stock 0x4FB070xx records.
TEXTURE_STAGES: tuple[TextureStage, ...] = (
    TextureStage("1-4", 0x4FB07406, 0x4FB07407, "1-8", 0x4FB07006, 0x4FB07007, 170, 1.38, (0.38, 0.12, -0.13), (-0.38, 0.12, -0.13)),
    TextureStage("5-8", 0x4FB0740E, 0x4FB0740F, "1-8", 0x4FB0700E, 0x4FB0700F, 186, 1.48, (0.41, 0.13, -0.13), (-0.41, 0.13, -0.13)),
    TextureStage("9-10", 0x4FB07416, 0x4FB07417, "9-12", 0x4FB07016, 0x4FB07017, 202, 1.58, (0.44, 0.14, -0.13), (-0.44, 0.14, -0.13)),
    TextureStage("11", 0x4FB0741E, 0x4FB0741F, "9-12", 0x4FB0701E, 0x4FB0701F, 212, 1.66, (0.46, 0.14, -0.13), (-0.46, 0.14, -0.13)),
    TextureStage("12", 0x4FB07426, 0x4FB07427, "9-12", 0x4FB07026, 0x4FB07027, 220, 1.74, (0.48, 0.15, -0.13), (-0.48, 0.15, -0.13)),
    TextureStage("13", 0x4FB0742E, 0x4FB0742F, "13-14", 0x4FB0702E, 0x4FB0702F, 226, 1.82, (0.50, 0.15, -0.13), (-0.50, 0.15, -0.13)),
    TextureStage("14", 0x4FB07436, 0x4FB07437, "13-14", 0x4FB07036, 0x4FB07037, 234, 1.90, (0.52, 0.15, -0.13), (-0.52, 0.15, -0.13)),
    TextureStage("15-20", 0x4FB0743E, 0x4FB0743F, "15", 0x4FB0703E, 0x4FB0703F, 242, 1.98, (0.54, 0.16, -0.13), (-0.54, 0.16, -0.13)),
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
    max_width = 256 - (TEXTURE_EDGE_MARGIN * 2)
    max_height = min(target_height, 256 - TEXTURE_EDGE_MARGIN - TEXTURE_BOTTOM_MARGIN)
    scale = min(max_width / crop.width, max_height / crop.height)
    resized = crop.resize(
        (max(1, round(crop.width * scale)), max(1, round(crop.height * scale))),
        Image.Resampling.LANCZOS,
    )

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x_pos = (canvas.width - resized.width) // 2
    y_pos = min(
        canvas.height - resized.height - TEXTURE_BOTTOM_MARGIN,
        max(TEXTURE_EDGE_MARGIN, (canvas.height - resized.height) // 2),
    ) + vertical_offset
    x_pos = max(0, min(canvas.width - resized.width, x_pos))
    y_pos = max(TEXTURE_EDGE_MARGIN, min(canvas.height - resized.height - TEXTURE_BOTTOM_MARGIN, y_pos))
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


def update_geometry_header_bounds(patched: bytearray, original_payload: bytes) -> None:
    bounds = nstge_bounds(bytes(patched))
    center_x = float(bounds["center_x"])
    center_y = float(bounds["center_y"])
    center_z = float(bounds["center_z"])

    struct.pack_into("<f", patched, 0x00, float(bounds["min_x"]))
    struct.pack_into("<f", patched, 0x04, float(bounds["min_y"]))
    struct.pack_into("<f", patched, 0x08, abs(float(bounds["max_z"])))
    struct.pack_into("<f", patched, 0x0C, float(bounds["max_x"]))
    struct.pack_into("<f", patched, 0x10, float(bounds["max_y"]))
    struct.pack_into("<f", patched, 0x14, abs(float(bounds["min_z"])))
    struct.pack_into("<f", patched, 0x18, center_x)
    struct.pack_into("<f", patched, 0x1C, center_y)
    struct.pack_into("<f", patched, 0x20, abs(center_z))

    radius = 0.0
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]
    for index in range(vertex_count):
        offset = VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE
        x_pos, y_pos, z_pos = struct.unpack_from("<fff", patched, offset)
        radius = max(radius, math.sqrt((x_pos - center_x) ** 2 + (y_pos - center_y) ** 2 + (z_pos - center_z) ** 2))
    struct.pack_into("<f", patched, 0x24, max(struct.unpack_from("<f", original_payload, 0x24)[0], radius))


def nstge_uvs(payload: bytes) -> list[tuple[int, int]]:
    vertex_count = struct.unpack_from("<H", payload, VERTEX_COUNT_OFFSET)[0]
    uv_offset = VERTEX_ARRAY_OFFSET + vertex_count * VERTEX_POSITION_STRIDE
    return [struct.unpack_from("<hh", payload, uv_offset + index * 4) for index in range(vertex_count)]


def uv_coverage(payload: bytes) -> dict[str, int]:
    uvs = nstge_uvs(payload)
    u_values = [u for u, _ in uvs]
    v_values = [v for _, v in uvs]
    return {
        "width_u": max(u_values) - min(u_values),
        "height_v": max(v_values) - min(v_values),
    }


def triangle_normal_z(point_a: tuple[float, float, float], point_b: tuple[float, float, float], point_c: tuple[float, float, float]) -> float:
    ab = tuple(point_b[axis] - point_a[axis] for axis in range(3))
    ac = tuple(point_c[axis] - point_a[axis] for axis in range(3))
    normal_z = ab[0] * ac[1] - ab[1] * ac[0]
    length = math.sqrt(
        (ab[1] * ac[2] - ab[2] * ac[1]) ** 2
        + (ab[2] * ac[0] - ab[0] * ac[2]) ** 2
        + normal_z**2
    )
    if length == 0:
        return 0.0
    return normal_z / length


def nstge_triangle_normal_z_values(payload: bytes) -> list[float]:
    vertex_count = struct.unpack_from("<H", payload, VERTEX_COUNT_OFFSET)[0]
    positions = [
        struct.unpack_from("<fff", payload, VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE)
        for index in range(vertex_count)
    ]
    cursor = VERTEX_ARRAY_OFFSET + vertex_count * VERTEX_POSITION_STRIDE + vertex_count * 4 + vertex_count * 3
    group_count = payload[cursor]
    cursor += 2
    values: list[float] = []
    for _ in range(group_count):
        index_count = struct.unpack_from("<H", payload, cursor)[0]
        cursor += 2
        indices = list(struct.unpack_from("<" + "H" * index_count, payload, cursor))
        cursor += index_count * 2
        for index in range(0, len(indices) - 2, 3):
            first, second, third = indices[index : index + 3]
            if first >= vertex_count or second >= vertex_count or third >= vertex_count:
                continue
            values.append(triangle_normal_z(positions[first], positions[second], positions[third]))
    return values


def patch_full_wing_geometry(payload: bytes, *, texture_key: int) -> bytes:
    patched = bytearray(bind_geometry_to_texture(payload, texture_key))
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]
    if vertex_count != 12:
        raise ValueError(f"expected stock Golden geometry with 12 vertices, got {vertex_count}")

    stock_positions = [
        struct.unpack_from("<fff", payload, VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE)
        for index in range(vertex_count)
    ]
    source_bounds = nstge_bounds(payload)
    scale_x = (COMPOSITE_LOCAL_HALF_WIDTH * 2.0) / float(source_bounds["width_x"])
    scale_y = (SIDE_LOCAL_HALF_SIZE * 2.0) / float(source_bounds["height_y"])
    positions = []
    for x_pos, y_pos, z_pos in stock_positions:
        positions.append(
            (
                (x_pos - float(source_bounds["center_x"])) * scale_x,
                (y_pos - float(source_bounds["center_y"])) * scale_y,
                float(source_bounds["center_z"]) + (z_pos - float(source_bounds["center_z"])) * GEOMETRY_DEPTH_SCALE,
            )
        )

    stock_uvs = nstge_uvs(payload)
    min_u = min(u for u, _ in stock_uvs)
    max_u = max(u for u, _ in stock_uvs)
    min_v = min(v for _, v in stock_uvs)
    max_v = max(v for _, v in stock_uvs)
    uvs = [
        (
            round((u - min_u) * UV_COORD_MAX / (max_u - min_u)),
            round((v - min_v) * UV_COORD_MAX / (max_v - min_v)),
        )
        for u, v in stock_uvs
    ]

    for index, position in enumerate(positions):
        offset = VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE
        struct.pack_into("<fff", patched, offset, *position)
    uv_offset = VERTEX_ARRAY_OFFSET + vertex_count * VERTEX_POSITION_STRIDE
    for index, uv in enumerate(uvs):
        struct.pack_into("<hh", patched, uv_offset + index * 4, *uv)

    update_geometry_header_bounds(patched, payload)
    coverage = uv_coverage(bytes(patched))
    if coverage["width_u"] < MIN_UV_COVERAGE or coverage["height_v"] < MIN_UV_COVERAGE:
        raise AssertionError(f"Golden Wings UV coverage is too small: {coverage}")
    bounds = nstge_bounds(bytes(patched))
    if float(bounds["depth_z"]) < MIN_GEOMETRY_DEPTH:
        raise AssertionError(f"Golden Wings geometry depth is too small: {bounds['depth_z']}")
    if any(value < 0.65 for value in nstge_triangle_normal_z_values(bytes(patched))):
        raise AssertionError("Golden Wings generated mesh has back-facing triangles; keep stock winding")
    return bytes(patched)


def pack_triplets(values: list[tuple[float, float, float]]) -> bytes:
    flat = [component for item in values for component in item]
    return struct.pack("<" + "f" * len(flat), *flat)


def average_triplet(values: list[tuple[float, float, float]]) -> tuple[float, float, float]:
    if not values:
        raise ValueError("cannot average empty triplets")
    return tuple(sum(item[axis] for item in values) / len(values) for axis in range(3))


def retune_child_scale_to_center(
    child: dict[str, object],
    *,
    bounds: dict[str, float | int],
    render_scale: float,
    target_center: tuple[float, float, float],
) -> dict[str, object]:
    scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
    offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
    if scale_segment is None or offset_segment is None:
        raise ValueError("Golden Wings child is missing scale/offset fixups")

    old_scales = triplets(segment_payload(scale_segment))
    old_offsets = triplets(segment_payload(offset_segment))
    if not old_scales or not old_offsets:
        raise ValueError("Golden Wings scale and offset fixups must not be empty")

    old_scale = average_triplet(old_scales)
    old_offset = average_triplet(old_offsets)
    mesh_center = (
        float(bounds["center_x"]),
        float(bounds["center_y"]),
        float(bounds["center_z"]),
    )
    new_scales = [(render_scale, render_scale, render_scale) for _ in old_scales]
    new_offsets = [
        tuple(target_center[axis] - mesh_center[axis] * render_scale for axis in range(3))
        for _ in old_offsets
    ]
    set_segment_payload(scale_segment, pack_triplets(new_scales))
    set_segment_payload(offset_segment, pack_triplets(new_offsets))
    new_scale = average_triplet(new_scales)
    new_offset = average_triplet(new_offsets)
    return {
        "old_scale": [round(value, 6) for value in old_scale],
        "new_scale": [round(value, 6) for value in new_scale],
        "old_offset": [round(value, 6) for value in old_offset],
        "new_offset": [round(value, 6) for value in new_offset],
        "target_center": [round(value, 6) for value in target_center],
        "render_width": round(float(bounds["width_x"]) * new_scale[0], 6),
        "render_height": round(float(bounds["height_y"]) * new_scale[1], 6),
        "render_bottom_y": round(float(bounds["min_y"]) * new_scale[1] + new_offset[1], 6),
    }


def rendered_child_summary(child: dict[str, object], bounds: dict[str, float | int]) -> dict[str, object]:
    scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
    offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
    if scale_segment is None or offset_segment is None:
        raise ValueError("Golden Wings child is missing scale/offset fixups")

    prefix = bytes.fromhex(str(child["raw_prefix_hex"]))
    scale = average_triplet(triplets(segment_payload(scale_segment)))
    offset = average_triplet(triplets(segment_payload(offset_segment)))
    center = (
        float(bounds["center_x"]) * scale[0] + offset[0],
        float(bounds["center_y"]) * scale[1] + offset[1],
        float(bounds["center_z"]) * scale[2] + offset[2],
    )
    return {
        "scale": [round(value, 6) for value in scale],
        "offset": [round(value, 6) for value in offset],
        "render_center": [round(value, 6) for value in center],
        "render_width": round(float(bounds["width_x"]) * scale[0], 6),
        "render_height": round(float(bounds["height_y"]) * scale[1], 6),
        "render_depth": round(float(bounds["depth_z"]) * scale[2], 6),
        "render_bottom_y": round(float(bounds["min_y"]) * scale[1] + offset[1], 6),
        "blend_flags_0c_0f": prefix[0x0C:0x10].hex(" ", 1),
        "secondary_motion_gate_5f": prefix[0x5F],
    }


def patch_child_render_key(child: dict[str, object], value: int) -> None:
    prefix = bytearray(bytes.fromhex(str(child["raw_prefix_hex"])))
    struct.pack_into("<I", prefix, 0x10, value)
    child["raw_prefix_hex"] = prefix.hex(" ", 1)
    child["raw_u32_10"] = value
    child["selector_u16_10"] = value & 0xFFFF
    child["u8_12"] = (value >> 16) & 0xFF
    child["u8_13"] = (value >> 24) & 0xFF


def disable_secondary_motion_transform(child: dict[str, object]) -> None:
    # Ghidra: FUN_00498c14 calls FUN_004987dc(child+0x9c) only when byte +0x5f is non-zero.
    # The stock Golden template uses this extra rotation track; the custom Golden body is too large
    # for it and clips while moving. Keep the primary +0x60 placement transform enabled.
    prefix = bytearray(bytes.fromhex(str(child["raw_prefix_hex"])))
    prefix[0x5F] = 0
    child["raw_prefix_hex"] = prefix.hex(" ", 1)


def build_effect_from_template(
    template_effect: dict[str, object],
    *,
    nstge_archive: NtDataArchive,
    target_effect_id: int,
    right_key: int,
    left_key: int,
    render_scale: float,
    right_center: tuple[float, float, float],
    left_center: tuple[float, float, float],
) -> bytes:
    patched = copy.deepcopy(template_effect)
    if not patched["children"]:
        raise ValueError(f"template effect {template_effect['effect_id']} needs at least one visible child")
    # The second child in the stock two-child template uses different blend flags
    # and makes one custom half-wing translucent. Clone the opaque first child
    # for both halves, then only change render key and transform fixups.
    patched["children"] = [copy.deepcopy(patched["children"][0]), copy.deepcopy(patched["children"][0])]
    patch_child_render_key(patched["children"][0], right_key)
    patch_child_render_key(patched["children"][1], left_key)
    disable_secondary_motion_transform(patched["children"][0])
    disable_secondary_motion_transform(patched["children"][1])
    retune_child_scale_to_center(
        patched["children"][0],
        bounds=nstge_bounds(nstge_archive.get_record(right_key).payload),
        render_scale=render_scale,
        target_center=right_center,
    )
    retune_child_scale_to_center(
        patched["children"][1],
        bounds=nstge_bounds(nstge_archive.get_record(left_key).payload),
        render_scale=render_scale,
        target_center=left_center,
    )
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
        # Ghidra confirms the effect transform groups are applied per child;
        # the live client screenshot showed this positive-X assignment inverted.
        right_ref = Image.open(args.reference_dir / f"{stage.source_prefix} left.png").convert("RGBA")
        left_ref = Image.open(args.reference_dir / f"{stage.source_prefix} right.png").convert("RGBA")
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
        geometry_replacements[stage.right_key] = patch_full_wing_geometry(right_geometry.payload, texture_key=stage.right_key)
        geometry_replacements[stage.left_key] = patch_full_wing_geometry(left_geometry.payload, texture_key=stage.left_key)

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
                "render_scale": stage.render_scale,
                "right_center": [round(value, 6) for value in stage.right_center],
                "left_center": [round(value, 6) for value in stage.left_center],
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
    patched_nstge_archive = NtDataArchive.from_path(nstge_output)

    nseff_path = args.data_dir / "NSeffData.NOS"
    nseff_archive = NtDataArchive.from_path(nseff_path)
    replacements: dict[int, bytes] = {}
    effect_manifest: list[dict[str, object]] = []
    template_effect = decode_nseff_effect(nseff_archive.get_record(GOLDEN_TEMPLATE_EFFECT_ID), export=True)
    stage_by_label = {stage.label: stage for stage in TEXTURE_STAGES}
    for patch in GOLDEN_WING_EFFECTS:
        stage = stage_by_label[patch.stage_label]
        replacements[patch.target_effect_id] = build_effect_from_template(
            template_effect,
            nstge_archive=patched_nstge_archive,
            target_effect_id=patch.target_effect_id,
            right_key=patch.right_key,
            left_key=patch.left_key,
            render_scale=stage.render_scale,
            right_center=stage.right_center,
            left_center=stage.left_center,
        )
        effect_manifest.append(
            {
                "target_effect_id": patch.target_effect_id,
                "template_effect_id": GOLDEN_TEMPLATE_EFFECT_ID,
                "stage": patch.stage_label,
                "right_render_key": f"0x{patch.right_key:08X}",
                "left_render_key": f"0x{patch.left_key:08X}",
                "render_scale": stage.render_scale,
                "right_center": [round(value, 6) for value in stage.right_center],
                "left_center": [round(value, 6) for value in stage.left_center],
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
        right_bounds = nstge_bounds(verify_nstge.get_record(patch.right_key).payload)
        left_bounds = nstge_bounds(verify_nstge.get_record(patch.left_key).payload)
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
            "right_bounds": {key: round(float(value), 6) for key, value in right_bounds.items() if isinstance(value, (int, float))},
            "left_bounds": {key: round(float(value), 6) for key, value in left_bounds.items() if isinstance(value, (int, float))},
            "right_render": rendered_child_summary(effect["children"][0], right_bounds),
            "left_render": rendered_child_summary(effect["children"][1], left_bounds),
        }

    preview_path = output_dir / "preview.png"
    make_preview(preview_rows, preview_path)
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(
        json.dumps(
            {
                "note": "Golden Wings style 11 only. Ghidra-confirmed effects 7156..7165 are rebuilt from the opaque Golden template child, with full-UV per-stage Golden geometry records whose embedded material refs are rebound to the matching Golden texture keys. Each half-wing has an explicit rendered center; custom Golden artwork is assigned to the viewer side used by the client transform. FUN_00498c14 gates the secondary +0x9c rotation track on prefix byte +0x5f, so custom Golden disables that gate and flattens Z depth to avoid side-on movement/clipping.",
                "source_data_dir": str(args.data_dir),
                "reference_dir": str(args.reference_dir),
                "geometry_template_right": f"0x{STOCK_RIGHT_GEOMETRY_KEY:08X}",
                "geometry_template_left": f"0x{STOCK_LEFT_GEOMETRY_KEY:08X}",
                "geometry_depth_scale": GEOMETRY_DEPTH_SCALE,
                "side_local_half_size": SIDE_LOCAL_HALF_SIZE,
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
