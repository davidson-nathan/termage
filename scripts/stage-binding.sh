#!/usr/bin/env bash
# Copy only package inputs into the build tree.
set -euo pipefail
cd "$(dirname "$0")/.."
case "$1" in
nodejs)
	inputs=(.prettierignore .prettierrc.json binding.gyp index.d.ts install-native.cjs lib package.json src test wasm)
	;;
python) inputs=(MANIFEST.in pyproject.toml setup.py src) ;;
*) exit 2 ;;
esac
mkdir -p "build/$1"
for item in LICENSE README.md THIRD_PARTY_LICENSES.txt csrc "${inputs[@]}"; do
	tar -C "bindings/$1" --exclude=__pycache__ --exclude='*.egg-info' \
		--exclude='*.so' --exclude='*.pyc' --exclude=node_modules --exclude=dist \
		--exclude=wasm/build --exclude=wasm/src --exclude=wasm/test --exclude=wasm/build.py \
		-cf - "$item" | tar -C "build/$1" -xf -
done
