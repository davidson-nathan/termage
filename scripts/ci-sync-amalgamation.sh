#!/usr/bin/env bash
# Refresh snapshots for CI and reject changes missing from the checked-out commit.
set -euo pipefail
cd "$(dirname "$0")/.."

snapshots=(
    bindings/go/internal/native/termage.c bindings/go/internal/native/termage.h
    bindings/python/csrc/termage.c bindings/python/csrc/termage.h
    bindings/nodejs/csrc/termage.c bindings/nodejs/csrc/termage.h
    bindings/{go,python,nodejs}/THIRD_PARTY_LICENSES.txt
    bindings/{python,nodejs}/LICENSE
)
git ls-files --error-unmatch -- "${snapshots[@]}" >/dev/null
bash scripts/sync-amalgamation.sh
if ! git diff --exit-code HEAD -- "${snapshots[@]}"; then
    echo "error: committed binding snapshots are stale; run make amalgamation-sync and commit the changes" >&2
    exit 1
fi
