#!/usr/bin/env bash
# Run the binding contract using each implementation's test tooling.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
LIB="${TERMAGE_C_LIBRARY:-$BUILD_DIR/libtermage.a}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/termage-contract.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

if [[ ! -f "$LIB" ]]; then
    echo "error: C static library not found: $LIB" >&2
    exit 1
fi

"${CC:-cc}" -std=c17 -Wall -Wextra -Wpedantic -Werror \
    -I"$ROOT/include" "$ROOT/tests/integration/c/bindings_contract.c" \
    "$LIB" -lm -o "$WORK/c-contract"
"${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -Werror \
    -I"$ROOT/include" -I"$ROOT/bindings/cpp/include" \
    "$ROOT/bindings/cpp/tests/contract.cpp" "$LIB" -lm -o "$WORK/cpp-contract"
"$WORK/c-contract"
"$WORK/cpp-contract"

CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$WORK/cargo}" cargo test --quiet \
    --manifest-path "$ROOT/bindings/rust/Cargo.toml" -p termage --test contract

(cd "$ROOT/bindings/go" &&
    env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false \
        go test -run '^TestBindingContract$' -count=1 .)

PYTHON="${TERMAGE_PYTHON:-}"
if [[ -z "$PYTHON" ]]; then
    python3 -m venv "$WORK/python"
    "$WORK/python/bin/pip" install --quiet "$ROOT/bindings/python" pytest
    PYTHON="$WORK/python/bin/python"
fi
"$PYTHON" -m pytest -q "$ROOT/bindings/python/tests/test_contract.py"

NODE="${NODE:-node}"
if [[ ! -f "$ROOT/bindings/nodejs/build/Release/termage.node" ]]; then
    (cd "$ROOT/bindings/nodejs" && npm install --silent --no-package-lock)
fi
"$NODE" --test "$ROOT/bindings/nodejs/test/contract.test.mjs"

bash "$ROOT/scripts/check-npm-package.sh" --typescript
