#!/usr/bin/env python3
"""Analyze Windows C sources with Clang and a MinGW-w64 sysroot."""

import argparse
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sysroot", type=Path, required=True,
                        help="MinGW-w64 target directory containing include/windows.h")
    parser.add_argument("--clang-tidy", default=shutil.which("clang-tidy"))
    parser.add_argument("--all", action="store_true",
                        help="also analyze shared library and CLI sources")
    args = parser.parse_args()
    sysroot = args.sysroot.resolve()
    if not (sysroot / "include/windows.h").is_file():
        parser.error(f"missing {sysroot}/include/windows.h")
    tidy = shutil.which(args.clang_tidy) if args.clang_tidy else None
    if not tidy:
        parser.error("clang-tidy executable not found")
    tidy = str(Path(tidy).absolute())

    sources = []
    for line in (ROOT / "src/platform/sources.txt").read_text().splitlines():
        if not line or line.startswith("#"):
            continue
        provider, source = line.split()
        if provider == "windows" or (args.all and provider == "common"):
            sources.append(source)
    sources.extend(["samples/c/windows_smoke.c", "tests/unit/test_windows.c"])
    if args.all:
        sources.extend(["cli/main.c", "cli/options.c", "cli/commands.c"])

    flags = ["--target=x86_64-w64-windows-gnu", f"--sysroot={sysroot}", "-std=c17",
             "-D_CRT_SECURE_NO_WARNINGS", "-DMINIZ_NO_STDIO", "-DTERMAGE_HAS_THREAD_CPU_CLOCK=0"]
    flags.extend(f"-I{ROOT / path}" for path in (
        "include", "src", "src/core", "src/backends", "src/codec", "src/detect",
        "src/passthrough", "cli", "vendor/miniz", "vendor/jpeg", "vendor/webp"))
    failed = False
    for source in sources:
        print(f"Analyzing {source}", flush=True)
        result = subprocess.run(
            [tidy, "--warnings-as-errors=clang-analyzer-*", str(ROOT / source), "--", *flags],
            cwd=ROOT, check=False,
        )
        failed |= result.returncode != 0
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
