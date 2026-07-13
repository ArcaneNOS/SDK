from __future__ import annotations

from pathlib import Path
import sys

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR / "modding"))

from add_dragon_fairy import (  # noqa: E402
    DRAGON_FAIRY_LIGHT_GEOMETRY_KEY_MAP,
    DRAGON_FAIRY_LIGHT_GEOMETRY_Y_OFFSET_MAP,
    DRAGON_FAIRY_LIGHT_TEXTURE_KEY_MAP,
    DRAGON_FAIRY_WATER_TEXTURE_KEY_MAP,
    DRAGON_FAIRY_RENDER_KEY,
    DRAGON_FAIRY_AUXILIARY_Y_OFFSET,
    DRAGON_FAIRY_WATER_AURA_Y_OFFSET,
    DRAGON_FAIRY_BODY_TEXTURE_SETTINGS,
    DRAGON_FAIRY_MODEL_YAW_DEGREES,
    DRAGON_FAIRY_TEXTURE_SIZE,
    DRAGON_FAIRY_TEXTURE_ARCHIVE,
    DRAGON_FAIRY_MODEL_TARGET_TRIANGLES,
    DEFAULT_BLEND,
    DEFAULT_CLIENT_FILES,
    DRAGON_FAIRY_GEOMETRY_TEMPLATE_KEY,
    DRAGON_FAIRY_STOCK_BODY_KEY,
    ITEM_ELEMENT,
    ITEM_VNUM,
    DragonFairyMesh,
    _render_key_texture_archive_name,
    NSTGE_VERTEX_ARRAY_OFFSET,
    NSTGE_VERTEX_POSITION_STRIDE,
    _build_dragon_auxiliary_geometry_payload,
    _build_dragon_geometry_payload,
    _build_dragon_fire_light_texture,
    _load_dragon_model_texture,
    _nstge_bounds,
    _rotate_dragon_mesh_yaw,
)
from PIL import Image  # noqa: E402
from emote_archive_tool import LoadedArchive  # noqa: E402
from nseff_inspector import NtDataArchive  # noqa: E402


LOCALHOST_CLIENT_DATA = Path(r"C:\ArcaneLocalhost\NostaleData")


def _vertex_positions(payload: bytes) -> list[tuple[float, float, float]]:
    vertex_count = int(_nstge_bounds(payload)["vertex_count"])
    import struct

    return [
        struct.unpack_from(
            "<fff",
            payload,
            NSTGE_VERTEX_ARRAY_OFFSET + index * NSTGE_VERTEX_POSITION_STRIDE,
        )
        for index in range(vertex_count)
    ]


def _index_group_counts(payload: bytes) -> list[int]:
    vertex_count = int(_nstge_bounds(payload)["vertex_count"])
    import struct

    offset = (
        NSTGE_VERTEX_ARRAY_OFFSET
        + vertex_count * NSTGE_VERTEX_POSITION_STRIDE
        + vertex_count * 4
        + vertex_count * 3
    )
    group_count = struct.unpack_from("<H", payload, offset)[0]
    offset += 2
    counts: list[int] = []
    for _ in range(group_count):
        count = struct.unpack_from("<H", payload, offset)[0]
        counts.append(count)
        offset += 2 + count * 2
    return counts


def _synthetic_dragon_mesh() -> DragonFairyMesh:
    return DragonFairyMesh(
        positions=[
            (-0.20, -0.10, -0.08),
            (0.20, -0.10, -0.08),
            (0.20, 0.20, -0.08),
            (-0.20, 0.20, -0.08),
            (-0.16, -0.08, 0.12),
            (0.16, -0.08, 0.12),
            (0.16, 0.18, 0.12),
            (-0.16, 0.18, 0.12),
        ],
        uvs=[
            (0, 32767),
            (32767, 32767),
            (32767, 0),
            (0, 0),
            (0, 32767),
            (32767, 32767),
            (32767, 0),
            (0, 0),
        ],
        normals=[
            (0, 0, -127),
            (0, 0, -127),
            (0, 0, -127),
            (0, 0, -127),
            (0, 0, 127),
            (0, 0, 127),
            (0, 0, 127),
            (0, 0, 127),
        ],
        indices=[
            0,
            1,
            2,
            0,
            2,
            3,
            4,
            6,
            5,
            4,
            7,
            6,
        ],
    )


def test_dragon_fairy_defaults_to_requested_blender_model() -> None:
    assert DEFAULT_BLEND == Path(r"C:\Users\Erwann\Downloads\test\dragon.blend")


