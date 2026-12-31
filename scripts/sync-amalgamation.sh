#!/usr/bin/env bash
set -euo pipefail

ROOT=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"

targets=("$@")
if (( $# == 0 )); then
	targets=(go python nodejs)
fi

version=$(sh scripts/version.sh fallback)

out_dir_for() {
	case "$1" in
	go) printf '%s\n' bindings/go/internal/native ;;
	python) printf '%s\n' bindings/python/csrc ;;
	nodejs) printf '%s\n' bindings/nodejs/csrc ;;
	*)
		printf 'error: unknown amalgamation target: %s\n' "$1" >&2
		return 2
		;;
	esac
}

for target in "${targets[@]}"; do
	out_dir_for "$target" >/dev/null
done

if [[ -n "${TERMAGE_AMALGAMATION_DIR:-}" ]]; then
    tmp=$TERMAGE_AMALGAMATION_DIR
    [[ -d "$tmp" ]] || { echo 'error: amalgamation directory must exist' >&2; exit 1; }
else
    tmp=$(mktemp -d "${TMPDIR:-/tmp}/termage-amalgamation.XXXXXX")
    trap 'rm -r -- "$tmp"' EXIT
fi
"${PYTHON:-python3}" tools/amalgamate.py --out-dir "$tmp" \
	--version "$version" --version-header-fallback

for target in "${targets[@]}"; do
	out_dir=$(out_dir_for "$target")
	cp "$tmp/termage.c" "$tmp/termage.h" "$out_dir/"
	cp licenses/THIRD_PARTY_LICENSES.txt "bindings/$target/THIRD_PARTY_LICENSES.txt"
	if [[ "$target" != go ]]; then
		cp LICENSE "bindings/$target/LICENSE"
	fi
done
