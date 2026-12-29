#!/usr/bin/env bash
# Copy only package inputs into the build tree.
set -euo pipefail
cd "$(dirname "$0")/.."
case "$1" in
    nodejs) inputs=(binding.gyp index.d.ts lib package.json src test) ;;
    python) inputs=(MANIFEST.in pyproject.toml setup.py src) ;;
    *) exit 2 ;;
esac
mkdir -p "build/$1"
for item in LICENSE README.md THIRD_PARTY_LICENSES.txt csrc "${inputs[@]}"; do
    tar -C "bindings/$1" --exclude=__pycache__ --exclude='*.egg-info' \
        --exclude='*.so' --exclude='*.pyc' --exclude=node_modules --exclude=dist \
        -cf - "$item" | tar -C "build/$1" -xf -
done
