#!/usr/bin/env python3
from __future__ import annotations

import argparse
import shutil
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

from PIL import Image, ImageEnhance

from emote_archive_tool import LoadedArchive, NsipSettings
from nseff_inspector import (
    NamedBlobArchive,
    NsgtdArchive,
    build_named_blob_archive,
    build_nsgtd_archive,
    prepare_named_blob_replacement,
    prepare_nsgtd_replacement,
    try_decode_named_blob_payload,
)


DEFAULT_ROOTS = (
    Path(r"C:\Arcane\NostaleData"),
    Path(r"C:\Users\Erwann\Documents\client-files"),
)
SOURCE_DIR = Path(__file__).resolve().parents[2] / "assets" / "community-buff-icons"
ICON_SIZE = 36
TEMPLATE_ICON_ID = 5973
CARD_DURATION_TICKS = 24 * 60 * 60 * 120


@dataclass(frozen=True)
class CommunityBuffIcon:
    card_id: int
    icon_id: int
    source_name: str
    name_key: str
    name_text: str
    desc_key: str
    desc_text: str


COMMUNITY_BUFF_ICONS = (
    CommunityBuffIcon(
        5023,
        23000,
        "community_exp_boost_source.png",
        "zts23000e",
        "Community Experience Boost",
        "zts23001e",
        "Increases experience earned by 10% until the next daily reset. Granted by the daily community mission.",
    ),
    CommunityBuffIcon(
        5024,
        23002,
        "community_drop_boost_source.png",
        "zts23002e",
        "Community Item Drop Boost",
        "zts23003e",
        "Gives a 5% chance to drop an item a second time until the next daily reset. Granted by the daily community mission.",
    ),
    CommunityBuffIcon(
        5025,
        23004,
        "community_raid_box_boost_source.png",
        "zts23004e",
        "Community Raid Box Boost",
        "zts23005e",
        "Gives a 5% chance to receive an additional raid box until the next daily reset. Granted by the daily community mission.",
    ),
)
ICON_BY_CARD_ID = {entry.card_id: entry.icon_id for entry in COMMUNITY_BUFF_ICONS}


def build_icon(source_path: Path) -> Image.Image:
    icon = Image.open(source_path).convert("RGBA")
    icon = ImageEnhance.Contrast(icon).enhance(1.08)
    icon = ImageEnhance.Sharpness(icon).enhance(1.25)
    return icon.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)


def backup_file(path: Path, backup_root: Path | None) -> None:
    if backup_root is None:
        return

    backup_root.mkdir(parents=True, exist_ok=True)
    shutil.copy2(path, backup_root / path.name)


