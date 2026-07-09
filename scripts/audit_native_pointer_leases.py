from __future__ import annotations

import pathlib
import re
import sys


ROOT = pathlib.Path(__file__).resolve().parents[1]
BRIDGE = ROOT / "crates" / "arcane-sdk-dll" / "native" / "bridge.c"

CODE_SUFFIXES = (
    "_original",
    "_continue",
    "_jump_back",
    "_return",
    "_call",
    "_fn",
    "_vtable",
    "_jump_table",
    "_out_of_range",
    "_success",
)

OBJECT_TOKENS = {
    "window",
    "button",
    "widget",
    "root",
    "owner",
    "parent",
    "panel",
    "label",
    "icon",
    "entity",
    "visual",
    "slot",
    "separator",
}

GLOBAL_POINTER = re.compile(
    r"(?m)^\s*static\s+uintptr_t\s+(g_[A-Za-z0-9_]+)(?:\s*\[[^;]+\])?\s*(?:=\s*[^;]+)?;"
)
STRUCT = re.compile(
    r"typedef\s+struct\s+(?P<tag>[A-Za-z_][A-Za-z0-9_]*)?\s*\{(?P<body>.*?)\}\s*(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*;",
    re.DOTALL,
)
STRUCT_POINTER = re.compile(
    r"(?m)^\s*(?P<type>uintptr_t|ArcaneNativeLease)\s+(?P<name>[A-Za-z_][A-Za-z0-9_]*)(?:\s*\[[^;]+\])?\s*;"
)


def object_shaped(name: str) -> bool:
    return any(token in OBJECT_TOKENS for token in name.lower().split("_"))


def line_number(source: str, offset: int) -> int:
    return source.count("\n", 0, offset) + 1


def find_violations(source: str) -> list[str]:
    violations: list[str] = []
    for match in GLOBAL_POINTER.finditer(source):
        name = match.group(1)
        if name.endswith(CODE_SUFFIXES) or not object_shaped(name):
            continue
        violations.append(
            f"line {line_number(source, match.start())}: raw native object cache {name} must be ArcaneNativeLease"
        )

    for struct in STRUCT.finditer(source):
        body = struct.group("body")
        for field in STRUCT_POINTER.finditer(body):
            field_name = field.group("name")
            if field.group("type") == "ArcaneNativeLease" or not object_shaped(field_name):
                continue
            absolute = struct.start("body") + field.start()
            violations.append(
                f"line {line_number(source, absolute)}: {struct.group('name')}.{field_name} must be ArcaneNativeLease"
            )
    return violations


def main() -> int:
    violations = find_violations(BRIDGE.read_text(encoding="utf-8"))
    if violations:
        print("native pointer lease audit failed:")
        for violation in violations:
            print(f"  {violation}")
        return 1
    print("native pointer lease audit passed: no raw native object caches")
    return 0


if __name__ == "__main__":
    sys.exit(main())
