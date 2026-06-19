#!/usr/bin/env python3
from __future__ import annotations

import argparse
import json
import shutil
from pathlib import Path

from center_custom_wing_attachment import (
    average_triplet,
    effective_average_center,
    fixup_segment,
    is_visible_custom_wing_child,
    nstge_bounds,
    rounded_triplet,
    segment_payload,
    set_segment_payload,
)
from nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect


DEFAULT_DATA_DIR = Path(r"C:\Arcane\NostaleData")
DEFAULT_OUTPUT_DIR = Path(r"C:\Users\Erwann\Documents\SDK\Debug\blue_iced_onyx_onyx_layout")
BLUE_EFFECTS = range(7000, 7010)
NATIVE_ONYX_EFFECTS = range(7146, 7156)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Make Blue Iced Onyx use native Onyx wing scale and attachment offsets. "
            "Ghidra verified native Onyx style 12 resolves to effects 7146..7155; "
            "Blue Iced Onyx custom effects are 7000..7009."
        )
    )
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT_DIR)
    parser.add_argument("--apply", action="store_true")
    parser.add_argument("--copy-to", type=Path, action="append", default=[])
    return parser.parse_args()


def visible_custom_children(effect: dict[str, object]) -> list[dict[str, object]]:
    return [child for child in effect["children"] if is_visible_custom_wing_child(child)]


def replace_segment_payload(
    child: dict[str, object],
    source_child: dict[str, object],
    label: str,
) -> bool:
    target = fixup_segment(child, "fixup_60", label)
    source = fixup_segment(source_child, "fixup_60", label)
    if target is None or source is None:
        raise ValueError(f"missing {label}")

    before = segment_payload(target)
    after = segment_payload(source)
    if before == after:
        return False
    set_segment_payload(target, after)
    return True


def child_center(child: dict[str, object], nstge: NtDataArchive) -> tuple[float, float, float]:
    render_key = int(child["raw_u32_10"])
    scale_segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
    offset_segment = fixup_segment(child, "fixup_60", "fixup_60.part2")
    if scale_segment is None or offset_segment is None:
        raise ValueError("missing scale or offset segment")

    bounds = nstge_bounds(nstge.get_record(render_key).payload)
    return effective_average_center(
        offset_payload=segment_payload(offset_segment),
        mesh_center=(
            float(bounds["center_x"]),
            float(bounds["center_y"]),
            float(bounds["center_z"]),
        ),
        scale=average_triplet(segment_payload(scale_segment)),
    )


def child_scale(child: dict[str, object]) -> tuple[float, float, float]:
    segment = fixup_segment(child, "fixup_60", "fixup_60.part1")
    if segment is None:
        raise ValueError("missing scale segment")
    return average_triplet(segment_payload(segment))


def patch_archive(data_dir: Path) -> tuple[bytes, dict[str, object]]:
    nseff = NtDataArchive.from_path(data_dir / "NSeffData.NOS")
    nstge = NtDataArchive.from_path(data_dir / "NStgeData.NOS")
    replacements: dict[int, bytes] = {}
    patched_children: list[dict[str, object]] = []

    for blue_effect_id, native_effect_id in zip(BLUE_EFFECTS, NATIVE_ONYX_EFFECTS):
        blue_effect = decode_nseff_effect(nseff.get_record(blue_effect_id), export=True)
        native_effect = decode_nseff_effect(nseff.get_record(native_effect_id), export=True)
        blue_children = visible_custom_children(blue_effect)
        native_children = visible_custom_children(native_effect)
        if not blue_children or len(blue_children) != len(native_children):
            raise ValueError(
                f"effect {blue_effect_id}->{native_effect_id} child mismatch: "
                f"{len(blue_children)} blue, {len(native_children)} native"
            )

        effect_changed = False
        for order, (blue_child, native_child) in enumerate(zip(blue_children, native_children)):
            render_key_before = int(blue_child["raw_u32_10"])
            before_scale = child_scale(blue_child)
            before_center = child_center(blue_child, nstge)
            native_scale = child_scale(native_child)
            native_center = child_center(native_child, nstge)

            changed_scale = replace_segment_payload(blue_child, native_child, "fixup_60.part1")
            changed_offset = replace_segment_payload(blue_child, native_child, "fixup_60.part2")
            effect_changed = effect_changed or changed_scale or changed_offset

            patched_children.append(
                {
                    "blue_effect_id": blue_effect_id,
                    "native_onyx_effect_id": native_effect_id,
                    "visible_child_order": order,
                    "blue_render_key": f"0x{render_key_before:08X}",
                    "native_render_key": f"0x{int(native_child['raw_u32_10']):08X}",
                    "before_scale": rounded_triplet(before_scale),
                    "after_scale": rounded_triplet(native_scale),
                    "before_center": rounded_triplet(before_center),
                    "after_center": rounded_triplet(native_center),
                    "copied": {
                        "scale": changed_scale,
                        "offset": changed_offset,
                    },
                }
            )

        if effect_changed:
            replacements[blue_effect_id] = encode_nseff_effect(blue_effect, target_id=blue_effect_id)

    manifest = {
        "reason": (
            "Blue Iced Onyx effects 7000..7009 were using undersized uniform transforms. "
            "Ghidra MCP verified native Onyx style 12 resolves to 7146..7155, so this "
            "copies native Onyx scale and offset payloads while preserving Blue Iced "
            "Onyx render keys and textures."
        ),
        "data_dir": str(data_dir),
        "blue_effects": [min(BLUE_EFFECTS), max(BLUE_EFFECTS)],
        "native_onyx_effects": [min(NATIVE_ONYX_EFFECTS), max(NATIVE_ONYX_EFFECTS)],
        "effect_replacements": len(replacements),
        "patched_child_count": len(patched_children),
        "patched_children": patched_children,
    }
    return build_nt_data_archive(nseff, replacements), manifest


def copy_outputs(outputs: list[Path], destinations: list[Path]) -> None:
    for destination in destinations:
        destination.mkdir(parents=True, exist_ok=True)
        for output in outputs:
            shutil.copy2(output, destination / output.name)


def main() -> int:
    args = parse_args()
    data_dir = args.data_dir.resolve()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    nseff_bytes, manifest = patch_archive(data_dir)
    nseff_output = output_dir / "NSeffData.NOS"
    manifest_output = output_dir / "manifest.json"
    nseff_output.write_bytes(nseff_bytes)
    manifest_output.write_text(json.dumps(manifest, indent=2), encoding="utf-8")

    destinations = list(args.copy_to)
    if args.apply:
        destinations.append(data_dir)
    copy_outputs([nseff_output], destinations)

    print(json.dumps(manifest["effect_replacements"], indent=2))
    print(f"wrote {nseff_output}")
    print(f"wrote {manifest_output}")
    if destinations:
        print("copied to:")
        for destination in destinations:
            print(f"  {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
