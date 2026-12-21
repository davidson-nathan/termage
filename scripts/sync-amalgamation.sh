#!/usr/bin/env bash
set -euo pipefail

ROOT=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"

targets=("$@")
if ((${#targets[@]} == 0)); then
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
	out_dir=$(out_dir_for "$target")
	python3 tools/amalgamate.py \
		--out-dir "$out_dir" \
		--version "$version" \
		--version-header-fallback
	cp THIRD_PARTY_LICENSES.txt "bindings/$target/THIRD_PARTY_LICENSES.txt"
	if [[ "$target" != go ]]; then
		cp LICENSE "bindings/$target/LICENSE"
	fi
done
