#!/usr/bin/env bash
# Run the same checks locally and in the OS-specific CI jobs.
set -euo pipefail
cd "$(dirname "$0")/.."

case "${1:-}" in
native)
	python3 scripts/check-workflow-actions.py
	if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
		bash scripts/ci-sync-amalgamation.sh
	else
		make amalgamation-sync
	fi
	bash scripts/check-amalgamation.sh
	python3 scripts/check-binding-coverage.py
	cmake -S . -B build/ci -DTERMAGE_WARNINGS_AS_ERRORS=ON -DTERMAGE_BUILD_TESTS=ON
	cmake --build build/ci --parallel 2
	ctest --test-dir build/ci --output-on-failure --no-tests=error
	if [[ "$(uname -s)" == Linux ]]; then
		bash scripts/check-abi.sh build/ci/libtermage.so
	elif [[ "$(uname -s)" == Darwin ]]; then
		bash scripts/check-abi.sh build/ci/libtermage.dylib
	else
		bash scripts/check-abi.sh
	fi
	python3 tools/check_docs.py
	python3 -m unittest discover -s tests/tools
	python3 tools/check_snippets.py
	"${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude -Ibindings/cpp/include \
		samples/cpp/showpng.cpp build/ci/libtermage.a -lm -o build/ci/showpng_cpp
	"${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -Werror -Iinclude -Ibindings/cpp/include \
		bindings/cpp/tests/api.cpp build/ci/libtermage.a -lm -o build/ci/termage_cpp_api
	build/ci/termage_cpp_api
	(cd bindings/rust && cargo build --workspace && cargo test --workspace && cargo clippy --workspace --all-targets -- -D warnings)
	make go-version
	(cd bindings/go && env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false go vet -tags termage_version_generated ./...)
	(cd bindings/go && env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false go test -tags termage_version_generated ./...)
	;;
python)
	version=$(python3 -c 'import sys; print(f"{sys.version_info.major}.{sys.version_info.minor}")')
	venv="$PWD/build/ci-python-$version"
	python3 -m venv "$venv"
	"$venv/bin/python" -m pip install --upgrade pip
	"$venv/bin/python" -m pip install cffi setuptools wheel pytest
	bash scripts/stage-binding.sh python
	"$venv/bin/python" -m pip install ./build/python
	"$venv/bin/python" -m pytest bindings/python/tests
	;;
node)
	node --test bindings/nodejs/wasm/test/*.test.mjs
	bash scripts/stage-binding.sh nodejs
	(cd build/nodejs && npm install --no-package-lock && npm run format:check && npm test)
	;;
contract)
	version=$(python3 -c 'import sys; print(f"{sys.version_info.major}.{sys.version_info.minor}")')
	TERMAGE_PYTHON="$PWD/build/ci-python-$version/bin/python" TERMAGE_SKIP_NPM_PACKAGE_CHECK=1 \
		bash scripts/check-bindings-contract.sh "$PWD/build/ci"
	;;
package)
	bash scripts/check-npm-package.sh --typescript
	;;
*)
	echo "Usage: $0 {native|python|node|contract|package}" >&2
	exit 2
	;;
esac
