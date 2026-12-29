#!/usr/bin/env bash
set -euo pipefail

ROOT=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"

targets=("$@")
if (( $# == 0 )); then
    targets=(go python nodejs)
fi

out_dir_for() {
    case "$1" in
        go) printf '%s\n' bindings/go/internal/native ;;
        python) printf '%s\n' bindings/python/csrc ;;
        nodejs) printf '%s\n' bindings/nodejs/csrc ;;
        *) printf 'error: unknown amalgamation target: %s\n' "$1" >&2; return 2 ;;
    esac
}

if [[ -n "${TERMAGE_AMALGAMATION_DIR:-}" ]]; then
    tmp=$TERMAGE_AMALGAMATION_DIR
    [[ -d "$tmp" ]] || { echo 'error: amalgamation directory must exist' >&2; exit 1; }
else
    tmp=$(mktemp -d "${TMPDIR:-/tmp}/termage-amalgamation.XXXXXX")
    trap 'rm -r -- "$tmp"' EXIT
fi
version=$(sh scripts/version.sh fallback)
changed_version=9.8.7-check

python3 tools/amalgamate.py --out-dir "$tmp/current" \
    --version "$version" --version-header-fallback >/dev/null
python3 tools/amalgamate.py --out-dir "$tmp/alternate" \
    --version "$changed_version" >/dev/null

for file in termage.c termage.h; do
    if ! grep -Fq "#define TERMAGE_VERSION_STRING \"$changed_version\"" "$tmp/alternate/$file"; then
        echo "error: alternate version missing from $file" >&2
        exit 1
    fi
done
if cmp -s "$tmp/current/termage.h" "$tmp/alternate/termage.h"; then
    echo 'error: alternate version did not change generated header' >&2
    exit 1
fi

for target in "${targets[@]}"; do
    out_dir=$(out_dir_for "$target")
    for file in termage.c termage.h; do
        if ! cmp -s "$tmp/current/$file" "$out_dir/$file"; then
            printf 'error: %s/%s is stale\n' "$out_dir" "$file" >&2
            exit 1
        fi
    done
    if ! cmp -s licenses/THIRD_PARTY_LICENSES.txt "bindings/$target/THIRD_PARTY_LICENSES.txt"; then
        printf 'error: bindings/%s/THIRD_PARTY_LICENSES.txt is stale\n' "$target" >&2
        exit 1
    fi
    if [[ "$target" != go ]] && ! cmp -s LICENSE "bindings/$target/LICENSE"; then
        printf 'error: bindings/%s/LICENSE is stale\n' "$target" >&2
        exit 1
    fi
done
echo 'Amalgamation snapshots are byte-identical and tag-independent.'
