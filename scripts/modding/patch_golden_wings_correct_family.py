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
UV_MARGIN = 4
UV_BOTTOM_MARGIN = 10
CUSTOM_GEOMETRY_X_SCALE = 0.55
CUSTOM_GEOMETRY_Z_SCALE = 0.25
# Ghidra FUN_00498c14 applies child+0x60 through FUN_004987dc before drawing
# child+0x10. Keep this transform uniform for custom Golden bodies; non-uniform
# scale made motion look skewed compared with Tree and Christmas wings.
CUSTOM_GEOMETRY_ANCHOR_STAGE_BY_STAGE = {
    "1-4": "1-4",
    "5-8": "1-4",
}
CUSTOM_BOTTOM_EXTENSION_BY_STAGE = {
    "12": 0.16,
    "13": 0.22,
    "14": 0.30,
    "15-20": 0.38,
}
GOLDEN_RENDER_CENTER_Z = 0.25
GOLDEN_RENDER_DEPTH_MULTIPLIER = 1.35
# Working Tree and Christmas custom wings keep a single native body, disable
# +0x5f, and use uniform +0x60 scale. For Golden, widen/size the generated
# NStge geometry itself and keep +0x60 uniform so movement stays native-looking.
GOLDEN_RENDER_TARGET_BY_STAGE: dict[str, tuple[float, float, float]] = {
    # stage: (render_width, render_height, render_center_y)
    "1-4": (1.45, 0.92, 0.175),
    "5-8": (1.75, 1.05, 0.189),
    "9-10": (2.55, 1.36, 0.224),
    "11": (2.60, 1.40, 0.224),
    "12": (2.70, 1.45, 0.224),
    "13": (2.75, 1.50, 0.231),
    "14": (2.80, 1.52, 0.238),
    "15-20": (2.90, 1.55, 0.245),
}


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
    template_effect_id: int
    stage_label: str
    render_key: int
    texture_key: int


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
    EffectPatch(7156, 8159, "1-4", 0x4FB07406, 0x4FB07406),
    EffectPatch(7157, 8160, "1-4", 0x4FB07407, 0x4FB07407),
    EffectPatch(7158, 8161, "5-8", 0x4FB0740E, 0x4FB0740E),
    EffectPatch(7159, 8162, "5-8", 0x4FB0740F, 0x4FB0740F),
    EffectPatch(7160, 8163, "9-10", 0x4FB07416, 0x4FB07416),
    EffectPatch(7161, 8164, "11", 0x4FB0741E, 0x4FB0741E),
    EffectPatch(7162, 8165, "12", 0x4FB07426, 0x4FB07426),
    EffectPatch(7163, 8166, "13", 0x4FB0742E, 0x4FB0742E),
    EffectPatch(7164, 8167, "14", 0x4FB07436, 0x4FB07436),
    EffectPatch(7165, 8168, "15-20", 0x4FB0743E, 0x4FB0743E),
)


# Golden Eagle is style 0x05. Its low-tier stock script used the same right-side
# texture for both paired Tree bodies, so +3/+4 sampled transparent pixels.
GOLDEN_EAGLE_EFFECTS: tuple[EffectPatch, ...] = (
    EffectPatch(8118, 8159, "1-4", 0x4FB07406, 0x4FB07406),
    EffectPatch(8117, 8160, "1-4", 0x4FB07407, 0x4FB07407),
    EffectPatch(8116, 8161, "5-8", 0x4FB0740E, 0x4FB0740E),
    EffectPatch(8115, 8162, "5-8", 0x4FB0740F, 0x4FB0740F),
    EffectPatch(8114, 8163, "9-10", 0x4FB07416, 0x4FB07416),
    EffectPatch(8113, 8164, "11", 0x4FB0741E, 0x4FB0741E),
    EffectPatch(8112, 8165, "12", 0x4FB07426, 0x4FB07426),
    EffectPatch(8111, 8166, "13", 0x4FB0742E, 0x4FB0742E),
    EffectPatch(8110, 8167, "14", 0x4FB07436, 0x4FB07436),
    EffectPatch(8109, 8168, "15-20", 0x4FB0743E, 0x4FB0743E),
)


TARGET_EFFECT_PATCHES: tuple[EffectPatch, ...] = GOLDEN_WING_EFFECTS + GOLDEN_EAGLE_EFFECTS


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
    target_bbox: tuple[int, int, int, int],
    vertical_offset: int,
) -> Image.Image:
    source = prepare_reference(source)
    crop = source.crop(strong_alpha_bbox(source))
    left, top, right, bottom = shift_bbox_down(target_bbox, vertical_offset)
    target_width = right - left
    target_height = bottom - top
    scale = min(target_width / crop.width, target_height / crop.height)
    resized = crop.resize(
        (max(1, round(crop.width * scale)), max(1, round(crop.height * scale))),
        Image.Resampling.LANCZOS,
    )

    canvas = Image.new("RGBA", (256, 256), (0, 0, 0, 0))
    x_pos = left + (target_width - resized.width) // 2
    y_pos = top + (target_height - resized.height) // 2
    x_pos = max(0, min(canvas.width - resized.width, x_pos))
    y_pos = max(0, min(canvas.height - resized.height, y_pos))
    canvas.alpha_composite(resized, (x_pos, y_pos))
    return canvas


