#!/usr/bin/env python3
"""Native version resolver for hosts without a POSIX shell."""
import argparse
import os
import re
import subprocess
from pathlib import Path

SEMVER = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(?:-([0-9A-Za-z.-]+))?(?:\+([0-9A-Za-z.-]+))?")

def valid(value):
    match = SEMVER.fullmatch(value)
    if not match:
        return False
    for index in (4, 5):
        if match[index] is not None:
            for part in match[index].split("."):
                if not part or (index == 4 and part.isdigit() and len(part) > 1 and part[0] == "0"):
                    return False
    return True

def resolve(root):
    def git(*args):
        try:
            return subprocess.check_output(["git", "-C", str(root), *args], stderr=subprocess.DEVNULL,
                                           text=True).strip()
        except (OSError, subprocess.CalledProcessError):
            return ""
    override = os.environ.get("TERMAGE_RELEASE_VERSION", "")
    if override:
        if not valid(override):
            raise ValueError("invalid TERMAGE_RELEASE_VERSION")
        return override
    top = git("rev-parse", "--show-toplevel")
    commit = git("rev-parse", "--short=12", "HEAD") if top and Path(top).resolve() == root else ""
    if commit:
        best = None
        for tag in git("tag", "--merged", "HEAD").splitlines():
            if not tag.startswith("v") or not valid(tag[1:]):
                continue
            distance = git("rev-list", "--count", tag + "..HEAD")
            if distance and (best is None or int(distance) <= best[0]):
                best = (int(distance), tag[1:])
        if best:
            return best[1] if best[0] == 0 else f"{best[1]}-dev.{best[0]}+g{commit}"
        return f"0.0.0-dev.{git('rev-list', '--count', 'HEAD') or '0'}+g{commit}"
    stamp = root / ".termage-version"
    value = stamp.read_text(encoding="utf-8").strip() if stamp.exists() else ""
    return value if valid(value) else "0.0.0-dev"

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--header", type=Path)
    args = parser.parse_args()
    version = resolve(args.root.resolve())
    if args.header:
        major, minor, patch = re.match(r"(\d+)\.(\d+)\.(\d+)", version).groups()
        content = (f"#ifndef TERMAGE_VERSION_GENERATED_H\n#define TERMAGE_VERSION_GENERATED_H\n"
                   f"#define TERMAGE_VERSION_MAJOR {major}\n#define TERMAGE_VERSION_MINOR {minor}\n"
                   f"#define TERMAGE_VERSION_PATCH {patch}\n#define TERMAGE_VERSION_STRING \"{version}\"\n#endif\n")
        args.header.parent.mkdir(parents=True, exist_ok=True)
        if not args.header.exists() or args.header.read_text(encoding="utf-8") != content:
            args.header.write_text(content, encoding="utf-8")
    print(version)

if __name__ == "__main__":
    main()
