#!/usr/bin/env python3
"""Check that committed package metadata matches a release version."""

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def section(path: str, name: str) -> str:
    """Read a TOML section using the simple tables in our package manifests."""
    text = (ROOT / path).read_text(encoding="utf-8")
    match = re.search(
        rf"(?m)^\[{re.escape(name)}\]\s*\n(.*?)(?=^\[|\Z)", text, re.DOTALL
    )
    if not match:
        raise ValueError(f"{path}: missing [{name}]")
    return match.group(1)


def version_in(path: str, name: str) -> str:
    match = re.search(r'(?m)^version\s*=\s*"([^"]+)"\s*(?:#.*)?$', section(path, name))
    if not match:
        raise ValueError(f"{path}: missing version in [{name}]")
    return match.group(1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", help="release version without the leading v")
    args = parser.parse_args()
    expected = args.version
    try:
        versions = {
            "bindings/python/pyproject.toml": version_in("bindings/python/pyproject.toml", "project"),
            "bindings/rust/Cargo.toml": version_in("bindings/rust/Cargo.toml", "workspace.package"),
            "bindings/nodejs/package.json": json.loads(
                (ROOT / "bindings/nodejs/package.json").read_text(encoding="utf-8")
            )["version"],
        }
        lock_path = "bindings/rust/Cargo.lock"
        lock = (ROOT / lock_path).read_text(encoding="utf-8")
        for block in lock.split("[[package]]")[1:]:
            name = re.search(r'(?m)^name = "([^"]+)"', block)
            version = re.search(r'(?m)^version = "([^"]+)"', block)
            if name and name.group(1) in {"termage", "termage-sys"} and version:
                versions[f"{lock_path} ({name.group(1)})"] = version.group(1)
        for name in ("termage", "termage-sys"):
            if f"{lock_path} ({name})" not in versions:
                raise ValueError(f"{lock_path}: missing {name}")
        rust_manifest = (ROOT / "bindings/rust/termage/Cargo.toml").read_text(encoding="utf-8")
        sys_dep = re.search(r'(?m)^termage-sys\s*=\s*\{[^\n]*version\s*=\s*"([^"]+)"', rust_manifest)
        if not sys_dep:
            raise ValueError("bindings/rust/termage/Cargo.toml: missing termage-sys version")
        versions["bindings/rust/termage/Cargo.toml (termage-sys)"] = sys_dep.group(1)
        module = "github.com/davidson-nathan/termage/bindings/go"
        go_mod = (ROOT / "bindings/go/go.mod").read_text(encoding="utf-8")
        if not re.search(rf"(?m)^module\s+{re.escape(module)}\s*$", go_mod):
            raise ValueError("bindings/go/go.mod: unexpected module path")
    except (OSError, ValueError, KeyError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1

    mismatches = [(path, value) for path, value in versions.items() if value != expected]
    if mismatches:
        for path, value in mismatches:
            print(f"error: {path} has {value}, expected {expected}", file=sys.stderr)
        return 1
    print(f"Package versions match {expected}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