def shift_bbox_down(bbox: tuple[int, int, int, int], amount: int, *, canvas_height: int = 256) -> tuple[int, int, int, int]:
    left, top, right, bottom = bbox
    clamped = max(-top, min(amount, canvas_height - bottom))
    return left, top + clamped, right, bottom + clamped


def uv_pixel_bbox(payload: bytes, texture_size: tuple[int, int]) -> tuple[int, int, int, int]:
    width, height = texture_size
    uvs = nstge_uvs(payload)
    xs = [round(max(0, min(UV_COORD_MAX, u)) / UV_COORD_MAX * (width - 1)) for u, _ in uvs]
    ys = [round(max(0, min(UV_COORD_MAX, v)) / UV_COORD_MAX * (height - 1)) for _, v in uvs]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def inset_bbox(bbox: tuple[int, int, int, int], *, width: int, height: int) -> tuple[int, int, int, int]:
    left, top, right, bottom = bbox
    left = max(0, left + UV_MARGIN)
    top = max(0, top + UV_MARGIN)
    right = min(width, right - UV_MARGIN)
    bottom = min(height, bottom - UV_BOTTOM_MARGIN)
    if right <= left or bottom <= top:
        raise ValueError(f"invalid UV bbox after inset: {bbox}")
    return left, top, right, bottom


def union_bboxes(boxes: list[tuple[int, int, int, int]]) -> tuple[int, int, int, int]:
    if not boxes:
        raise ValueError("cannot union empty bbox list")
    return (
        min(box[0] for box in boxes),
        min(box[1] for box in boxes),
        max(box[2] for box in boxes),
        max(box[3] for box in boxes),
    )


def bbox_inside(inner: tuple[int, int, int, int] | None, outer: tuple[int, int, int, int]) -> bool:
    if inner is None:
        return False
    return inner[0] >= outer[0] and inner[1] >= outer[1] and inner[2] <= outer[2] and inner[3] <= outer[3]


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


def bind_all_custom_geometry_refs_to_texture(payload: bytes, texture_key: int) -> bytes:
    refs = embedded_custom_refs(payload)
    if not refs:
        raise ValueError("expected at least one embedded custom material ref in NStge body")

    patched = bytearray(payload)
    for offset, _ in refs:
        struct.pack_into("<I", patched, offset, texture_key)
    after = [value for _, value in embedded_custom_refs(bytes(patched))]
    if any(value != texture_key for value in after):
        raise AssertionError(f"failed to bind every custom material ref to 0x{texture_key:08X}: {after}")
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


def extend_bottom_uv_rows(payload: bytes, *, bottom_extension: float) -> bytes:
    patched = bytearray(payload)
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]
    uvs = nstge_uvs(payload)
    min_v = min(v for _, v in uvs)
    max_v = max(v for _, v in uvs)
    lower_band_start = min_v + (max_v - min_v) * 0.75

    for index, (_, v_pos) in enumerate(uvs):
        if v_pos <= lower_band_start:
            continue
        weight = (v_pos - lower_band_start) / max(1.0, max_v - lower_band_start)
        offset = VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE
        x_pos, y_pos, z_pos = struct.unpack_from("<fff", patched, offset)
        y_pos -= bottom_extension * (weight ** 1.15)
        struct.pack_into("<fff", patched, offset, x_pos, y_pos, z_pos)

    update_geometry_header_bounds(patched, payload)
    return bytes(patched)


def scale_geometry_xy_to_size(payload: bytes, *, target_width: float, target_height: float) -> bytes:
    patched = bytearray(payload)
    bounds = nstge_bounds(payload)
    current_width = float(bounds["width_x"])
    current_height = float(bounds["height_y"])
    if current_width <= 0 or current_height <= 0:
        raise ValueError("cannot normalize Golden Wings geometry with empty X/Y bounds")

    x_factor = target_width / current_width
    y_factor = target_height / current_height
    anchor_x = float(bounds["center_x"])
    anchor_y = float(bounds["center_y"])
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]

    for index in range(vertex_count):
        offset = VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE
        x_pos, y_pos, z_pos = struct.unpack_from("<fff", patched, offset)
        x_pos = anchor_x + (x_pos - anchor_x) * x_factor
        y_pos = anchor_y + (y_pos - anchor_y) * y_factor
        struct.pack_into("<fff", patched, offset, x_pos, y_pos, z_pos)

    update_geometry_header_bounds(patched, payload)
    return bytes(patched)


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


