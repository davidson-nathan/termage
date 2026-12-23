#!/usr/bin/env bash
# Build release artifacts.
#
# Produces under dist/release/:
#   termage-<ver>-amalgamation.tar.gz
#   termage-<ver>-amalgamation.tar.gz.sha256
#   termage-<ver>-bundle.tar.gz
#   termage-<ver>-bundle.tar.gz.sha256
#   termage-<ver>-source.tar.gz          (optional git archive)
#   termage-<ver>-source.tar.gz.sha256
#
# Dry-run friendly: does not upload or sign unless TERMAGE_SIGN=1 and a key
# is available.
set -euo pipefail

if [[ "${TERMAGE_PUBLISH_DRY_RUN:-0}" == 1 ]]; then
  TERMAGE_SOURCE_TAR=1
  TERMAGE_SIGN=0
fi

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

write_checksum() {
  local archive="$1"
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$archive" >"$archive.sha256"
  elif command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$archive" >"$archive.sha256"
  else
    echo "error: sha256sum or shasum is required" >&2
    return 1
  fi
}

verify_checksum() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum --check --strict "$1"
  else
    shasum -a 256 -c "$1"
  fi
}

version="$(sh "$ROOT/scripts/version.sh" full)"
sh "$ROOT/scripts/version.sh" generate c-header "$ROOT/include/termage_version_generated.h"
sh "$ROOT/scripts/version.sh" generate go-module "$ROOT/bindings/go/version_generated.go"
sh "$ROOT/scripts/version.sh" generate c-header "$ROOT/bindings/go/internal/native/termage_version_generated.h"
sh "$ROOT/scripts/version.sh" generate rust-module "$ROOT/bindings/rust/termage-sys/src/version_generated.rs"

echo "==> check-release-bundle: checking release bundle freshness"
bash "$ROOT/scripts/check-release-bundle.sh"

echo "==> checking committed Go snapshot freshness"
bash "$ROOT/scripts/check-amalgamation.sh" go

out="$ROOT/dist/release"
stage="$out/stage-amalg-$version"
rm -rf "$stage"
mkdir -p "$stage" "$out"

echo "==> regenerating amalgamation ($version)"
python3 "$ROOT/tools/amalgamate.py" --version "$version"

echo "==> determinism check"
check="$out/.amalg-check"
rm -rf "$check"
python3 "$ROOT/tools/amalgamate.py" --version "$version" --out-dir "$check"
cmp -s "$ROOT/dist/termage.c" "$check/termage.c"
cmp -s "$ROOT/dist/termage.h" "$check/termage.h"
rm -rf "$check"

echo "==> standalone -Werror compile + self-test"
clang -std=c17 -Wall -Wextra -Wpedantic -Werror \
  -DTERMAGE_AMALGAMATION \
  -o "$out/termage-selftest" \
  "$ROOT/dist/termage.c" -lm
"$out/termage-selftest" | grep -q "$version"
rm -f "$out/termage-selftest"

echo "==> packing amalgamation tarball"
cp "$ROOT/dist/termage.c" "$stage/termage.c"
cp "$ROOT/dist/termage.h" "$stage/termage.h"
cp "$ROOT/LICENSE" "$ROOT/licenses/THIRD_PARTY_LICENSES.txt" "$stage/"
# Optional README for the tarball
cat >"$stage/README.txt" <<EOF
termage ${version} amalgamation
===============================

termage.c / termage.h: complete standalone link unit (src + vendored codecs).

Build self-test:
  clang -std=c17 -Wall -Wextra -Wpedantic -Werror -DTERMAGE_AMALGAMATION \\
        -o termage-selftest termage.c -lm
  ./termage-selftest

Build as a library object (no main):
  clang -std=c17 -c termage.c -o termage.o
  # link with -lm

Licenses: Apache-2.0 (LICENSE) plus THIRD_PARTY_LICENSES.txt.
EOF

amalg_tar="termage-${version}-amalgamation.tar.gz"
pack_root="$out/termage-${version}-amalgamation"
rm -rf "$pack_root"
mv "$stage" "$pack_root"
tar -C "$out" -czf "$out/$amalg_tar" "termage-${version}-amalgamation"
rm -rf "$pack_root"
( cd "$out" && write_checksum "$amalg_tar" )

