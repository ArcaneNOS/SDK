#!/usr/bin/env python3
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))

from nseff_inspector import NtDataArchive, build_nt_data_archive


DEFAULT_WING_ROOT = SCRIPT_DIR.parent / "Debug" / "blue_iced_onyx_clone"
DEFAULT_OUTPUT_ROOT = SCRIPT_DIR.parent / "Debug" / "blue_iced_onyx_merged"
DEFAULT_CLIENT_FILES_ROOT = Path(r"C:\Users\Erwann\Documents\client-files")

COPY_ONLY_ARCHIVES = (
    ("NSeffData.blue_iced_onyx.NOS", "NSeffData.NOS"),
    ("NStgeData.blue_iced_onyx.NOS", "NStgeData.NOS"),
    ("NStpeData00.blue_iced_onyx.NOS", "NStpeData00.NOS"),
    ("NStpeData01.blue_iced_onyx.NOS", "NStpeData01.NOS"),
    ("NStpeData02.blue_iced_onyx.NOS", "NStpeData02.NOS"),
    ("NStpeData03.blue_iced_onyx.NOS", "NStpeData03.NOS"),
    ("NStpeData04.blue_iced_onyx.NOS", "NStpeData04.NOS"),
    ("NStpeData05.blue_iced_onyx.NOS", "NStpeData05.NOS"),
)

MERGED_ARCHIVES = (
    ("NStpeData06.blue_iced_onyx.NOS", "NStpeData06.NOS"),
    ("NStpeData07.blue_iced_onyx.NOS", "NStpeData07.NOS"),
)

CLIENT_COPY_ONLY_ARCHIVES = ("NSipData.NOS",)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Merge the generated blue iced Onyx archives with the checked-in client-files archives so wing data "
            "and custom item data coexist."
        )
    )
    parser.add_argument("--wing-root", type=Path, default=DEFAULT_WING_ROOT, help=f"Generated wing archive directory (default: {DEFAULT_WING_ROOT})")
    parser.add_argument("--client-files-root", type=Path, default=DEFAULT_CLIENT_FILES_ROOT, help=f"client-files source-of-truth directory (default: {DEFAULT_CLIENT_FILES_ROOT})")
    parser.add_argument("--output-root", type=Path, default=DEFAULT_OUTPUT_ROOT, help=f"Merged archive output directory (default: {DEFAULT_OUTPUT_ROOT})")
    parser.add_argument("--no-sync-client-files", action="store_true", help="Do not write merged NStpeData06/07 back into client-files.")
    return parser.parse_args()


def _write_if_changed(target: Path, data: bytes, *, make_backup: bool) -> bool:
    if target.exists():
        current = target.read_bytes()
        if current == data:
            return False
        if make_backup:
            shutil.copy2(target, target.with_suffix(target.suffix + ".bak"))
    else:
        target.parent.mkdir(parents=True, exist_ok=True)

    target.write_bytes(data)
    return True


def _copy_if_changed(source: Path, target: Path, *, make_backup: bool) -> bool:
    data = source.read_bytes()
    return _write_if_changed(target, data, make_backup=make_backup)


def _archive_type_tag(archive: NtDataArchive) -> int:
    if not archive.entries:
        raise RuntimeError(f"{archive.path} has no entries")
    return archive.get_record(archive.entries[0].id).header.type_tag


def _archive_payloads(archive: NtDataArchive) -> dict[int, bytes]:
    payloads: dict[int, bytes] = {}
    for entry in archive.entries:
        payloads[entry.id] = archive.get_record(entry.id).payload
    return payloads


def _merge_overlay_into_base(base_path: Path, overlay_path: Path) -> tuple[bytes, int, int, int]:
    base_archive = NtDataArchive.from_path(base_path)
    overlay_archive = NtDataArchive.from_path(overlay_path)
    base_ids = {entry.id for entry in base_archive.entries}
    overlay_payloads = _archive_payloads(overlay_archive)
    overlay_ids = set(overlay_payloads)
    merged_bytes = build_nt_data_archive(base_archive, overlay_payloads, type_tag=_archive_type_tag(overlay_archive))
    merged_count = len(base_ids | overlay_ids)
    client_only_count = len(base_ids - overlay_ids)
    overlay_only_count = len(overlay_ids - base_ids)
    return merged_bytes, merged_count, client_only_count, overlay_only_count


def main() -> int:
    args = parse_args()
    wing_root = args.wing_root.resolve()
    client_files_root = args.client_files_root.resolve()
    output_root = args.output_root.resolve()
    output_root.mkdir(parents=True, exist_ok=True)

    for relative_name in CLIENT_COPY_ONLY_ARCHIVES:
        source = client_files_root / relative_name
        if not source.exists():
            raise FileNotFoundError(f"Missing client-files archive: {source}")
        target = output_root / relative_name
        changed = _copy_if_changed(source, target, make_backup=False)
        action = "updated" if changed else "unchanged"
        print(f"{action}: {target.name} copied from client-files")

    for source_name, target_name in COPY_ONLY_ARCHIVES:
        source = wing_root / source_name
        if not source.exists():
            raise FileNotFoundError(f"Missing generated wing archive: {source}")
        target = output_root / target_name
        changed = _copy_if_changed(source, target, make_backup=False)
        action = "updated" if changed else "unchanged"
        print(f"{action}: {target.name} copied from wing output")

    for source_name, target_name in MERGED_ARCHIVES:
        base = client_files_root / target_name
        overlay = wing_root / source_name
        if not base.exists():
            raise FileNotFoundError(f"Missing client-files base archive: {base}")
        if not overlay.exists():
            raise FileNotFoundError(f"Missing generated wing overlay archive: {overlay}")

        merged_bytes, merged_count, client_only_count, overlay_only_count = _merge_overlay_into_base(base, overlay)

        output_target = output_root / target_name
        output_changed = _write_if_changed(output_target, merged_bytes, make_backup=False)
        output_action = "updated" if output_changed else "unchanged"
        print(
            f"{output_action}: {target_name} merged into output "
            f"(entries={merged_count}, client-only-preserved={client_only_count}, wing-only-added={overlay_only_count})"
        )

        if not args.no_sync_client_files:
            client_changed = _write_if_changed(base, merged_bytes, make_backup=True)
            client_action = "updated" if client_changed else "unchanged"
            print(f"{client_action}: {target_name} synced back into client-files")

    print(f"merge complete: {output_root}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
