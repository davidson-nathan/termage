#!/usr/bin/env bash
# Build the sample as a consumer of the published Go module.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
tag="${1:?Usage: check-go-release.sh vX.Y.Z}"
module=github.com/davidson-nathan/termage/bindings/go
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

cp "$root/samples/go/showpng/main.go" "$work/main.go"
cd "$work"
export GOWORK=off CGO_ENABLED=1
go mod init example.com/termage-release-check

# The subdirectory tag has just been pushed and may take time to become visible.
for attempt in 1 2 3 4 5 6; do
    if GOPROXY=direct go get "$module@$tag"; then
        break
    fi
    if [[ "$attempt" == 6 ]]; then
        echo "error: unable to fetch published $module@$tag" >&2
        exit 1
    fi
    sleep 10
done

actual="$(go list -m -f '{{.Version}}' "$module")"
[[ "$actual" == "$tag" ]]
go build -o showpng .
