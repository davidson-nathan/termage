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
    bash "$ROOT/scripts/stage-binding.sh" python
    "$WORK/python/bin/pip" install --quiet "$ROOT/build/python" pytest
    PYTHON="$WORK/python/bin/python"
fi
"$PYTHON" -m pytest -q "$ROOT/bindings/python/tests/test_contract.py"

NODE="${NODE:-node}"
bash "$ROOT/scripts/stage-binding.sh" nodejs
addon="$ROOT/build/nodejs/build/Release/termage.node"
if [[ ! -f "$addon" ]]; then
    (cd "$ROOT/build/nodejs" && npm install --silent --no-package-lock)
elif [[ -n "$(find "$ROOT/bindings/nodejs/src" "$ROOT/bindings/nodejs/csrc" \
    "$ROOT/bindings/nodejs/binding.gyp" "$ROOT/bindings/nodejs/package.json" \
    -type f -newer "$addon" -print -quit)" ]]; then
    (cd "$ROOT/build/nodejs" && npm rebuild --silent)
fi
"$NODE" --test "$ROOT/build/nodejs/test/contract.test.mjs"

if [[ "${TERMAGE_SKIP_NPM_PACKAGE_CHECK:-0}" != 1 ]]; then
    bash "$ROOT/scripts/check-npm-package.sh" --typescript
fi
