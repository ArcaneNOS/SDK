#!/usr/bin/env python3
from __future__ import annotations

import shutil
import struct
import subprocess
import sys
from pathlib import Path

from PIL import Image

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from emote_archive_tool import LoadedArchive
from nseff_inspector import NtDataArchive, build_nt_data_archive, decode_nseff_effect, encode_nseff_effect


REPO_ROOT = SCRIPT_DIR.parent
WING_ROOT = REPO_ROOT / "Debug" / "blue_iced_onyx_clone"
MERGED_ROOT = REPO_ROOT / "Debug" / "blue_iced_onyx_merged"
CLIENT_FILES_ROOT = Path(r"C:\Users\Erwann\Documents\client-files")
LIVE_ROOT = Path(r"C:\Nostale\NostaleData")

SOURCE_EFFECT_ID = 1221
TARGET_EFFECT_ID = 8990

LEFT_SOURCE_RENDER_KEY = 0x4FB00036
RIGHT_SOURCE_RENDER_KEY = 0x4FB00037

LEFT_TARGET_RENDER_KEY = 0x4FB061B6
RIGHT_TARGET_RENDER_KEY = 0x4FB061B7

LEFT_SOURCE_IMAGE_PATH = Path(r"C:\Users\Erwann\Desktop\Archangel_1.png")
RIGHT_SOURCE_IMAGE_PATH = Path(r"C:\Users\Erwann\Desktop\Archangel_2.png")

NSTPE06_NAME = "NStpeData06"
NSTPE07_NAME = "NStpeData07"
NSEFF_NAME = "NSeffData"
NSTGE_NAME = "NStgeData"


def write_if_changed(path: Path, data: bytes) -> bool:
    if path.exists():
        current = path.read_bytes()
        if current == data:
            return False
        shutil.copy2(path, path.with_suffix(path.suffix + ".bak"))
    else:
        path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return True


def copy_if_changed(source: Path, target: Path) -> bool:
    return write_if_changed(target, source.read_bytes())


def load_png_as_texture(source_path: Path, canvas_size: tuple[int, int] = (128, 128)) -> Image.Image:
    source = Image.open(source_path).convert("RGBA")
    alpha_bbox = source.getchannel("A").getbbox()
    if alpha_bbox is None:
        raise RuntimeError(f"{source_path} does not contain visible pixels")

    cropped = source.crop(alpha_bbox)
    fitted = cropped.copy()
    fitted.thumbnail((canvas_size[0] - 4, canvas_size[1] - 4), Image.Resampling.LANCZOS)

    canvas = Image.new("RGBA", canvas_size, (0, 0, 0, 0))
    dest_x = (canvas_size[0] - fitted.width) // 2
    dest_y = (canvas_size[1] - fitted.height) // 2
    canvas.alpha_composite(fitted, (dest_x, dest_y))
    return canvas


def patch_texture_record(archive_path: Path, source_id: int, target_id: int, image: Image.Image) -> None:
    archive = LoadedArchive(archive_path)
    source = archive.get_loaded_record(source_id)
    archive.upsert_from_image(
        target_id,
        image,
        meta_template=source.meta,
        compression_flag=source.meta.compression_flag,
        type_tag=source.meta.type_tag,
        nstpu_settings=source.meta.nstpu,
    )
    archive.save_as(archive_path)


def clone_geometry_record(source_archive: NtDataArchive, source_key: int, target_key: int) -> bytes:
    record = source_archive.get_record(source_key)
    payload = record.payload.replace(struct.pack("<I", source_key), struct.pack("<I", target_key))
    return payload


def patch_child_render_key(child: dict, render_key: int) -> None:
    child["raw_u32_10"] = render_key
    child["selector_u16_10"] = render_key & 0xFFFF
    prefix = bytearray(bytes.fromhex(child["raw_prefix_hex"]))
    struct.pack_into("<I", prefix, 0x10, render_key)
    child["raw_prefix_hex"] = prefix.hex(" ", 1)


def patch_child_fixup84_white(child: dict) -> None:
    for segment in child["fixup_84"]["segments"]:
        if segment["count"] == 0:
            continue
        data = bytearray(bytes.fromhex(segment["data_bytes_hex"]))
        for offset in range(0, len(data), 4):
            struct.pack_into("<I", data, offset, 0xFFFFFFFF)
        segment["data_bytes_hex"] = data.hex(" ", 1)


