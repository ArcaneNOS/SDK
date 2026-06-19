#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import shutil
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

try:
    from nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect
except ImportError:  # pragma: no cover
    from scripts.modding.nseff_inspector import (
        NtDataArchive,
        build_nt_data_archive,
        decode_nseff_effect,
        encode_nseff_effect,
    )


DEFAULT_DATA_DIR = Path(r"C:\Users\Erwann\Documents\client-files")
DEFAULT_OFFICIAL_DIR = Path(r"C:\Nostale\NostaleData")
DEFAULT_OUTPUT_DIR = Path(r"C:\Users\Erwann\Documents\SDK\Debug\centered_custom_wing_attachment_20260618")

VERTEX_COUNT_OFFSET = 0x34
VERTEX_ARRAY_OFFSET = 0x36
VERTEX_POSITION_STRIDE = 12
CUSTOM_WING_RENDER_KEY_PREFIX = 0x4FB00000
HIDDEN_RENDER_KEY = 0xFFFFFFFF
TARGET_CENTER = (0.0, 0.42, 0.18)
MIN_RENDERED_BOTTOM_Y = -0.22


@dataclass(frozen=True)
class EffectGroup:
    label: str
    ids: range
    official_start: int


EFFECT_GROUPS: tuple[EffectGroup, ...] = (
    EffectGroup("blue iced onyx", range(7000, 7010), 7146),
    EffectGroup("golden", range(7156, 7166), 7156),
    EffectGroup("tree", range(8159, 8169), 8159),
    EffectGroup("christmas", range(8378, 8388), 8378),
)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Center custom wing attachment offsets around the player back anchor. "
            "Ghidra verified wing effects attach to owner+0x58 and then flow through "
            "FUN_0049C118 -> FUN_0049CAB0 -> FUN_00499CB8."
        )
    )
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR)
    parser.add_argument("--official-dir", type=Path, default=DEFAULT_OFFICIAL_DIR)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR)
    parser.add_argument("--target-x", type=float, default=TARGET_CENTER[0])
    parser.add_argument("--target-y", type=float, default=TARGET_CENTER[1])
    parser.add_argument("--target-z", type=float, default=TARGET_CENTER[2])
    parser.add_argument("--apply", action="store_true", help="Copy generated NSeffData.NOS back to --data-dir.")
    parser.add_argument("--copy-to", type=Path, action="append", default=[])
    return parser.parse_args()