def test_dragon_fairy_item_is_water() -> None:
    item_data = (DEFAULT_CLIENT_FILES / "dat" / "Item.dat").read_text(encoding="latin-1")
    block = item_data.split(f"\tVNUM\t{ITEM_VNUM}\t1000", 1)[1].split("\tEND", 1)[0]

    assert ITEM_ELEMENT == 2
    assert "\tDATA\t2\t50\t" in block


def test_dragon_fairy_export_quality_matches_blender_reference() -> None:
    assert DRAGON_FAIRY_MODEL_TARGET_TRIANGLES >= 12000
    assert DRAGON_FAIRY_TEXTURE_SIZE >= 512


def test_dragon_fairy_geometry_is_exported_model_mesh_not_stock_fairy_shell() -> None:
    archive = NtDataArchive.from_path(DEFAULT_CLIENT_FILES / "NStgeData.NOS")
    template = archive.get_record(DRAGON_FAIRY_GEOMETRY_TEMPLATE_KEY)
    stock_body = archive.get_record(DRAGON_FAIRY_STOCK_BODY_KEY)

    mesh = _synthetic_dragon_mesh()
    geometry = _build_dragon_geometry_payload(template.payload, mesh, stock_body.payload)
    bounds = _nstge_bounds(geometry)
    stock_bounds = _nstge_bounds(stock_body.payload)
    import struct

    assert int(bounds["vertex_count"]) == len(mesh.positions)
    assert _index_group_counts(geometry) == [len(mesh.indices)]
    assert geometry.count(struct.pack("<I", DRAGON_FAIRY_RENDER_KEY)) >= 1
    assert abs(float(bounds["min_y"]) - float(stock_bounds["min_y"])) < 0.001
    assert float(bounds["center_y"]) > 0.0


