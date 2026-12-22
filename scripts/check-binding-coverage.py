#!/usr/bin/env python3
"""Check that every public C ABI function is represented by every binding."""

from __future__ import annotations

import re
import sys
from pathlib import Path


PUBLIC_FUNCTION_RE = re.compile(
    r"(?m)^[ \t]*(?!\*)"
    r"(?:[A-Za-z_]\w*[ \t]*\*?[ \t]+|\*[ \t]*)+"
    r"(termage_[a-z0-9_]+)[ \t]*\("
)
BINDING_SYMBOL_RE = re.compile(r"\b(termage_[a-z0-9_]+)\b")
# Vendored amalgamation snapshots declare the whole C ABI. Counting them as a
# binding surface would pass coverage without proving any wrapper exists.
VENDORED_C_AMALGAMATION = frozenset(
    {
        "bindings/python/csrc/termage.c",
        "bindings/python/csrc/termage.h",
        "bindings/nodejs/csrc/termage.c",
        "bindings/nodejs/csrc/termage.h",
    }
)
SURFACE_EXCEPTIONS = {
    "go": {"termage_animation_set_source"},
    # The Node-API addon exposes one generic image loader and does not surface
    # these context, image, and drawing entry points individually.
    "nodejs": {
        "termage_clear_region",
        "termage_context_get_cell_metrics",
        "termage_context_get_layer_caps",
        "termage_context_get_protocol",
        "termage_image_create_rgba",
        "termage_image_load_file",
        "termage_image_load_gif",
        "termage_image_load_jpeg",
        "termage_image_load_png",
        "termage_image_load_png_file",
        "termage_image_load_webp",
    },
}


def symbols(path: Path, pattern: re.Pattern[str]) -> set[str]:
    return set(pattern.findall(path.read_text(encoding="utf-8")))


def public_symbols(path: Path) -> set[str]:
    return symbols(path, PUBLIC_FUNCTION_RE)


def binding_symbols(path: Path) -> set[str]:
    return symbols(path, BINDING_SYMBOL_RE)


def binding_symbols_glob(
    root: Path, pattern: str, *, exclude_name_suffix: str | None = None
) -> set[str]:
    found: set[str] = set()
    for path in sorted(root.glob(pattern)):
        if not path.is_file():
            continue
        if path.relative_to(root).as_posix() in VENDORED_C_AMALGAMATION:
            continue
        if exclude_name_suffix is not None and path.name.endswith(
            exclude_name_suffix
        ):
            continue
        found |= binding_symbols(path)
    return found


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    public = public_symbols(root / "include/termage.h")
    surfaces = {
        "cpp": binding_symbols_glob(root, "bindings/cpp/include/termage/*.hpp"),
        "rust-raw": binding_symbols(root / "bindings/rust/termage-sys/src/lib.rs"),
        "rust-safe": binding_symbols_glob(root, "bindings/rust/termage/src/*.rs"),
        "go": binding_symbols_glob(
            root,
            "bindings/go/*.go",
            exclude_name_suffix="_test.go",
        )
        | binding_symbols(root / "bindings/go/termage_cgo.h"),
        "python": binding_symbols_glob(root, "bindings/python/src/termage/*.py"),
        "nodejs": (
            binding_symbols_glob(root, "bindings/nodejs/src/*.c")
            | binding_symbols_glob(root, "bindings/nodejs/lib/*.js")
            | binding_symbols_glob(root, "bindings/nodejs/lib/*.mjs")
            | binding_symbols(root / "bindings/nodejs/index.d.ts")
        ),
    }

    failed = False
    for name, surface in surfaces.items():
        missing = sorted(public - SURFACE_EXCEPTIONS.get(name, set()) - surface)
        if missing:
            failed = True
            print(f"{name}: missing {', '.join(missing)}", file=sys.stderr)
        else:
            print(f"ok: {name} covers {len(public)} public termage_* functions")

    if failed:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
