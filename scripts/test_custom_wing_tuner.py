from __future__ import annotations

import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts" / "modding"))

from custom_wing_tuner import (
    Tune,
    TuneRamp,
    compute_adjustment,
    tune_for_tier,
    resolve_tune,
    validate_tune,
)


def rounded(values: tuple[float, float, float]) -> tuple[float, float, float]:
    return tuple(round(value, 6) for value in values)


def test_resolve_tune_uses_global_defaults_and_family_overrides() -> None:
    global_tune = Tune(scale=0.9, vertical_align=0.42, depth=0.18, dy=0.01)
    overrides = {
        "blue_onyx": Tune(depth=0.12),
        "tree": Tune(scale=0.75, vertical_align=0.35),
    }

    blue_onyx = resolve_tune(global_tune, overrides, "blue_onyx")
    tree = resolve_tune(global_tune, overrides, "tree")
    golden = resolve_tune(global_tune, overrides, "golden")

    assert blue_onyx == Tune(scale=0.9, vertical_align=0.42, depth=0.12, dy=0.01)
    assert tree == Tune(scale=0.75, vertical_align=0.35, depth=0.18, dy=0.01)
    assert golden == global_tune


def test_validate_tune_rejects_more_than_one_scale_mode() -> None:
    try:
        validate_tune(Tune(scale=0.9, width=2.4))
    except ValueError as exc:
        assert "one of --scale, --width or --height" in str(exc)
    else:
        raise AssertionError("expected scale/width conflict")

    try:
        validate_tune(Tune(width=2.4, height=1.8))
    except ValueError as exc:
        assert "one of --scale, --width or --height" in str(exc)
    else:
        raise AssertionError("expected width/height conflict")


def test_compute_adjustment_preserves_x_center_and_sets_y_z_targets() -> None:
    bounds = {
        "center_x": 2.0,
        "center_y": 3.0,
        "center_z": 4.0,
        "width_x": 8.0,
        "height_y": 6.0,
    }

    scale, offset = compute_adjustment(
        bounds,
        old_scale=(1.0, 1.0, 1.0),
        old_offset=(10.0, 20.0, 30.0),
        tune=Tune(scale=2.0, vertical_align=50.0, depth=60.0),
    )

    assert rounded(scale) == (2.0, 2.0, 2.0)
    assert rounded(offset) == (8.0, 44.0, 52.0)


def test_compute_adjustment_can_target_rendered_height() -> None:
    bounds = {
        "center_x": 2.0,
        "center_y": 3.0,
        "center_z": 4.0,
        "width_x": 8.0,
        "height_y": 6.0,
    }

    scale, offset = compute_adjustment(
        bounds,
        old_scale=(1.0, 1.0, 1.0),
        old_offset=(10.0, 20.0, 30.0),
        tune=Tune(height=12.0, dy=-0.25, dz=-0.5),
    )

    assert rounded(scale) == (2.0, 2.0, 2.0)
    assert rounded(offset) == (8.0, 16.75, 25.5)


def test_tune_for_tier_interpolates_width_and_vertical_alignment() -> None:
    base = Tune(depth=0.30)
    ramp = TuneRamp(
        width_start=1.75,
        width_end=2.55,
        vertical_align_start=0.45,
        vertical_align_end=0.18,
    )

    lowest = tune_for_tier(base, ramp, tier_index=0, tier_count=10)
    middle = tune_for_tier(base, ramp, tier_index=4, tier_count=10)
    highest = tune_for_tier(base, ramp, tier_index=9, tier_count=10)

    assert lowest == Tune(width=1.75, vertical_align=0.45, depth=0.30)
    assert middle == Tune(width=2.1055555555555556, vertical_align=0.33, depth=0.30)
    assert highest == Tune(width=2.55, vertical_align=0.18, depth=0.30)


if __name__ == "__main__":
    test_resolve_tune_uses_global_defaults_and_family_overrides()
    test_validate_tune_rejects_more_than_one_scale_mode()
    test_compute_adjustment_preserves_x_center_and_sets_y_z_targets()
    test_compute_adjustment_can_target_rendered_height()
    test_tune_for_tier_interpolates_width_and_vertical_alignment()