echo "==> packing release bundle tarball"
bundle_tar="termage-${version}-bundle.tar.gz"
bundle_stage="$out/termage-${version}-bundle"
rm -rf "$bundle_stage"
python3 "$ROOT/tools/make_release_bundle.py" --out-dir "$bundle_stage"
tar -C "$out" -czf "$out/$bundle_tar" "termage-${version}-bundle"
rm -rf "$bundle_stage"
( cd "$out" && write_checksum "$bundle_tar" )

# Source tarball is optional.
if [[ "${TERMAGE_SOURCE_TAR:-0}" == "1" ]]; then
  src_tar="termage-${version}-source.tar.gz"
  src_stage="$out/termage-${version}-source"
  rm -rf "$src_stage"
  mkdir -p "$src_stage"
  # Copy tracked working-tree files when Git is available. Source archives
  # without Git use the same allowlist with build outputs excluded.
  python3 - "$ROOT" "$src_stage" <<'PY'
import os
from pathlib import Path
import shutil
import subprocess
import sys

root, stage = map(Path, sys.argv[1:])
paths = ["CMakeLists.txt", "LICENSE", "licenses", "README.md", "CHANGELOG.md",
         "Makefile", "cmake", "pkgconfig", "include", "src", "vendor",
         "tools", "scripts", "docs", "samples", "tests", "benchmarks", "bindings", ".clang-format"]
try:
    top = subprocess.check_output(["git", "rev-parse", "--show-toplevel"],
                                  cwd=root, stderr=subprocess.DEVNULL, text=True).strip()
except (OSError, subprocess.CalledProcessError):
    top = ""
if top and Path(top).resolve() == root.resolve():
    files = subprocess.check_output(["git", "ls-files", "-z", "--cached", "--", *paths], cwd=root)
    for entry in files.split(b"\0"):
        if not entry:
            continue
        rel = Path(os.fsdecode(entry))
        source, dest = root / rel, stage / rel
        if not os.path.lexists(source):
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, dest, follow_symlinks=False)
else:
    ignored = shutil.ignore_patterns(
        ".git", "node_modules", "build", "build-*", "target", "__pycache__",
        "*.egg-info", ".venv", "venv", ".pytest_cache", "*.o", "*.so",
        "*.so.*", "*.dylib", "*.a", "*.pyc", "*.node")
    for name in paths:
        source, dest = root / name, stage / name
        if source.is_dir():
            shutil.copytree(source, dest, symlinks=True, ignore=ignored)
        elif source.exists():
            shutil.copy2(source, dest)
PY
  mkdir -p "$src_stage/licenses"
  cp "$ROOT/licenses/THIRD_PARTY_LICENSES.txt" "$src_stage/licenses/"
  printf '%s\n' "$version" > "$src_stage/.termage-version"
  tar -C "$out" -czf "$out/$src_tar" "termage-${version}-source"
  rm -rf "$src_stage"
  ( cd "$out" && write_checksum "$src_tar" )
  echo "==> wrote $out/$src_tar"
else
  echo "==> skip source tarball (set TERMAGE_SOURCE_TAR=1 to enable)"
fi

# Verify every requested archive and its checksum before reporting success.
archives=("$amalg_tar" "$bundle_tar")
if [[ "${TERMAGE_SOURCE_TAR:-0}" == "1" ]]; then
  archives+=("$src_tar")
fi
for archive in "${archives[@]}"; do
  [[ -s "$out/$archive" && -s "$out/$archive.sha256" ]] || {
    echo "error: missing release archive or checksum: $archive" >&2
    exit 1
  }
  (cd "$out" && verify_checksum "$archive.sha256")
done

if [[ "${TERMAGE_SIGN:-0}" == "1" ]] && command -v gpg >/dev/null 2>&1; then
  gpg --detach-sign --armor "$out/$amalg_tar" || true
fi

echo "==> artifacts in $out"
ls -la "$out"
if [[ "${TERMAGE_PUBLISH_DRY_RUN:-0}" == "1" ]]; then
  echo "==> publish dry-run: no upload or signing was attempted"
fi