def test_dragon_fairy_texture_preserves_exported_blender_albedo(tmp_path: Path) -> None:
    source = Image.new("RGBA", (64, 32), (12, 80, 140, 255))
    source.save(tmp_path / "dragon_fairy_model_texture.png")

    texture = _load_dragon_model_texture(tmp_path)
    red, green, blue, alpha = texture.getpixel((DRAGON_FAIRY_TEXTURE_SIZE // 2, DRAGON_FAIRY_TEXTURE_SIZE // 2))

    assert texture.size == (DRAGON_FAIRY_TEXTURE_SIZE, DRAGON_FAIRY_TEXTURE_SIZE)
    assert alpha == 255
    assert (red, green, blue) == (12, 80, 140)


def test_dragon_fairy_texture_forces_baked_uv_gaps_opaque(tmp_path: Path) -> None:
    source = Image.new("RGBA", (64, 64), (20, 40, 80, 0))
    source.putpixel((32, 32), (12, 80, 140, 255))
    source.save(tmp_path / "dragon_fairy_model_texture.png")

    texture = _load_dragon_model_texture(tmp_path)

    assert texture.getchannel("A").getextrema() == (255, 255)
    sampled = texture.getpixel((DRAGON_FAIRY_TEXTURE_SIZE // 2, DRAGON_FAIRY_TEXTURE_SIZE // 2))[:3]
    assert all(abs(actual - expected) <= 3 for actual, expected in zip(sampled, (12, 80, 140)))


def test_dragon_fairy_body_texture_uses_client_filtered_nstpu_settings() -> None:
    settings = DRAGON_FAIRY_BODY_TEXTURE_SETTINGS

    assert settings.pixel_format == 2
    assert settings.smooth_scaling is True
    assert settings.unknown_flag is True
    assert settings.mip_count == 0


def test_dragon_fairy_model_is_yaw_corrected_for_stock_fairy_camera() -> None:
    mesh = DragonFairyMesh(
        positions=[(1.0, 2.0, 3.0), (-4.0, 5.0, -6.0), (0.25, -0.5, 0.75)],
        uvs=[(10, 20), (30, 40), (50, 60)],
        normals=[(10, 20, 30), (-40, 50, -60), (0, -70, 80)],
        indices=[0, 1, 2],
    )

    rotated = _rotate_dragon_mesh_yaw(mesh, DRAGON_FAIRY_MODEL_YAW_DEGREES)

    assert DRAGON_FAIRY_MODEL_YAW_DEGREES == 180.0
    assert rotated.positions == [(-1.0, 2.0, -3.0), (4.0, 5.0, 6.0), (-0.25, -0.5, -0.75)]
    assert rotated.uvs == mesh.uvs
    assert rotated.indices == mesh.indices
    assert rotated.normals == [(-10, 20, -30), (40, 50, 60), (0, -70, -80)]


def test_dragon_fairy_light_texture_is_fire_colored_not_stock_purple() -> None:
    source = Image.new("RGBA", (4, 4), (140, 40, 210, 180))

    fire = _build_dragon_fire_light_texture(source)

    assert fire.size == source.size
    assert fire.getchannel("A").getbbox() is not None
    assert fire.tobytes() != source.tobytes()
    red, green, blue, alpha = fire.getpixel((2, 2))
    assert alpha == 180
    assert red > blue * 3
    assert green > blue


def test_dragon_fairy_uses_stock_visual_66_light_pair_with_lowered_shadow_geometry() -> None:
    archive = NtDataArchive.from_path(DEFAULT_CLIENT_FILES / "NStgeData.NOS")

    assert DRAGON_FAIRY_LIGHT_TEXTURE_KEY_MAP == {0x4FB05455: 0x4FB09155}
    assert DRAGON_FAIRY_WATER_TEXTURE_KEY_MAP == {0x4FB00013: 0x4FB09113}
    assert DRAGON_FAIRY_LIGHT_GEOMETRY_KEY_MAP == {
        0x4FB00199: 0x4FB09199,
        0x4FB001D7: 0x4FB091D7,
    }
    assert DRAGON_FAIRY_LIGHT_GEOMETRY_Y_OFFSET_MAP == {
        0x4FB00199: DRAGON_FAIRY_WATER_AURA_Y_OFFSET,
        0x4FB001D7: DRAGON_FAIRY_AUXILIARY_Y_OFFSET,
    }
    assert DRAGON_FAIRY_WATER_AURA_Y_OFFSET == -0.52
    assert _render_key_texture_archive_name(0x4FB05455) == _render_key_texture_archive_name(0x4FB09155)

    for source_key, target_key in DRAGON_FAIRY_LIGHT_GEOMETRY_KEY_MAP.items():
        source_payload = archive.get_record(source_key).payload
        expected_offset = DRAGON_FAIRY_LIGHT_GEOMETRY_Y_OFFSET_MAP[source_key]
        lowered = _build_dragon_auxiliary_geometry_payload(source_payload, expected_offset)
        source_bounds = _nstge_bounds(source_payload)
        lowered_bounds = _nstge_bounds(lowered)

        assert target_key != source_key
        assert lowered_bounds["center_y"] < source_bounds["center_y"]
        assert abs(
            (float(lowered_bounds["center_y"]) - float(source_bounds["center_y"]))
            - expected_offset
        ) < 0.001


def test_dragon_fairy_render_records_are_deployed_to_live_and_client_files() -> None:
    for root in (DEFAULT_CLIENT_FILES, LOCALHOST_CLIENT_DATA):
        nstge = NtDataArchive.from_path(root / "NStgeData.NOS")
        nstge.get_record(DRAGON_FAIRY_RENDER_KEY)
        for target_key in DRAGON_FAIRY_LIGHT_GEOMETRY_KEY_MAP.values():
            nstge.get_record(target_key)

        texture_archive = LoadedArchive(root / DRAGON_FAIRY_TEXTURE_ARCHIVE)
        texture_archive.get_loaded_record(DRAGON_FAIRY_RENDER_KEY)
        for target_key in DRAGON_FAIRY_LIGHT_TEXTURE_KEY_MAP.values():
            archive = LoadedArchive(root / _render_key_texture_archive_name(target_key))
            archive.get_loaded_record(target_key)
        for target_key in DRAGON_FAIRY_WATER_TEXTURE_KEY_MAP.values():
            archive = LoadedArchive(root / _render_key_texture_archive_name(target_key))
            archive.get_loaded_record(target_key)


if __name__ == "__main__":
    import tempfile

    test_dragon_fairy_defaults_to_requested_blender_model()
    test_dragon_fairy_export_quality_matches_blender_reference()
    test_dragon_fairy_geometry_is_exported_model_mesh_not_stock_fairy_shell()
    with tempfile.TemporaryDirectory() as tmp:
        test_dragon_fairy_texture_preserves_exported_blender_albedo(Path(tmp))
    test_dragon_fairy_body_texture_uses_client_filtered_nstpu_settings()
    test_dragon_fairy_model_is_yaw_corrected_for_stock_fairy_camera()
    test_dragon_fairy_light_texture_is_fire_colored_not_stock_purple()
    test_dragon_fairy_uses_stock_visual_66_light_pair_with_lowered_shadow_geometry()
    test_dragon_fairy_render_records_are_deployed_to_live_and_client_files()