def expand_uvs_to_full_range(patched: bytearray, source_payload: bytes) -> None:
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]
    stock_uvs = nstge_uvs(source_payload)
    min_u = min(u for u, _ in stock_uvs)
    max_u = max(u for u, _ in stock_uvs)
    min_v = min(v for _, v in stock_uvs)
    max_v = max(v for _, v in stock_uvs)
    if min_u == max_u or min_v == max_v:
        raise ValueError("cannot expand a degenerate UV range")

    uv_offset = VERTEX_ARRAY_OFFSET + vertex_count * VERTEX_POSITION_STRIDE
    for index, (u_pos, v_pos) in enumerate(stock_uvs):
        mapped_u = round((u_pos - min_u) * UV_COORD_MAX / (max_u - min_u))
        mapped_v = round((v_pos - min_v) * UV_COORD_MAX / (max_v - min_v))
        struct.pack_into("<hh", patched, uv_offset + index * 4, mapped_u, mapped_v)


def patch_one_body_geometry(payload: bytes, *, texture_key: int) -> bytes:
    patched = bytearray(bind_all_custom_geometry_refs_to_texture(payload, texture_key))
    vertex_count = struct.unpack_from("<H", patched, VERTEX_COUNT_OFFSET)[0]
    source_bounds = nstge_bounds(payload)
    center_x = float(source_bounds["center_x"])
    center_z = float(source_bounds["center_z"])

    for index in range(vertex_count):
        offset = VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE
        x_pos, y_pos, z_pos = struct.unpack_from("<fff", patched, offset)
        struct.pack_into(
            "<fff",
            patched,
            offset,
            center_x + (x_pos - center_x) * CUSTOM_GEOMETRY_X_SCALE,
            y_pos,
            center_z + (z_pos - center_z) * CUSTOM_GEOMETRY_Z_SCALE,
        )

    expand_uvs_to_full_range(patched, payload)
    update_geometry_header_bounds(patched, payload)

    coverage = uv_coverage(bytes(patched))
    if coverage["width_u"] < MIN_UV_COVERAGE or coverage["height_v"] < MIN_UV_COVERAGE:
        raise AssertionError(f"Golden Wings custom body UV coverage is too small: {coverage}")
    bounds = nstge_bounds(bytes(patched))
    if float(bounds["depth_z"]) < MIN_GEOMETRY_DEPTH:
        raise AssertionError(f"Golden Wings custom body depth is too small: {bounds['depth_z']}")
    if any(value < 0.65 for value in nstge_triangle_normal_z_values(bytes(patched))):
        raise AssertionError("Golden Wings custom body has back-facing triangles")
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
    render_scale_xyz: tuple[float, float, float],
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
    new_scales = [render_scale_xyz for _ in old_scales]
    new_offsets = [
        tuple(target_center[axis] - mesh_center[axis] * render_scale_xyz[axis] for axis in range(3))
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


def set_single_u32_fixup(child: dict[str, object], fixup_key: str, value: int) -> None:
    fixup = child[fixup_key]
    header = bytearray(bytes.fromhex(str(fixup["raw_header_hex"])))
    if len(header) != 0x0C:
        raise ValueError(f"{fixup_key} header must be 0x0C bytes, got {len(header)}")

    struct.pack_into("<I", header, 0x00, 1)
    fixup["raw_header_hex"] = header.hex(" ", 1)
    fixup["count"] = 1
    fixup["segments"] = [
        {
            "label": f"{fixup_key}.part0",
            "count": 1,
            "index_offset": None,
            "index_item_size": 2,
            "index_bytes_hex": "00 00",
            "data_offset": None,
            "data_item_size": 4,
            "data_bytes_hex": struct.pack("<I", value).hex(" ", 1),
        }
    ]


def build_effect_from_template(
    template_effect: dict[str, object],
    *,
    target_effect_id: int,
    render_key: int,
    texture_key: int,
    geometry_bounds: dict[str, float | int],
    render_scale_xyz: tuple[float, float, float],
    target_center: tuple[float, float, float],
) -> bytes:
    patched = copy.deepcopy(template_effect)
    if not patched["children"]:
        raise ValueError(f"template effect {template_effect['effect_id']} needs at least one visible child")
    # Ghidra FUN_00498c14 renders dword child+0x10 as the geometry key and
    # resolves child+0x90 as the texture replacement. The working Tree and
    # Christmas custom wings keep a single native wing body and swap only +0x90.
    patched["children"] = [copy.deepcopy(patched["children"][0])]
    child = patched["children"][0]
    patch_child_render_key(child, render_key)
    disable_secondary_motion_transform(child)
    set_single_u32_fixup(child, "fixup_90", texture_key)
    retune_child_scale_to_center(
        child,
        bounds=geometry_bounds,
        render_scale_xyz=render_scale_xyz,
        target_center=target_center,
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

    nseff_path = args.data_dir / "NSeffData.NOS"
    nseff_archive = NtDataArchive.from_path(nseff_path)
    nstge_archive = NtDataArchive.from_path(args.data_dir / "NStgeData.NOS")
    geometry_replacements: dict[int, bytes] = {}
    geometry_by_effect: dict[int, dict[str, object]] = {}
    layout_by_stage: dict[str, dict[str, object]] = {}
    first_patch_by_stage: dict[str, EffectPatch] = {}
    for patch in GOLDEN_WING_EFFECTS:
        first_patch_by_stage.setdefault(patch.stage_label, patch)

    for patch in GOLDEN_WING_EFFECTS:
        template_effect = decode_nseff_effect(nseff_archive.get_record(patch.template_effect_id), export=True)
        template_child = template_effect["children"][0]
        source_render_key = int(template_child["raw_u32_10"])
        source_payload = nstge_archive.get_record(source_render_key).payload
        source_bounds = nstge_bounds(source_payload)
        geometry_stage_label = CUSTOM_GEOMETRY_ANCHOR_STAGE_BY_STAGE.get(patch.stage_label, patch.stage_label)
        geometry_anchor_patch = first_patch_by_stage[geometry_stage_label]
        geometry_template_effect = decode_nseff_effect(
            nseff_archive.get_record(geometry_anchor_patch.template_effect_id),
            export=True,
        )
        geometry_source_render_key = int(geometry_template_effect["children"][0]["raw_u32_10"])
        geometry_source_payload = nstge_archive.get_record(geometry_source_render_key).payload
        custom_payload = patch_one_body_geometry(geometry_source_payload, texture_key=patch.texture_key)
        placement_bounds = nstge_bounds(custom_payload)
        bottom_extension = CUSTOM_BOTTOM_EXTENSION_BY_STAGE.get(patch.stage_label, 0.0)
        if bottom_extension > 0:
            custom_payload = extend_bottom_uv_rows(custom_payload, bottom_extension=bottom_extension)
        extended_bounds = nstge_bounds(custom_payload)
        target_width, target_height, target_center_y = GOLDEN_RENDER_TARGET_BY_STAGE[patch.stage_label]
        pre_normalize_bounds = nstge_bounds(custom_payload)
        custom_payload = scale_geometry_xy_to_size(
            custom_payload,
            target_width=target_width,
            target_height=target_height,
        )
        normalized_bounds = nstge_bounds(custom_payload)
        geometry_x_scale_factor = float(normalized_bounds["width_x"]) / float(pre_normalize_bounds["width_x"])
        geometry_y_scale_factor = float(normalized_bounds["height_y"]) / float(pre_normalize_bounds["height_y"])
        custom_bounds = nstge_bounds(custom_payload)
        geometry_replacements[patch.render_key] = custom_payload

        template_summary = rendered_child_summary(template_child, source_bounds)
        render_scale_xyz = (1.0, 1.0, 1.0)
        template_center = tuple(float(value) for value in template_summary["render_center"])
        geometry_by_effect[patch.target_effect_id] = {
            "template_effect": template_effect,
            "source_render_key": source_render_key,
            "geometry_source_render_key": geometry_source_render_key,
            "render_key": patch.render_key,
            "texture_key": patch.texture_key,
            "custom_bounds": custom_bounds,
            "placement_bounds": placement_bounds,
            "extended_bounds": extended_bounds,
            "bottom_extension": bottom_extension,
            "geometry_x_scale_factor": geometry_x_scale_factor,
            "geometry_y_scale_factor": geometry_y_scale_factor,
            "render_scale_xyz": render_scale_xyz,
            "target_render_width": target_width,
            "target_render_height": target_height,
            "target_center": (
                template_center[0],
                target_center_y,
                GOLDEN_RENDER_CENTER_Z,
            ),
            "uv_bbox": uv_pixel_bbox(custom_payload, (256, 256)),
        }

    for stage in TEXTURE_STAGES:
        stage_patches = [patch for patch in GOLDEN_WING_EFFECTS if patch.stage_label == stage.label]
        uv_bbox = union_bboxes([geometry_by_effect[patch.target_effect_id]["uv_bbox"] for patch in stage_patches])
        target_bbox = inset_bbox(uv_bbox, width=256, height=256)
        layout_by_stage[stage.label] = {
            "template_effect_ids": [patch.template_effect_id for patch in stage_patches],
            "render_keys": [patch.render_key for patch in stage_patches],
            "uv_bbox": uv_bbox,
            "target_bbox": target_bbox,
        }

    for stage in TEXTURE_STAGES:
        layout = layout_by_stage[stage.label]
        target_bbox = layout["target_bbox"]
        right_ref = Image.open(args.reference_dir / f"{stage.source_prefix} right.png").convert("RGBA")
        left_ref = Image.open(args.reference_dir / f"{stage.source_prefix} left.png").convert("RGBA")
        right_image = fit_reference_to_layout(
            right_ref,
            target_bbox=target_bbox,
            vertical_offset=args.vertical_offset,
        )
        left_image = fit_reference_to_layout(
            left_ref,
            target_bbox=target_bbox,
            vertical_offset=args.vertical_offset,
        )
        shifted_target_bbox = shift_bbox_down(target_bbox, args.vertical_offset)
        right_alpha_bbox = right_image.getchannel("A").getbbox()
        left_alpha_bbox = left_image.getchannel("A").getbbox()
        if not bbox_inside(right_alpha_bbox, shifted_target_bbox):
            raise AssertionError(f"{stage.label} right texture bbox {right_alpha_bbox} escapes UV target {shifted_target_bbox}")
        if not bbox_inside(left_alpha_bbox, shifted_target_bbox):
            raise AssertionError(f"{stage.label} left texture bbox {left_alpha_bbox} escapes UV target {shifted_target_bbox}")

        update_texture(data_dir=args.data_dir, archives=archives, key=stage.right_key, template_key=stage.template_right_key, image=right_image)
        update_texture(data_dir=args.data_dir, archives=archives, key=stage.left_key, template_key=stage.template_left_key, image=left_image)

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
                "template_effect_ids": layout["template_effect_ids"],
                "render_keys": [f"0x{key:08X}" for key in layout["render_keys"]],
                "uv_bbox": list(layout["uv_bbox"]),
                "target_bbox": list(target_bbox),
                "shifted_target_bbox": list(shifted_target_bbox),
                "vertical_offset_px": args.vertical_offset,
                "right_alpha_bbox": list(right_alpha_bbox or ()),
                "left_alpha_bbox": list(left_alpha_bbox or ()),
            }
        )

    outputs: dict[str, str] = {}
    for source_path, archive in sorted(archives.items()):
        output_path = output_dir / source_path.name
        archive.save_as(output_path)
        outputs[source_path.name] = str(output_path)
        print(f"Wrote {output_path}")

    nstge_output = output_dir / "NStgeData.NOS"
    nstge_output.write_bytes(build_nt_data_archive(nstge_archive, geometry_replacements))
    outputs["NStgeData.NOS"] = str(nstge_output)
    print(f"Wrote {nstge_output}")
    verify_nstge_archive = NtDataArchive.from_path(nstge_output)

    replacements: dict[int, bytes] = {}
    effect_manifest: list[dict[str, object]] = []
    for patch in GOLDEN_WING_EFFECTS:
        geometry = geometry_by_effect[patch.target_effect_id]
        replacements[patch.target_effect_id] = build_effect_from_template(
            geometry["template_effect"],
            target_effect_id=patch.target_effect_id,
            render_key=patch.render_key,
            texture_key=patch.texture_key,
            geometry_bounds=geometry["custom_bounds"],
            render_scale_xyz=geometry["render_scale_xyz"],
            target_center=geometry["target_center"],
        )
        effect_manifest.append(
            {
                "target_effect_id": patch.target_effect_id,
                "template_effect_id": patch.template_effect_id,
                "stage": patch.stage_label,
                "source_render_key": f"0x{geometry['source_render_key']:08X}",
                "geometry_source_render_key": f"0x{geometry['geometry_source_render_key']:08X}",
                "custom_render_key": f"0x{patch.render_key:08X}",
                "texture_key": f"0x{patch.texture_key:08X}",
                "render_scale_xyz": [round(float(value), 6) for value in geometry["render_scale_xyz"]],
                "bottom_extension": round(float(geometry["bottom_extension"]), 6),
                "geometry_x_scale_factor": round(float(geometry["geometry_x_scale_factor"]), 6),
                "geometry_y_scale_factor": round(float(geometry["geometry_y_scale_factor"]), 6),
                "target_render_width": round(float(geometry["target_render_width"]), 6),
                "target_render_height": round(float(geometry["target_render_height"]), 6),
            }
        )

    nseff_output = output_dir / "NSeffData.NOS"
    nseff_output.write_bytes(build_nt_data_archive(nseff_archive, replacements))
    outputs["NSeffData.NOS"] = str(nseff_output)
    print(f"Wrote {nseff_output}")

    verify_archive = NtDataArchive.from_path(nseff_output)
    verify = {}
    low_upgrade_body_ratios: dict[int, float] = {}
    for patch in GOLDEN_WING_EFFECTS:
        effect = decode_nseff_effect(verify_archive.get_record(patch.target_effect_id), export=True)
        if len(effect["children"]) != 1:
            raise AssertionError(f"effect {patch.target_effect_id} must be one-body, got {len(effect['children'])} children")
        child = effect["children"][0]
        prefix = bytes.fromhex(str(child["raw_prefix_hex"]))
        if prefix[0x5F] != 0:
            raise AssertionError(f"effect {patch.target_effect_id} kept secondary motion gate +0x5f enabled")
        texture_segments = child["fixup_90"]["segments"]
        if child["fixup_90"]["count"] != 1 or not texture_segments:
            raise AssertionError(f"effect {patch.target_effect_id} must carry one +0x90 texture override")
        texture_value = struct.unpack_from("<I", bytes.fromhex(texture_segments[0]["data_bytes_hex"]), 0)[0]
        if child["raw_u32_10"] != patch.render_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} render key 0x{child['raw_u32_10']:08X} "
                f"does not match 0x{patch.render_key:08X}"
            )
        if texture_value != patch.texture_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} texture override 0x{texture_value:08X} "
                f"does not match 0x{patch.texture_key:08X}"
            )
        native_bounds = nstge_bounds(verify_nstge_archive.get_record(child["raw_u32_10"]).payload)
        native_uv_bbox = uv_pixel_bbox(verify_nstge_archive.get_record(child["raw_u32_10"]).payload, (256, 256))
        render_summary = rendered_child_summary(child, native_bounds)
        geometry = geometry_by_effect[patch.target_effect_id]
        bottom_extension = float(geometry["bottom_extension"])
        center_y = float(render_summary["render_center"][1])
        target_width = float(geometry["target_render_width"])
        target_height = float(geometry["target_render_height"])
        target_center_y = float(geometry["target_center"][1])
        if abs(center_y - target_center_y) > 0.01:
            raise AssertionError(
                f"effect {patch.target_effect_id} render center Y drifted: "
                f"{center_y:.6f}, expected {target_center_y:.6f}"
            )
        if bottom_extension > 0 and float(geometry["extended_bounds"]["min_y"]) >= float(geometry["placement_bounds"]["min_y"]):
            raise AssertionError(f"effect {patch.target_effect_id} bottom rows were not extended")
        if patch.target_effect_id in {7156, 7157, 7158, 7159}:
            low_upgrade_body_ratios[patch.target_effect_id] = float(native_bounds["height_y"]) / float(native_bounds["width_x"])
        if native_uv_bbox[2] - native_uv_bbox[0] < 240 or native_uv_bbox[3] - native_uv_bbox[1] < 230:
            raise AssertionError(f"effect {patch.target_effect_id} UV footprint is too small: {native_uv_bbox}")
        scale_x, scale_y, scale_z = (float(value) for value in render_summary["scale"])
        width = float(render_summary["render_width"])
        height = float(render_summary["render_height"])
        if max(abs(scale_x - scale_y), abs(scale_x - scale_z), abs(scale_y - scale_z)) > 0.001:
            raise AssertionError(
                f"effect {patch.target_effect_id} has non-uniform movement scale: "
                f"scale=({scale_x:.6f},{scale_y:.6f},{scale_z:.6f})"
            )
        if abs(width - target_width) > 0.02:
            raise AssertionError(
                f"effect {patch.target_effect_id} width drifted: "
                f"{width:.6f}, expected {target_width:.6f}"
            )
        if abs(height - target_height) > 0.02:
            raise AssertionError(
                f"effect {patch.target_effect_id} height drifted: "
                f"{height:.6f}, expected {target_height:.6f}"
            )
        if width <= height * 1.25:
            raise AssertionError(
                f"effect {patch.target_effect_id} is not wide enough: width={width:.6f}, height={height:.6f}"
            )
        verify[str(patch.target_effect_id)] = {
            "children": len(effect["children"]),
            "native_render_key": f"0x{child['raw_u32_10']:08X}",
            "fixup_60_counts": [segment["count"] for segment in child["fixup_60"]["segments"]],
            "fixup_90_texture_key": f"0x{texture_value:08X}",
            "secondary_motion_gate_5f": prefix[0x5F],
            "native_uv_bbox": list(native_uv_bbox),
            "render_summary": render_summary,
            "native_bounds": {
                key: round(float(value), 6)
                for key, value in native_bounds.items()
                if isinstance(value, (int, float))
            },
        }
    low_upgrade_anchor_ratio = low_upgrade_body_ratios[7156]
    for effect_id, ratio in sorted(low_upgrade_body_ratios.items()):
        if ratio > low_upgrade_anchor_ratio + 0.10:
            raise AssertionError(
                f"effect {effect_id} low-upgrade body became vertical: ratio {ratio:.3f}, "
                f"anchor {low_upgrade_anchor_ratio:.3f}"
            )

    preview_path = output_dir / "preview.png"
    make_preview(preview_rows, preview_path)
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(
        json.dumps(
            {
                "note": "Golden Wings style 11 only. Ghidra FUN_00498c14 renders child+0x10 as the NStge body and resolves child+0x90 as the texture override; FUN_004987dc applies the child+0x60 transform triplets into the render matrix. Effects 7156..7165 are rebuilt from one-body Tree templates with Golden-specific NStge bodies, full-range UVs, normalized X/Y body size, uniform +0x60 scale, stage-specific lower render centers, and disabled +0x5f secondary motion.",
                "source_data_dir": str(args.data_dir),
                "reference_dir": str(args.reference_dir),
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


def first_child(effect: dict[str, object], effect_id: int) -> dict[str, object]:
    children = effect.get("children")
    if not isinstance(children, list) or len(children) != 1:
        raise ValueError(f"effect {effect_id} should have exactly one body child, got {len(children) if isinstance(children, list) else 'none'}")
    child = children[0]
    if not isinstance(child, dict):
        raise ValueError(f"effect {effect_id} child did not decode as a dictionary")
    return child


def tree_body_main() -> None:
    args = parse_args()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    nseff_archive = NtDataArchive.from_path(args.data_dir / "NSeffData.NOS")
    nstge_archive = NtDataArchive.from_path(args.data_dir / "NStgeData.NOS")
    archives: dict[Path, LoadedArchive] = {}
    outputs: dict[str, str] = {}
    texture_manifest: list[dict[str, object]] = []
    effect_manifest: list[dict[str, object]] = []
    preview_rows: list[tuple[str, Image.Image, Image.Image]] = []
    stages_by_label = {stage.label: stage for stage in TEXTURE_STAGES}

    built_texture_keys: set[int] = set()
    for patch in TARGET_EFFECT_PATCHES:
        if patch.texture_key in built_texture_keys:
            continue
        built_texture_keys.add(patch.texture_key)
        stage = stages_by_label[patch.stage_label]
        tree_effect = decode_nseff_effect(nseff_archive.get_record(patch.template_effect_id), export=True)
        tree_child = first_child(tree_effect, patch.template_effect_id)
        tree_render_key = int(tree_child["raw_u32_10"])
        tree_payload = nstge_archive.get_record(tree_render_key).payload
        uv_bbox = uv_pixel_bbox(tree_payload, (256, 256))
        target_bbox = inset_bbox(uv_bbox, width=256, height=256)
        shifted_target_bbox = shift_bbox_down(target_bbox, args.vertical_offset)
        reference = Image.open(args.reference_dir / f"{stage.source_prefix} right.png").convert("RGBA")
        image = fit_reference_to_layout(
            reference,
            target_bbox=target_bbox,
            vertical_offset=args.vertical_offset,
        )
        alpha_bbox = image.getchannel("A").getbbox()
        if not bbox_inside(alpha_bbox, shifted_target_bbox):
            raise AssertionError(
                f"{stage.label} texture bbox {alpha_bbox} escapes Tree-body UV target {shifted_target_bbox}"
            )
        update_texture(
            data_dir=args.data_dir,
            archives=archives,
            key=patch.texture_key,
            template_key=stage.template_left_key if patch.texture_key == stage.left_key else stage.template_right_key,
            image=image,
        )
        preview_rows.append((stage.label, image, image))
        texture_manifest.append(
            {
                "stage": stage.label,
                "target_effect_id": patch.target_effect_id,
                "texture_key": f"0x{patch.texture_key:08X}",
                "source": f"{stage.source_prefix} right.png",
                "tree_effect_id": patch.template_effect_id,
                "tree_render_key": f"0x{tree_render_key:08X}",
                "tree_uv_bbox": list(uv_bbox),
                "target_bbox": list(target_bbox),
                "shifted_target_bbox": list(shifted_target_bbox),
                "alpha_bbox": list(alpha_bbox or ()),
                "vertical_offset_px": args.vertical_offset,
            }
        )

    for source_path, archive in sorted(archives.items()):
        output_path = output_dir / source_path.name
        archive.save_as(output_path)
        outputs[source_path.name] = str(output_path)
        print(f"Wrote {output_path}")

    replacements: dict[int, bytes] = {}
    target_width_by_stage = {
        label: width for label, (width, _height, _center_y) in GOLDEN_RENDER_TARGET_BY_STAGE.items()
    }
    target_center_y_by_stage = {
        label: center_y for label, (_width, _height, center_y) in GOLDEN_RENDER_TARGET_BY_STAGE.items()
    }
    for patch in TARGET_EFFECT_PATCHES:
        tree_effect = decode_nseff_effect(nseff_archive.get_record(patch.template_effect_id), export=True)
        patched = copy.deepcopy(tree_effect)
        child = first_child(patched, patch.template_effect_id)
        tree_render_key = int(child["raw_u32_10"])
        bounds = nstge_bounds(nstge_archive.get_record(tree_render_key).payload)
        target_width = target_width_by_stage[patch.stage_label]
        scale = target_width / float(bounds["width_x"])
        set_single_u32_fixup(child, "fixup_90", patch.texture_key)
        disable_secondary_motion_transform(child)
        transform = retune_child_scale_to_center(
            child,
            bounds=bounds,
            render_scale_xyz=(scale, scale, scale * GOLDEN_RENDER_DEPTH_MULTIPLIER),
            target_center=(0.0, target_center_y_by_stage[patch.stage_label], GOLDEN_RENDER_CENTER_Z),
        )
        replacements[patch.target_effect_id] = encode_nseff_effect(patched, target_id=patch.target_effect_id)
        effect_manifest.append(
            {
                "target_effect_id": patch.target_effect_id,
                "template_effect_id": patch.template_effect_id,
                "stage": patch.stage_label,
                "tree_render_key": f"0x{tree_render_key:08X}",
                "texture_key": f"0x{patch.texture_key:08X}",
                "target_width": round(target_width, 6),
                "target_center_y": round(target_center_y_by_stage[patch.stage_label], 6),
                "target_center_z": round(GOLDEN_RENDER_CENTER_Z, 6),
                **transform,
            }
        )

    nseff_output = output_dir / "NSeffData.NOS"
    nseff_output.write_bytes(build_nt_data_archive(nseff_archive, replacements))
    outputs["NSeffData.NOS"] = str(nseff_output)
    print(f"Wrote {nseff_output}")

    verify_archive = NtDataArchive.from_path(nseff_output)
    verify: dict[str, object] = {}
    for patch in TARGET_EFFECT_PATCHES:
        effect = decode_nseff_effect(verify_archive.get_record(patch.target_effect_id), export=True)
        child = first_child(effect, patch.target_effect_id)
        template_child = first_child(
            decode_nseff_effect(nseff_archive.get_record(patch.template_effect_id), export=True),
            patch.template_effect_id,
        )
        expected_render_key = int(template_child["raw_u32_10"])
        if int(child["raw_u32_10"]) != expected_render_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} render key 0x{int(child['raw_u32_10']):08X} "
                f"does not match Tree body 0x{expected_render_key:08X}"
            )
        prefix = bytes.fromhex(str(child["raw_prefix_hex"]))
        if prefix[0x5F] != 0:
            raise AssertionError(f"effect {patch.target_effect_id} kept secondary motion gate +0x5f enabled")
        texture_segments = child["fixup_90"]["segments"]
        texture_value = struct.unpack_from("<I", bytes.fromhex(texture_segments[0]["data_bytes_hex"]), 0)[0]
        if texture_value != patch.texture_key:
            raise AssertionError(
                f"effect {patch.target_effect_id} texture override 0x{texture_value:08X} "
                f"does not match 0x{patch.texture_key:08X}"
            )
        bounds = nstge_bounds(nstge_archive.get_record(expected_render_key).payload)
        render_summary = rendered_child_summary(child, bounds)
        width = float(render_summary["render_width"])
        depth = float(render_summary["render_depth"])
        center_y = float(render_summary["render_center"][1])
        center_z = float(render_summary["render_center"][2])
        target_width = target_width_by_stage[patch.stage_label]
        target_center_y = target_center_y_by_stage[patch.stage_label]
        if abs(width - target_width) > 0.02:
            raise AssertionError(
                f"effect {patch.target_effect_id} width drifted: {width:.6f}, expected {target_width:.6f}"
            )
        if abs(center_y - target_center_y) > 0.01 or abs(center_z - GOLDEN_RENDER_CENTER_Z) > 0.01:
            raise AssertionError(
                f"effect {patch.target_effect_id} center drifted: "
                f"({center_y:.6f},{center_z:.6f}), expected ({target_center_y:.6f},{GOLDEN_RENDER_CENTER_Z:.6f})"
            )
        if depth < 0.30:
            raise AssertionError(
                f"effect {patch.target_effect_id} still has flat side-view depth {depth:.6f}; "
                "Tree body binding should keep non-flat stock wing depth"
            )
        verify[str(patch.target_effect_id)] = {
            "children": len(effect["children"]),
            "tree_render_key": f"0x{expected_render_key:08X}",
            "texture_key": f"0x{texture_value:08X}",
            "prefix_04_07_18_5c_5f": [prefix[4], prefix[5], prefix[6], prefix[7], prefix[0x18], prefix[0x5C], prefix[0x5F]],
            "render_summary": render_summary,
            "native_bounds": {
                key: round(float(value), 6)
                for key, value in bounds.items()
                if isinstance(value, (int, float))
            },
        }

    preview_path = output_dir / "preview.png"
    make_preview(preview_rows, preview_path)
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(
        json.dumps(
            {
                "note": (
                    "Golden Wings style 11 uses the same proven Tree-body render path as the fixed "
                    "Golden Eagle wings. Ghidra FUN_00498c14 renders child+0x10 as the NStge body, "
                    "child+0x90 as the texture override, and FUN_004987dc applies child+0x60. The old "
                    "Golden generator still wrote custom flat 0x4FB074xx bodies, so changing center_z "
                    "could not fix the side-view stripe. Effects 7156..7165 and 8109..8118 now "
                    "keep Tree body 0x4FB07580..89 render keys and bind Golden textures through fixup_90."
                ),
                "source_data_dir": str(args.data_dir),
                "reference_dir": str(args.reference_dir),
                "center_z": GOLDEN_RENDER_CENTER_Z,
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


main = tree_body_main


if __name__ == "__main__":
    main()
