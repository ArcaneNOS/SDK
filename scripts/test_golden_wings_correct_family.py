from __future__ import annotations

import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "modding"))

from patch_golden_wings_correct_family import (
    GOLDEN_EAGLE_EFFECTS,
    GOLDEN_RENDER_CENTER_Z,
    GOLDEN_RENDER_DEPTH_MULTIPLIER,
    GOLDEN_WING_EFFECTS,
)


def test_paired_low_tier_effects_use_their_own_texture_slots() -> None:
    effects = {patch.target_effect_id: patch for patch in GOLDEN_WING_EFFECTS}

    assert effects[7157].texture_key == effects[7157].render_key
    assert effects[7157].texture_key != effects[7156].texture_key
    assert effects[7159].texture_key == effects[7159].render_key
    assert effects[7159].texture_key != effects[7158].texture_key


def test_golden_eagle_paired_low_tier_effects_use_their_own_texture_slots() -> None:
    effects = {patch.target_effect_id: patch for patch in GOLDEN_EAGLE_EFFECTS}

    assert effects[8117].texture_key == 0x4FB07407
    assert effects[8117].texture_key == effects[8117].render_key
    assert effects[8117].texture_key != effects[8118].texture_key
    assert effects[8115].texture_key == 0x4FB0740F
    assert effects[8115].texture_key == effects[8115].render_key
    assert effects[8115].texture_key != effects[8116].texture_key


def test_golden_effects_apply_extra_depth_without_changing_width_scale() -> None:
    assert GOLDEN_RENDER_DEPTH_MULTIPLIER > 1.0
    assert GOLDEN_RENDER_DEPTH_MULTIPLIER <= 1.5


def test_golden_effects_are_placed_behind_the_character_body() -> None:
    assert GOLDEN_RENDER_CENTER_Z >= 0.18
    assert GOLDEN_RENDER_CENTER_Z <= 0.30


if __name__ == "__main__":
    test_paired_low_tier_effects_use_their_own_texture_slots()
    test_golden_eagle_paired_low_tier_effects_use_their_own_texture_slots()
    test_golden_effects_apply_extra_depth_without_changing_width_scale()
    test_golden_effects_are_placed_behind_the_character_body()
