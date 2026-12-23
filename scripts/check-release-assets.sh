#!/usr/bin/env bash
# Verify the files that will be attached to a release.
set -euo pipefail
version=${1:?usage: check-release-assets.sh VERSION DIRECTORY}
dir=${2:?usage: check-release-assets.sh VERSION DIRECTORY}
cd "$dir"

archives=("termage-$version-npm.tgz")
for kind in amalgamation bundle sdk-linux-x64 sdk-linux-arm64 sdk-macos-x64 sdk-macos-arm64; do
  archives+=("termage-$version-$kind.tar.gz")
done
for archive in "${archives[@]}"; do
  [[ -s "$archive" && -s "$archive.sha256" ]] || {
    echo "error: missing archive or checksum: $archive" >&2
    exit 1
  }
  # Check the sidecar names the expected file as well as its contents.
  if command -v sha256sum >/dev/null 2>&1; then
    actual=$(sha256sum "$archive")
  else
    actual=$(shasum -a 256 "$archive")
  fi
  expected=$(cat "$archive.sha256")
  [[ "$actual" == "$expected" ]] || {
    echo "error: checksum mismatch: $archive" >&2
    exit 1
  }
done
