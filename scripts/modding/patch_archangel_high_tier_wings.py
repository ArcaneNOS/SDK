#!/usr/bin/env python3
from __future__ import annotations

import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from emote_archive_tool import LoadedArchive


REPO_ROOT = SCRIPT_DIR.parent
WING_ROOT = REPO_ROOT / "Debug" / "blue_iced_onyx_clone"
MERGED_ROOT = REPO_ROOT / "Debug" / "blue_iced_onyx_merged"
LIVE_ROOT = Path(r"C:\Nostale\NostaleData")
CLIENT_FILES_ROOT = Path(r"C:\Users\Erwann\Documents\client-files")

LIVE_NSTPE06 = LIVE_ROOT / "NStpeData06.NOS"

RIGHT_SOURCE_IMAGE_PATH = Path(r"C:\Users\Erwann\Desktop\Archangel_1.png")
LEFT_SOURCE_IMAGE_PATH = Path(r"C:\Users\Erwann\Desktop\Archangel_2.png")
BODY_TEXTURE_ID = 0x4FB00066

WING_NSTPE06 = WING_ROOT / "NStpeData06.blue_iced_onyx.NOS"

RIGHT_WING_BBOX = (96, 10, 256, 170)
LEFT_WING_BBOX = (0, 50, 160, 210)
CANVAS_SIZE = (256, 256)
RIGHT_OFFSET = (0, 0)
LEFT_OFFSET = (0, 0)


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


def build_slot_image(source_path: Path, target_bbox: tuple[int, int, int, int]) -> Image.Image:
    source = Image.open(source_path).convert("RGBA")
    alpha_bbox = source.getchannel("A").getbbox()
    if alpha_bbox is None:
        raise RuntimeError(f"{source_path} does not contain any visible pixels")

    cropped = source.crop(alpha_bbox)
    target_width = target_bbox[2] - target_bbox[0]
    target_height = target_bbox[3] - target_bbox[1]
    resized = Image.new("RGBA", (target_width, target_height), (0, 0, 0, 0))
    fitted = cropped.copy()
    fitted.thumbnail((target_width, target_height), Image.Resampling.LANCZOS)
    dest_x = (target_width - fitted.width) // 2
    dest_y = (target_height - fitted.height) // 2
    resized.alpha_composite(fitted, dest=(dest_x, dest_y))
    return resized


def build_aligned_texture(right_source_path: Path, left_source_path: Path) -> Image.Image:
    right_resized = build_slot_image(right_source_path, RIGHT_WING_BBOX)
    left_resized = build_slot_image(left_source_path, LEFT_WING_BBOX)

    canvas = Image.new("RGBA", CANVAS_SIZE, (0, 0, 0, 0))
    canvas.alpha_composite(
        right_resized,
        dest=(RIGHT_WING_BBOX[0] + RIGHT_OFFSET[0], RIGHT_WING_BBOX[1] + RIGHT_OFFSET[1]),
    )
    canvas.alpha_composite(
        left_resized,
        dest=(LEFT_WING_BBOX[0] + LEFT_OFFSET[0], LEFT_WING_BBOX[1] + LEFT_OFFSET[1]),
    )
    return canvas


def patch_body_texture(archive_path: Path, image: Image.Image) -> None:
    archive = LoadedArchive(archive_path)
    source = archive.get_loaded_record(BODY_TEXTURE_ID)
    archive.upsert_from_image(
        BODY_TEXTURE_ID,
        image,
        meta_template=source.meta,
        compression_flag=source.meta.compression_flag,
        type_tag=source.meta.type_tag,
        nstpu_settings=source.meta.nstpu,
    )
    archive.save_as(archive_path)


def main() -> int:
    if not RIGHT_SOURCE_IMAGE_PATH.exists():
        raise FileNotFoundError(f"Missing image: {RIGHT_SOURCE_IMAGE_PATH}")
    if not LEFT_SOURCE_IMAGE_PATH.exists():
        raise FileNotFoundError(f"Missing image: {LEFT_SOURCE_IMAGE_PATH}")

    aligned_image = build_aligned_texture(RIGHT_SOURCE_IMAGE_PATH, LEFT_SOURCE_IMAGE_PATH)
    preview_path = REPO_ROOT / "tmp" / "archangel_3988_body_texture.png"
    preview_path.parent.mkdir(parents=True, exist_ok=True)
    aligned_image.save(preview_path)

    patch_body_texture(WING_NSTPE06, aligned_image)

    subprocess.run([sys.executable, str(REPO_ROOT / "scripts" / "merge_blue_iced_onyx_archives.py")], check=True)

    copy_if_changed(MERGED_ROOT / "NStpeData06.NOS", CLIENT_FILES_ROOT / "NStpeData06.NOS")
    copy_if_changed(MERGED_ROOT / "NStpeData06.NOS", LIVE_NSTPE06)

    print(f"Patched body texture {BODY_TEXTURE_ID:#010x} in {WING_NSTPE06.name}")
    print(f"Preview texture written to {preview_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
