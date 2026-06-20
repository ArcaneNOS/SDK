from __future__ import annotations

import struct
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "modding"))

from center_custom_wing_attachment import (
    MIN_RENDERED_BOTTOM_Y,
    adjusted_target_center_for_rendered_floor,
    is_visible_official_wing_body_child,
    is_visible_wing_attachment_child,
    normalized_target_center,
    shift_offset_triplets_to_average_target,
    target_for_child,
)


def floats_to_bytes(values: list[float]) -> bytes:
    return struct.pack("<" + "f" * len(values), *values)


def bytes_to_floats(payload: bytes) -> tuple[float, ...]:
    return struct.unpack("<" + "f" * (len(payload) // 4), payload)


def test_shift_offset_triplets_to_average_target_preserves_animation_spacing() -> None:
    payload = floats_to_bytes([0.0, 0.20, 0.35, 0.0, 0.30, 0.45])

    shifted = shift_offset_triplets_to_average_target(
        payload,
        mesh_center=(0.0, 2.0, -0.2),
        scale=(0.15, 0.10, 0.20),
        target_center=(0.0, 0.42, 0.18),
    )

    values = bytes_to_floats(shifted)
    average_y = (((2.0 * 0.10) + values[1]) + ((2.0 * 0.10) + values[4])) / 2.0
    average_z = (((-0.2 * 0.20) + values[2]) + ((-0.2 * 0.20) + values[5])) / 2.0

    assert round(average_y, 6) == 0.42
    assert round(average_z, 6) == 0.18
    assert round(values[4] - values[1], 6) == 0.10
    assert round(values[5] - values[2], 6) == 0.10


def test_normalized_target_center_raises_low_official_without_clamping_high_tiers() -> None:
    fallback = (0.0, 0.42, 0.18)

    assert normalized_target_center((-0.03, 0.10, 0.26), fallback) == fallback
    assert normalized_target_center((-0.01, 0.80, 0.35), fallback) == (0.0, 0.80, 0.18)


def test_visible_wing_attachment_child_accepts_stock_reference_render_keys() -> None:
    assert is_visible_wing_attachment_child({"raw_u32_10": 0x4FB08389, "u8_04": 0, "kind_u8_18": 0})
    assert is_visible_wing_attachment_child({"raw_u32_10": 0x4F010002, "u8_04": 0, "kind_u8_18": 0})
    assert not is_visible_wing_attachment_child({"raw_u32_10": 0xFFFFFFFF, "u8_04": 0, "kind_u8_18": 0})
    assert not is_visible_wing_attachment_child({"raw_u32_10": 0x4F010002, "u8_04": 1, "kind_u8_18": 0})
    assert not is_visible_wing_attachment_child({"raw_u32_10": 0x4F010002, "u8_04": 0, "kind_u8_18": 1})


def test_official_wing_body_child_excludes_auxiliary_particle_render_keys() -> None:
    assert is_visible_official_wing_body_child({"raw_u32_10": 0x4FB001DF, "u8_04": 0, "kind_u8_18": 0})
    assert not is_visible_official_wing_body_child({"raw_u32_10": 0x4F010002, "u8_04": 0, "kind_u8_18": 0})


def test_adjusted_target_center_raises_large_custom_meshes_without_lowering_valid_targets() -> None:
    target = (0.0, 0.42, 0.18)

    assert adjusted_target_center_for_rendered_floor(
        target,
        before_center=(0.0, 0.42, 0.18),
        rendered_min_y=-0.90,
        min_rendered_bottom_y=MIN_RENDERED_BOTTOM_Y,
    ) == (0.0, 1.10, 0.18)
    assert adjusted_target_center_for_rendered_floor(
        (0.0, 0.80, 0.18),
        before_center=(0.0, 0.42, 0.18),
        rendered_min_y=-0.60,
        min_rendered_bottom_y=MIN_RENDERED_BOTTOM_Y,
    ) == (0.0, 0.80, 0.18)


def test_target_for_child_can_use_highest_official_center_for_two_side_custom_wings() -> None:
    fallback = (0.0, 0.42, 0.18)
    official_targets = {
        7165: [
            (0.0, 0.42, 0.18),
            (0.0, 0.80, 0.18),
        ]
    }

    target, source = target_for_child(
        official_targets,
        7165,
        0,
        fallback,
        prefer_highest=True,
    )

    assert target == (0.0, 0.80, 0.18)
    assert source == "official_highest_child"


if __name__ == "__main__":
    test_shift_offset_triplets_to_average_target_preserves_animation_spacing()
    test_normalized_target_center_raises_low_official_without_clamping_high_tiers()
    test_visible_wing_attachment_child_accepts_stock_reference_render_keys()
    test_official_wing_body_child_excludes_auxiliary_particle_render_keys()
    test_adjusted_target_center_raises_large_custom_meshes_without_lowering_valid_targets()
    test_target_for_child_can_use_highest_official_center_for_two_side_custom_wings()
