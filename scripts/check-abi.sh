#!/usr/bin/env bash
# ABI freeze check.
#
# 1. Every symbol listed in the frozen baseline still exists as a
#    declaration in include/termage.h.
# 2. Optionally, if a built shared library is passed, nm -D exports are a
#    superset of the header function list (additive-only).
# 3. The macOS linker export list matches the public header on every platform.
#
# Usage:
#   scripts/check-abi.sh
#   scripts/check-abi.sh build/libtermage.so
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HEADER="$ROOT/include/termage.h"
BASELINE="$ROOT/scripts/abi-baseline.txt"
SHARED="${1:-}"

if [[ ! -f "$HEADER" ]]; then
  echo "error: missing $HEADER" >&2
  exit 1
fi
if [[ ! -f "$BASELINE" ]]; then
  echo "error: missing $BASELINE" >&2
  exit 1
fi

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Function names declared in the public header.
# Note: `const char *termage_…` often has no space after `*`.
# Portability: POSIX classes only. macOS runs this script under BSD grep/sed,
# whose regex engine does not support the GNU \s / \b
# escapes. `[^[:alnum:]_]` is the word-boundary equivalent here: the grep
# above guarantees the function name is preceded by a return type or `*`,
# never by another word character.
sed -E 's/^([[:space:]]*)TERMAGE_API[[:space:]]+/\1/' "$HEADER" \
  | grep -E '^[[:space:]]*(const char[[:space:]]*\*|void|termage_status)[[:space:]]*termage_' \
  | sed -E 's/.*[^[:alnum:]_](termage_[a-z0-9_]+)[[:space:]]*\(.*/\1/' \
  | sort -u >"$tmp/header_fns.txt"

# Frozen ABI baseline (scripts/abi-baseline.txt), one symbol per line.
sort -u "$BASELINE" >"$tmp/baseline_fns.txt"

echo "==> header functions: $(wc -l <"$tmp/header_fns.txt")"
echo "==> baseline functions (abi-baseline.txt): $(wc -l <"$tmp/baseline_fns.txt")"

missing=0
while IFS= read -r sym; do
  [[ -z "$sym" ]] && continue
  if ! grep -qxF "$sym" "$tmp/header_fns.txt"; then
    echo "MISSING from header (in baseline): $sym" >&2
    missing=1
  fi
done <"$tmp/baseline_fns.txt"

# Report header symbols not in the frozen baseline (expected additive:
# animation helpers, load_gif, etc.). Not a failure — informational drift.
echo "==> additive symbols in header not listed in ABI baseline:"
comm -13 "$tmp/baseline_fns.txt" "$tmp/header_fns.txt" | sed 's/^/  + /' || true

if [[ "$missing" -ne 0 ]]; then
  echo "error: ABI baseline symbols missing from include/termage.h" >&2
  exit 1
fi

echo "ok: all baseline symbols present in include/termage.h"

# Mach-O uses a separate explicit export list. Check it even on non-macOS
# hosts so newly added public functions cannot silently disappear on macOS.
MAC_EXPORTS="$ROOT/cmake/termage.exports"
if [[ ! -f "$MAC_EXPORTS" ]]; then
  echo "error: missing $MAC_EXPORTS" >&2
  exit 1
fi
sed -E 's/^_//; /^$/d' "$MAC_EXPORTS" | sort -u >"$tmp/mac_exports.txt"
if ! cmp -s "$tmp/header_fns.txt" "$tmp/mac_exports.txt"; then
  echo "error: macOS export list differs from public header" >&2
  echo "Missing from macOS export list:" >&2
  comm -23 "$tmp/header_fns.txt" "$tmp/mac_exports.txt" >&2
  echo "Extra in macOS export list:" >&2
  comm -13 "$tmp/header_fns.txt" "$tmp/mac_exports.txt" >&2
  exit 1
fi
echo "ok: macOS export list matches include/termage.h"

# GNU nm/readelf append symbol-version information (for example,
# termage_version@@TERMAGE_0.1). Compare the unversioned symbol names so the
# version metadata does not turn a valid public export into a false miss.
normalize_symbol_names() {
  sed -E '/^$/d; s/@.*$//' | sort -u
}

if [[ -n "$SHARED" ]]; then
  if [[ ! -f "$SHARED" ]]; then
    echo "error: shared library not found: $SHARED" >&2
    exit 1
  fi
  # Mach-O uses a leading underscore on C symbols and has no nm -D.
  if [[ "$(uname -s)" == Darwin ]]; then
    nm -gU "$SHARED" | awk '/ T / { sub(/^_/, "", $3); print $3 }' \
      | normalize_symbol_names >"$tmp/exported.txt"
  # ELF dynamic exports (prefer nm -D; fall back to readelf).
  elif nm -D --defined-only "$SHARED" >/dev/null 2>&1; then
    nm -D --defined-only "$SHARED" | awk '/ T / { print $3 }' \
      | normalize_symbol_names >"$tmp/exported.txt"
  else
    readelf -Ws "$SHARED" | awk '/ GLOBAL / && / DEFAULT / && $4 == "FUNC" { print $8 }' \
      | normalize_symbol_names >"$tmp/exported.txt"
  fi
  echo "==> checking exports in $SHARED"
  exp_missing=0
  while IFS= read -r sym; do
    [[ -z "$sym" ]] && continue
    if ! grep -qxF "$sym" "$tmp/exported.txt"; then
      echo "MISSING export: $sym" >&2
      exp_missing=1
    fi
  done <"$tmp/header_fns.txt"
  if [[ "$exp_missing" -ne 0 ]]; then
    echo "error: header functions missing from shared object exports" >&2
    exit 1
  fi
  extra_exports="$(comm -23 "$tmp/exported.txt" "$tmp/header_fns.txt" || true)"
  if [[ -n "$extra_exports" ]]; then
    echo "EXTRA non-public exports in $SHARED:" >&2
    printf '%s\n' "$extra_exports" | sed 's/^/  ! /' >&2
    echo "error: shared object exports symbols not declared by include/termage.h" >&2
    exit 1
  fi
  echo "ok: shared object exports exactly the public header functions"
fi

exit 0
