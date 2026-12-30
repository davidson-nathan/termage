#!/usr/bin/env bash
# Exercise release asset verification and the GitHub source installer offline.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
version=1.2.3
mkdir -p "$work/assets" "$work/source" "$work/bin"
for name in npm.tgz amalgamation.tar.gz bundle.tar.gz linux-x64.tar.gz \
  linux-arm64.tar.gz macos-x64.tar.gz macos-arm64.tar.gz; do
  archive="termage-$version-$name"
  printf '%s\n' "$name" > "$work/assets/$archive"
  (cd "$work/assets" && shasum -a 256 "$archive" > "$archive.sha256")
done
bash "$root/scripts/check-release-assets.sh" "$version" "$work/assets"
printf 'corrupt\n' >> "$work/assets/termage-$version-npm.tgz"
if bash "$root/scripts/check-release-assets.sh" "$version" "$work/assets" 2>/dev/null; then
  echo "error: corrupt archive passed verification" >&2
  exit 1
fi

touch "$work/source/CMakeLists.txt"
mkdir -p "$work/source/cli"
touch "$work/source/cli/cli.h"
tar -czf "$work/source.tar.gz" -C "$work" source
cat > "$work/bin/curl" <<'SH'
#!/bin/sh
set -eu
[ "$1" = -fsSL ] && [ "$2" = "https://github.com/davidson-nathan/termage/archive/refs/tags/v1.2.3.tar.gz" ] && [ "$3" = -o ]
cp "$TEST_RELEASE_DIR/source.tar.gz" "$4"
SH
cat > "$work/bin/cmake" <<'SH'
#!/bin/sh
set -eu
if [ "$1" = -S ]; then
  [ "$(cat "$2/.termage-version")" = 1.2.3 ]
  touch "$TEST_RELEASE_DIR/configured"
fi
SH
chmod +x "$work/bin/curl" "$work/bin/cmake"
TEST_RELEASE_DIR="$work" PATH="$work/bin:$PATH" sh "$root/scripts/install.sh" \
  --version "v$version" --prefix "$work/install" --source
test -f "$work/configured"
