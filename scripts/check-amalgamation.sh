#!/usr/bin/env bash
set -euo pipefail

ROOT=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$ROOT"

targets=("$@")
if ((${#targets[@]} == 0)); then
	targets=(go python nodejs)
fi

tmp=$(mktemp -d "${TMPDIR:-/tmp}/termage-amalgamation.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

version=$(sh scripts/version.sh fallback)
changed_version=9.8.7-check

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

header_value() {
	local name=$1
	if [[ "$name" == STRING ]]; then
		sed -n 's/^#define TERMAGE_VERSION_STRING "\([^" ]*\)".*$/\1/p' \
			"$2" | sed -n '1p'
	else
		sed -n "s/^#define TERMAGE_VERSION_${name}[[:space:]]*\\([0-9][0-9]*\\).*$/\\1/p" \
			"$2" | sed -n '1p'
	fi
}

for target in "${targets[@]}"; do
	out_dir=$(out_dir_for "$target")

	python3 tools/amalgamate.py --out-dir "$tmp/$target" \
		--version "$version" \
		--version-header-fallback >/dev/null

	for file in termage.c termage.h; do
		if ! cmp -s "$tmp/$target/$file" "$out_dir/$file"; then
			printf 'error: %s/%s is stale\n' "$out_dir" "$file" >&2
			exit 1
		fi
	done

	if ! cmp -s THIRD_PARTY_LICENSES.txt "bindings/$target/THIRD_PARTY_LICENSES.txt"; then
		printf 'error: bindings/%s/THIRD_PARTY_LICENSES.txt is stale\n' "$target" >&2
		exit 1
	fi
	if [[ "$target" != go ]] && ! cmp -s LICENSE "bindings/$target/LICENSE"; then
		printf 'error: bindings/%s/LICENSE is stale\n' "$target" >&2
		exit 1
	fi

	cp "$out_dir/termage.h" "$tmp/snapshot-$target-termage.h"
	cp "$out_dir/termage.c" "$tmp/snapshot-$target-termage.c"
	python3 tools/amalgamate.py --out-dir "$tmp/tag-$target" \
		--version "$changed_version" >/dev/null
	if [[ $(header_value STRING "$tmp/tag-$target/termage.h") != "$changed_version" ]]; then
		printf '%s\n' 'error: changed tag version was not emitted in the temporary snapshot' >&2
		exit 1
	fi
	if [[ $(header_value STRING "$tmp/tag-$target/termage.c") != "$changed_version" ]]; then
		printf '%s\n' 'error: alternate version is missing from generated C source' >&2
		exit 1
	fi
	if ! cmp -s "$tmp/snapshot-$target-termage.h" "$out_dir/termage.h" ||
		! cmp -s "$tmp/snapshot-$target-termage.c" "$out_dir/termage.c"; then
		printf 'error: tag-derived version check changed the tracked %s snapshot\n' "$target" >&2
		exit 1
	fi
	if cmp -s "$tmp/tag-$target/termage.h" "$tmp/$target/termage.h"; then
		printf '%s\n' 'error: alternate version did not change temporary generator output' >&2
		exit 1
	fi
done

printf '%s\n' 'Amalgamation snapshots are byte-identical and tag-independent.'
