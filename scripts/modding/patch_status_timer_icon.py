from __future__ import annotations

import argparse
import shutil
from datetime import datetime
from pathlib import Path

from PIL import Image, ImageEnhance

from emote_archive_tool import LoadedArchive, NstpuSettings


DEFAULT_ROOTS = (
    Path(r"C:\Arcane\NostaleData"),
    Path(r"C:\Users\Erwann\Documents\client-files"),
)
DEFAULT_ICON = Path(r"C:\Users\Erwann\Downloads\icon")
TEMPLATE_ENTRY_ID = 0x5F000108
TARGET_ENTRY_ID = 0x5F00013C
SHEET_SIZE = (90, 30)
TARGET_RECTS = (
    (0, 0, 30, 30),
    (30, 0, 30, 30),
    (60, 0, 30, 30),
)


def resolve_icon(path: Path) -> Path:
    if path.is_file():
        return path
    if path.is_dir():
        pngs = sorted(path.glob("*.png"))
        if len(pngs) == 1:
            return pngs[0]
        if not pngs:
            raise FileNotFoundError(f"No PNG files found in {path}")
        raise ValueError(f"Expected one PNG in {path}, found {len(pngs)}")
    raise FileNotFoundError(path)


def build_state_icons(icon_path: Path) -> list[Image.Image]:
    base = Image.open(icon_path).convert("RGBA").resize((30, 30), Image.Resampling.LANCZOS)
    hover = ImageEnhance.Brightness(base).enhance(1.12)
    pressed = ImageEnhance.Brightness(base).enhance(0.86)
    return [base, hover, pressed]


def build_status_timer_sheet(state_icons: list[Image.Image]) -> Image.Image:
    atlas = Image.new("RGBA", SHEET_SIZE, (0, 0, 0, 0))
    for icon, (x, y, width, height) in zip(state_icons, TARGET_RECTS, strict=True):
        atlas.paste(icon.resize((width, height), Image.Resampling.LANCZOS), (x, y))
    return atlas


def patch_archive(path: Path, state_icons: list[Image.Image], backup_root: Path | None, preview_root: Path | None) -> bool:
    archive = LoadedArchive(path)
    if TEMPLATE_ENTRY_ID not in archive.all_entry_ids():
        return False

    template = archive.get_loaded_record(TEMPLATE_ENTRY_ID)
    atlas = build_status_timer_sheet(state_icons)

    if backup_root is not None:
        backup_root.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, backup_root / path.name)

    settings = template.meta.nstpu or NstpuSettings(pixel_format=2, mip_count=0)
    archive.upsert_from_image(
        TARGET_ENTRY_ID,
        atlas,
        meta_template=template.meta,
        compression_flag=template.meta.compression_flag,
        type_tag=template.meta.type_tag,
        nstpu_settings=settings,
    )
    archive.save_as(path)

    if preview_root is not None:
        preview_root.mkdir(parents=True, exist_ok=True)
        verify = LoadedArchive(path).get_loaded_record(TARGET_ENTRY_ID).image.convert("RGBA")
        verify.save(preview_root / f"{path.stem}_status_timer_slots.png")

    return True


def patch_root(root: Path, icon_path: Path, backup_parent: Path | None, preview_root: Path | None) -> list[Path]:
    if not root.exists():
        raise FileNotFoundError(root)

    state_icons = build_state_icons(icon_path)
    patched: list[Path] = []
    backup_root = None
    if backup_parent is not None:
        backup_root = backup_parent / root.drive.rstrip(":").replace("\\", "_") / "_".join(root.parts[1:])

    for archive_path in sorted(root.glob("NStpuData*00.NOS")):
        if patch_archive(archive_path, state_icons, backup_root, preview_root):
            patched.append(archive_path)
    return patched


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Patch the native NStpu atlas slots used by the Status timers button."
    )
    parser.add_argument("--icon", type=Path, default=DEFAULT_ICON)
    parser.add_argument("--root", type=Path, action="append", default=None)
    parser.add_argument("--preview-root", type=Path, default=Path("Debug/status_timer_icon"))
    parser.add_argument("--no-backup", action="store_true")
    args = parser.parse_args()

    icon = resolve_icon(args.icon)
    roots = args.root or list(DEFAULT_ROOTS)
    backup_parent = None
    if not args.no_backup:
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        backup_parent = Path(r"C:\Users\Erwann\Documents\SDK\backups") / f"status_timer_button_icon_{stamp}"

    total: list[Path] = []
    for root in roots:
        patched = patch_root(root, icon, backup_parent, args.preview_root)
        total.extend(patched)
        print(f"{root}: patched {len(patched)} archive(s)")
        for path in patched:
            print(f"  {path.name}")

    if not total:
        raise SystemExit("No NStpuData*00.NOS archives containing 0x5F000108 template sheets were patched.")
    if backup_parent is not None:
        print(f"Backup: {backup_parent}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