def build_custom_effect(source_archive: NtDataArchive) -> bytes:
    effect = decode_nseff_effect(source_archive.get_record(SOURCE_EFFECT_ID), export=True)
    if len(effect["children"]) != 2:
        raise RuntimeError(f"Effect {SOURCE_EFFECT_ID} is expected to have 2 children")

    patch_child_render_key(effect["children"][0], LEFT_TARGET_RENDER_KEY)
    patch_child_render_key(effect["children"][1], RIGHT_TARGET_RENDER_KEY)
    patch_child_fixup84_white(effect["children"][0])
    patch_child_fixup84_white(effect["children"][1])
    return encode_nseff_effect(effect, target_id=TARGET_EFFECT_ID)


def main() -> int:
    for path in (LEFT_SOURCE_IMAGE_PATH, RIGHT_SOURCE_IMAGE_PATH):
        if not path.exists():
            raise FileNotFoundError(f"Missing image: {path}")

    wing_nseff = WING_ROOT / f"{NSEFF_NAME}.blue_iced_onyx.NOS"
    wing_nstge = WING_ROOT / f"{NSTGE_NAME}.blue_iced_onyx.NOS"
    wing_nstpe06 = WING_ROOT / f"{NSTPE06_NAME}.blue_iced_onyx.NOS"
    wing_nstpe07 = WING_ROOT / f"{NSTPE07_NAME}.blue_iced_onyx.NOS"

    nseff_archive = NtDataArchive.from_path(wing_nseff)
    nstge_archive = NtDataArchive.from_path(wing_nstge)

    left_texture = load_png_as_texture(LEFT_SOURCE_IMAGE_PATH)
    right_texture = load_png_as_texture(RIGHT_SOURCE_IMAGE_PATH)
    (REPO_ROOT / "tmp").mkdir(parents=True, exist_ok=True)
    left_texture.save(REPO_ROOT / "tmp" / "archangel_custom_36_left.png")
    right_texture.save(REPO_ROOT / "tmp" / "archangel_custom_37_right.png")

    patch_texture_record(wing_nstpe06, LEFT_SOURCE_RENDER_KEY, LEFT_TARGET_RENDER_KEY, left_texture)
    patch_texture_record(wing_nstpe07, RIGHT_SOURCE_RENDER_KEY, RIGHT_TARGET_RENDER_KEY, right_texture)

    geometry_replacements = {
        LEFT_TARGET_RENDER_KEY: clone_geometry_record(nstge_archive, LEFT_SOURCE_RENDER_KEY, LEFT_TARGET_RENDER_KEY),
        RIGHT_TARGET_RENDER_KEY: clone_geometry_record(nstge_archive, RIGHT_SOURCE_RENDER_KEY, RIGHT_TARGET_RENDER_KEY),
    }
    wing_nstge.write_bytes(build_nt_data_archive(nstge_archive, geometry_replacements))

    effect_replacements = {
        TARGET_EFFECT_ID: build_custom_effect(nseff_archive),
    }
    wing_nseff.write_bytes(build_nt_data_archive(nseff_archive, effect_replacements))

    subprocess.run([sys.executable, str(REPO_ROOT / "scripts" / "merge_blue_iced_onyx_archives.py")], check=True)

    merged_nseff = MERGED_ROOT / "NSeffData.NOS"
    merged_nstge = MERGED_ROOT / "NStgeData.NOS"
    merged_nstpe06 = MERGED_ROOT / "NStpeData06.NOS"
    merged_nstpe07 = MERGED_ROOT / "NStpeData07.NOS"

    copy_if_changed(merged_nseff, CLIENT_FILES_ROOT / "NSeffData.NOS")
    copy_if_changed(merged_nstge, CLIENT_FILES_ROOT / "NStgeData.NOS")
    copy_if_changed(merged_nstpe06, CLIENT_FILES_ROOT / "NStpeData06.NOS")
    copy_if_changed(merged_nstpe07, CLIENT_FILES_ROOT / "NStpeData07.NOS")

    copy_if_changed(merged_nseff, LIVE_ROOT / "NSeffData.NOS")
    copy_if_changed(merged_nstge, LIVE_ROOT / "NStgeData.NOS")
    copy_if_changed(merged_nstpe06, LIVE_ROOT / "NStpeData06.NOS")
    copy_if_changed(merged_nstpe07, LIVE_ROOT / "NStpeData07.NOS")

    print(f"Built custom Archangel effect {TARGET_EFFECT_ID} from source effect {SOURCE_EFFECT_ID}")
    print(f"Render keys: {LEFT_TARGET_RENDER_KEY:#010x}, {RIGHT_TARGET_RENDER_KEY:#010x}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