def patch_nsip_archive(path: Path, backup_root: Path | None) -> bool:
    if not path.exists():
        return False

    archive = LoadedArchive(path)
    template_record = archive.get_loaded_record(TEMPLATE_ICON_ID)
    template_meta = template_record.meta
    nsip_settings = template_meta.nsip or NsipSettings(center_x=ICON_SIZE // 2, center_y=ICON_SIZE // 2)

    backup_file(path, backup_root)
    for entry in COMMUNITY_BUFF_ICONS:
        archive.upsert_from_image(
            entry.icon_id,
            build_icon(SOURCE_DIR / entry.source_name),
            meta_template=template_meta,
            nsip_settings=nsip_settings,
        )
    archive.save_as(path)
    return True


def patch_card_dat_text(text: str) -> tuple[str, bool]:
    lines = text.splitlines()
    changed = False
    current_vnum: int | None = None
    present_card_ids: set[int] = set()

    for index, line in enumerate(lines):
        parts = line.strip().split()
        if len(parts) >= 2 and parts[0] == "VNUM":
            current_vnum = int(parts[1]) if parts[1].isdigit() else None
            if current_vnum in ICON_BY_CARD_ID:
                present_card_ids.add(current_vnum)
            continue

        if current_vnum in ICON_BY_CARD_ID and parts and parts[0] == "EFFECT":
            replacement = f"\tEFFECT\t-1\t{ICON_BY_CARD_ID[current_vnum]}"
            if line != replacement:
                lines[index] = replacement
                changed = True
            continue

        if current_vnum in ICON_BY_CARD_ID and parts and parts[0] == "TIME":
            replacement = f"\tTIME\t{CARD_DURATION_TICKS}\t0"
            if line != replacement:
                lines[index] = replacement
                changed = True
            continue

        if parts and parts[0] == "END":
            current_vnum = None

    missing_entries = [entry for entry in COMMUNITY_BUFF_ICONS if entry.card_id not in present_card_ids]
    if missing_entries:
        insert_at = len(lines)
        tilde_index = next((index for index, line in enumerate(lines) if line.strip() == "~"), None)
        if tilde_index is not None:
            insert_at = tilde_index
            if insert_at > 0 and lines[insert_at - 1].startswith("#==="):
                insert_at -= 1

        new_lines: list[str] = []
        for entry in missing_entries:
            new_lines.extend(card_dat_record_lines(entry))
        lines[insert_at:insert_at] = new_lines
        changed = True

    if not changed:
        return text, False
    return "\r\n".join(lines) + "\r\n", True


def card_dat_record_lines(entry: CommunityBuffIcon) -> list[str]:
    return [
        "#========================================================",
        f"\tVNUM\t{entry.card_id}",
        f"\tNAME\t{entry.name_key}",
        f"\tGROUP\t{entry.card_id}\t10",
        "\tSTYLE\t0\t0\t0\t0\t0",
        f"\tEFFECT\t-1\t{entry.icon_id}",
        f"\tTIME\t{CARD_DURATION_TICKS}\t0",
        "\t1ST\t-1\t0\t0\t0\t0\t0\t-1\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0",
        "\t2ST\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0",
        "\tLAST\t0\t0",
        f"\tDESC\t{entry.desc_key}",
        "\tEND",
    ]


def patch_gtd_archive(path: Path, backup_root: Path | None) -> bool:
    if not path.exists():
        return False

    archive = NsgtdArchive.from_path(path)
    entry = archive.get_entry("Card.dat")
    original_stored_payload = archive.get_stored_payload(entry)
    decoded_payload = archive.get_decoded_payload(entry)
    text = decoded_payload.decode("cp1252")
    patched_text, changed = patch_card_dat_text(text)
    if not changed:
        return False

    backup_file(path, backup_root)
    stored_payload, encoding_flag = prepare_nsgtd_replacement(
        entry,
        patched_text.encode("cp1252"),
        original_stored_payload=original_stored_payload,
        strict_layout=False,
    )
    path.write_bytes(build_nsgtd_archive(archive, {entry.entry_id: (stored_payload, encoding_flag)}))
    NsgtdArchive.from_path(path)
    return True


def patch_card_language_text(text: str) -> tuple[str, bool]:
    lines = text.splitlines()
    replacement_by_key: dict[str, str] = {}
    for entry in COMMUNITY_BUFF_ICONS:
        replacement_by_key[entry.name_key] = entry.name_text
        replacement_by_key[entry.desc_key] = entry.desc_text

    existing_keys: set[str] = set()
    missing_lines: list[str] = []
    changed = False

    for index, line in enumerate(lines):
        if "\t" not in line:
            continue
        key, _value = line.split("\t", 1)
        existing_keys.add(key)
        replacement = replacement_by_key.get(key)
        if replacement is None:
            continue
        next_line = f"{key}\t{replacement}"
        if line != next_line:
            lines[index] = next_line
            changed = True

    for entry in COMMUNITY_BUFF_ICONS:
        if entry.name_key not in existing_keys:
            missing_lines.append(f"{entry.name_key}\t{entry.name_text}")
        if entry.desc_key not in existing_keys:
            missing_lines.append(f"{entry.desc_key}\t{entry.desc_text}")

    if missing_lines:
        lines.extend(missing_lines)
        changed = True

    if not changed:
        return text, False
    return "\r\n".join(lines) + "\r\n", True


def patch_language_archive(path: Path, backup_root: Path | None) -> bool:
    if not path.exists():
        return False

    language_name = path.stem.removeprefix("NSlangData_").lower()
    if not language_name:
        return False

    archive = NamedBlobArchive.from_path(path)
    entry_name = f"_code_{language_name}_Card.txt"
    entry = archive.get_entry(entry_name)
    original_stored_payload = archive.get_stored_payload(entry)
    decoded_payload = try_decode_named_blob_payload(entry, original_stored_payload)
    if decoded_payload is None:
        raise ValueError(f"{path} {entry_name} uses an unsupported encoded payload")

    text = decoded_payload.decode("latin-1")
    patched_text, changed = patch_card_language_text(text)
    if not changed:
        return False

    backup_file(path, backup_root)
    stored_payload, encoding_flag = prepare_named_blob_replacement(
        entry,
        patched_text.encode("latin-1"),
        original_stored_payload=original_stored_payload,
        strict_layout=False,
    )
    path.write_bytes(build_named_blob_archive(archive, {entry.index: (stored_payload, encoding_flag)}))
    NamedBlobArchive.from_path(path)
    return True


def patch_root(root: Path, backup_parent: Path | None) -> tuple[bool, bool, int]:
    if not root.exists():
        print(f"{root}: skipped missing root")
        return False, False, 0

    backup_root = None
    if backup_parent is not None:
        backup_root = backup_parent / root.drive.rstrip(":").replace("\\", "_") / "_".join(root.parts[1:])

    nsip_patched = patch_nsip_archive(root / "NSipData.NOS", backup_root)
    gtd_patched = patch_gtd_archive(root / "NSgtdData.NOS", backup_root)
    language_patch_count = 0
    for language_path in sorted(root.glob("NSlangData_*.NOS")):
        if patch_language_archive(language_path, backup_root):
            language_patch_count += 1

    print(f"{root}: NSipData.NOS {'patched' if nsip_patched else 'unchanged'}")
    print(f"{root}: NSgtdData.NOS/Card.dat {'patched' if gtd_patched else 'unchanged'}")
    print(f"{root}: NSlangData_*/Card text patched {language_patch_count} archive(s)")
    return nsip_patched, gtd_patched, language_patch_count


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Patch Community mission custom buff icons into NSipData.NOS and point Card.dat at them."
    )
    parser.add_argument("--root", type=Path, action="append", default=None)
    parser.add_argument("--no-backup", action="store_true")
    args = parser.parse_args()

    for entry in COMMUNITY_BUFF_ICONS:
        source_path = SOURCE_DIR / entry.source_name
        if not source_path.exists():
            raise FileNotFoundError(source_path)

    backup_parent = None
    if not args.no_backup:
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        backup_parent = Path(r"C:\Users\Erwann\Documents\SDK\backups") / f"community_quest_reward_icons_{stamp}"

    patched_any = False
    for root in args.root or list(DEFAULT_ROOTS):
        nsip_patched, gtd_patched, language_patch_count = patch_root(root, backup_parent)
        patched_any = patched_any or nsip_patched or gtd_patched or language_patch_count > 0

    if not patched_any:
        raise SystemExit("No community mission icon or Card.dat records were patched.")
    if backup_parent is not None:
        print(f"Backup: {backup_parent}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