def unpack_floats(payload: bytes) -> tuple[float, ...]:
    if len(payload) % 4 != 0:
        raise ValueError(f"float payload length must be divisible by 4, got {len(payload)}")
    return struct.unpack("<" + "f" * (len(payload) // 4), payload)


def pack_floats(values: Iterable[float]) -> bytes:
    values = tuple(values)
    return struct.pack("<" + "f" * len(values), *values)


def triplets(payload: bytes) -> list[tuple[float, float, float]]:
    values = unpack_floats(payload)
    if len(values) % 3 != 0:
        raise ValueError(f"triplet payload must contain 3-float groups, got {len(values)} floats")
    return [tuple(values[index : index + 3]) for index in range(0, len(values), 3)]


def average_triplet(payload: bytes) -> tuple[float, float, float]:
    values = triplets(payload)
    if not values:
        raise ValueError("cannot average an empty triplet payload")
    return tuple(sum(item[axis] for item in values) / len(values) for axis in range(3))


def shift_offset_triplets_to_average_target(
    payload: bytes,
    *,
    mesh_center: tuple[float, float, float],
    scale: tuple[float, float, float],
    target_center: tuple[float, float, float],
) -> bytes:
    offsets = triplets(payload)
    if not offsets:
        return payload

    current_average = tuple(
        sum(mesh_center[axis] * scale[axis] + offset[axis] for offset in offsets) / len(offsets)
        for axis in range(3)
    )
    delta = tuple(target_center[axis] - current_average[axis] for axis in range(3))
    shifted: list[float] = []
    for offset in offsets:
        shifted.extend(offset[axis] + delta[axis] for axis in range(3))
    return pack_floats(shifted)


def nstge_bounds(payload: bytes) -> dict[str, float | int]:
    vertex_count = struct.unpack_from("<H", payload, VERTEX_COUNT_OFFSET)[0]
    if vertex_count <= 0 or VERTEX_ARRAY_OFFSET + vertex_count * VERTEX_POSITION_STRIDE > len(payload):
        raise ValueError(f"invalid NStge vertex table: count={vertex_count}, payload=0x{len(payload):X}")

    points = [
        struct.unpack_from("<fff", payload, VERTEX_ARRAY_OFFSET + index * VERTEX_POSITION_STRIDE)
        for index in range(vertex_count)
    ]
    min_x = min(point[0] for point in points)
    max_x = max(point[0] for point in points)
    min_y = min(point[1] for point in points)
    max_y = max(point[1] for point in points)
    min_z = min(point[2] for point in points)
    max_z = max(point[2] for point in points)
    return {
        "vertex_count": vertex_count,
        "min_x": min_x,
        "max_x": max_x,
        "min_y": min_y,
        "max_y": max_y,
        "min_z": min_z,
        "max_z": max_z,
        "center_x": (min_x + max_x) / 2.0,
        "center_y": (min_y + max_y) / 2.0,
        "center_z": (min_z + max_z) / 2.0,
        "width_x": max_x - min_x,
        "height_y": max_y - min_y,
        "depth_z": max_z - min_z,
    }


def rounded_triplet(values: tuple[float, float, float]) -> list[float]:
    return [round(value, 6) for value in values]


def rounded_bounds(values: dict[str, float | int]) -> dict[str, float | int]:
    return {key: round(value, 6) if isinstance(value, float) else value for key, value in values.items()}


def normalized_target_center(
    official_center: tuple[float, float, float] | None,
    fallback_center: tuple[float, float, float],
) -> tuple[float, float, float]:
    if official_center is None:
        return fallback_center
    return (
        fallback_center[0],
        max(fallback_center[1], official_center[1]),
        fallback_center[2],
    )


def is_visible_wing_attachment_child(child: dict[str, object]) -> bool:
    render_key = int(child["raw_u32_10"])
    return (
        render_key != HIDDEN_RENDER_KEY
        and child.get("u8_04") == 0
        and child.get("kind_u8_18") == 0
    )


def is_visible_custom_wing_child(child: dict[str, object]) -> bool:
    render_key = int(child["raw_u32_10"])
    return is_visible_wing_attachment_child(child) and (render_key & 0xFFFF0000) == CUSTOM_WING_RENDER_KEY_PREFIX


def is_visible_official_wing_body_child(child: dict[str, object]) -> bool:
    render_key = int(child["raw_u32_10"])
    return is_visible_wing_attachment_child(child) and (render_key & 0xFFFF0000) == CUSTOM_WING_RENDER_KEY_PREFIX


def fixup_segment(child: dict[str, object], fixup_key: str, label: str) -> dict[str, object] | None:
    fixup = child.get(fixup_key)
    if not isinstance(fixup, dict):
        return None
    for segment in fixup.get("segments", []):
        if segment.get("label") == label:
            return segment
    return None


def segment_payload(segment: dict[str, object]) -> bytes:
    return bytes.fromhex(str(segment["data_bytes_hex"]))


def set_segment_payload(segment: dict[str, object], payload: bytes) -> None:
    segment["data_bytes_hex"] = payload.hex(" ", 1)


def effective_average_center(
    *,
    offset_payload: bytes,
    mesh_center: tuple[float, float, float],
    scale: tuple[float, float, float],
) -> tuple[float, float, float]:
    offsets = triplets(offset_payload)
    return tuple(
        sum(mesh_center[axis] * scale[axis] + offset[axis] for offset in offsets) / len(offsets)
        for axis in range(3)
    )


def rendered_child_min_y(
    *,
    offset_payload: bytes,
    mesh_min_y: float,
    scale_y: float,
) -> float:
    return min(mesh_min_y * scale_y + offset[1] for offset in triplets(offset_payload))


def adjusted_target_center_for_rendered_floor(
    target_center: tuple[float, float, float],
    *,
    before_center: tuple[float, float, float],
    rendered_min_y: float,
    min_rendered_bottom_y: float = MIN_RENDERED_BOTTOM_Y,
) -> tuple[float, float, float]:
    shifted_min_y = rendered_min_y + (target_center[1] - before_center[1])
    if shifted_min_y >= min_rendered_bottom_y:
        return target_center
    return (
        target_center[0],
        target_center[1] + (min_rendered_bottom_y - shifted_min_y),
        target_center[2],
    )


def official_child_centers_by_effect(
    official_dir: Path,
    fallback_center: tuple[float, float, float],
) -> dict[int, list[tuple[float, float, float]]]:
    if not (official_dir / "NSeffData.NOS").exists() or not (official_dir / "NStgeData.NOS").exists():
        return {}

    nseff = NtDataArchive.from_path(official_dir / "NSeffData.NOS")
    nstge = NtDataArchive.from_path(official_dir / "NStgeData.NOS")
    targets: dict[int, list[tuple[float, float, float]]] = {}

    for group in EFFECT_GROUPS:
        for effect_id in group.ids:
            official_effect_id = group.official_start + (effect_id - min(group.ids))
            effect = decode_nseff_effect(nseff.get_record(official_effect_id), export=True)
            centers: list[tuple[float, float, float]] = []

            for child in effect["children"]:
                render_key = int(child["raw_u32_10"])
                if not is_visible_official_wing_body_child(child):
                    continue

                scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
                offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
                if scale_segment is None or offset_segment is None:
                    continue

                try:
                    bounds = nstge_bounds(nstge.get_record(render_key).payload)
                    center = effective_average_center(
                        offset_payload=segment_payload(offset_segment),
                        mesh_center=(
                            float(bounds["center_x"]),
                            float(bounds["center_y"]),
                            float(bounds["center_z"]),
                        ),
                        scale=average_triplet(segment_payload(scale_segment)),
                    )
                except Exception:
                    continue

                centers.append(normalized_target_center(center, fallback_center))

            if centers:
                targets[effect_id] = centers

    return targets


def target_for_child(
    official_targets: dict[int, list[tuple[float, float, float]]],
    effect_id: int,
    visible_child_order: int,
    fallback_center: tuple[float, float, float],
    *,
    prefer_highest: bool = False,
) -> tuple[tuple[float, float, float], str]:
    centers = official_targets.get(effect_id)
    if not centers:
        return fallback_center, "fallback"
    if prefer_highest:
        highest = max(centers, key=lambda item: item[1])
        return highest, "official_highest_child"
    if visible_child_order < len(centers):
        return centers[visible_child_order], "official_child"

    highest = max(centers, key=lambda item: item[1])
    return highest, "official_highest_child"


def patch_effects(
    data_dir: Path,
    fallback_center: tuple[float, float, float],
    official_dir: Path,
) -> tuple[bytes, dict[str, object]]:
    nseff = NtDataArchive.from_path(data_dir / "NSeffData.NOS")
    nstge = NtDataArchive.from_path(data_dir / "NStgeData.NOS")
    official_targets = official_child_centers_by_effect(official_dir, fallback_center)

    replacements: dict[int, bytes] = {}
    manifest: dict[str, object] = {
        "reason": (
            "Ghidra MCP verified the wing display path passes EBX as the wing object, "
            "stores the display id at wing+0x10, passes ESI as owner to FUN_005A14E4, "
            "and FUN_0049C118 anchors owned effects at owner+0x58. This patch moves "
            "visible custom-wing child offsets so their average rendered center sits "
            "on the middle/back of that owner anchor."
        ),
        "data_dir": str(data_dir),
        "fallback_center": rounded_triplet(fallback_center),
        "official_dir": str(official_dir),
        "patched_children": [],
        "skipped_children": [],
    }

    for group in EFFECT_GROUPS:
        for effect_id in group.ids:
            effect = decode_nseff_effect(nseff.get_record(effect_id), export=True)
            changed = False
            visible_child_order = 0
            visible_custom_child_count = sum(1 for child in effect["children"] if is_visible_custom_wing_child(child))
            prefer_highest_target = visible_custom_child_count <= 2

            for index, child in enumerate(effect["children"]):
                render_key = int(child["raw_u32_10"])
                if not is_visible_custom_wing_child(child):
                    continue
                target_center, target_source = target_for_child(
                    official_targets,
                    effect_id,
                    visible_child_order,
                    fallback_center,
                    prefer_highest=prefer_highest_target,
                )
                visible_child_order += 1

                scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
                offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
                if scale_segment is None or offset_segment is None:
                    manifest["skipped_children"].append(
                        {
                            "effect_id": effect_id,
                            "child_index": index,
                            "render_key": f"0x{render_key:08X}",
                            "reason": "missing scale or offset segment",
                        }
                    )
                    continue

                offset_payload = segment_payload(offset_segment)
                if not offset_payload:
                    continue

                try:
                    bounds = nstge_bounds(nstge.get_record(render_key).payload)
                except Exception as exc:
                    manifest["skipped_children"].append(
                        {
                            "effect_id": effect_id,
                            "child_index": index,
                            "render_key": f"0x{render_key:08X}",
                            "reason": str(exc),
                        }
                    )
                    continue

                scale = average_triplet(segment_payload(scale_segment))
                mesh_center = (
                    float(bounds["center_x"]),
                    float(bounds["center_y"]),
                    float(bounds["center_z"]),
                )
                before_center = effective_average_center(
                    offset_payload=offset_payload,
                    mesh_center=mesh_center,
                    scale=scale,
                )
                target_center = adjusted_target_center_for_rendered_floor(
                    target_center,
                    before_center=before_center,
                    rendered_min_y=rendered_child_min_y(
                        offset_payload=offset_payload,
                        mesh_min_y=float(bounds["min_y"]),
                        scale_y=scale[1],
                    ),
                )
                shifted_payload = shift_offset_triplets_to_average_target(
                    offset_payload,
                    mesh_center=mesh_center,
                    scale=scale,
                    target_center=target_center,
                )
                after_center = effective_average_center(
                    offset_payload=shifted_payload,
                    mesh_center=mesh_center,
                    scale=scale,
                )

                if shifted_payload != offset_payload:
                    set_segment_payload(offset_segment, shifted_payload)
                    changed = True

                manifest["patched_children"].append(
                    {
                        "group": group.label,
                        "effect_id": effect_id,
                        "child_index": index,
                        "render_key": f"0x{render_key:08X}",
                        "target_source": target_source,
                        "target_center": rounded_triplet(target_center),
                        "mesh_bounds": rounded_bounds(bounds),
                        "scale_average": rounded_triplet(scale),
                        "before_center": rounded_triplet(before_center),
                        "after_center": rounded_triplet(after_center),
                    }
                )

            if changed:
                replacements[effect_id] = encode_nseff_effect(effect, target_id=effect_id)

    manifest["verify"] = {
        "effect_replacements": len(replacements),
        "patched_child_count": len(manifest["patched_children"]),
        "official_target_effects": len(official_targets),
        "target_y_min": round(min(row["target_center"][1] for row in manifest["patched_children"]), 6),
        "target_y_max": round(max(row["target_center"][1] for row in manifest["patched_children"]), 6),
        "target_effect_ranges": {
            group.label: [min(group.ids), max(group.ids)] for group in EFFECT_GROUPS
        },
    }
    return build_nt_data_archive(nseff, replacements), manifest


def copy_outputs(outputs: Iterable[Path], destinations: Iterable[Path]) -> None:
    for destination in destinations:
        destination.mkdir(parents=True, exist_ok=True)
        for output in outputs:
            shutil.copy2(output, destination / output.name)


def main() -> int:
    args = parse_args()
    data_dir = args.data_dir.resolve()
    output_dir = args.output_dir.resolve()
    official_dir = args.official_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    fallback_center = (args.target_x, args.target_y, args.target_z)

    nseff_bytes, manifest = patch_effects(data_dir, fallback_center, official_dir)

    nseff_output = output_dir / "NSeffData.NOS"
    nstge_output = output_dir / "NStgeData.NOS"
    manifest_path = output_dir / "manifest.json"
    nseff_output.write_bytes(nseff_bytes)
    shutil.copy2(data_dir / "NStgeData.NOS", nstge_output)
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    destinations = list(args.copy_to)
    if args.apply:
        destinations.append(data_dir)
    copy_outputs((nseff_output, nstge_output), destinations)

    print(f"Wrote {nseff_output}")
    print(f"Wrote {nstge_output}")
    print(f"Wrote {manifest_path}")
    for destination in destinations:
        print(f"Copied NSeffData.NOS and NStgeData.NOS to {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
