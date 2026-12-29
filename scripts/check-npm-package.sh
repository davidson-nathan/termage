#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
PACKAGE="$ROOT/bindings/nodejs"
FIXTURE_SOURCE="$ROOT/bindings/nodejs/test/typescript/tests"
release_version=
out_dir=
typescript=false
typescript_stdout=

usage() {
	printf 'Usage: %s [--release-version <semver>] [--out-dir <dir>] [--typescript] [--typescript-stdout <file>]\n' "$0" >&2
	exit 2
}

while (($#)); do
	case "$1" in
	--release-version)
		(($# >= 2)) || usage
		release_version=$2
		shift 2
		;;
	--out-dir)
		(($# >= 2)) || usage
		out_dir=$2
		shift 2
		;;
	--typescript)
		typescript=true
		shift
		;;
	--typescript-stdout)
		(($# >= 2)) || usage
		typescript_stdout=$2
		shift 2
		;;
	*)
		usage
		;;
	esac
done

if [[ -n "$typescript_stdout" && "$typescript" != true ]]; then
	printf '%s\n' '--typescript-stdout requires --typescript' >&2
	exit 2
fi

owns_out_dir=false
if [[ -z "$out_dir" ]]; then
	out_dir=$(mktemp -d "${TMPDIR:-/tmp}/termage-npm.XXXXXX")
	owns_out_dir=true
else
	out_dir=$(mkdir -p "$out_dir" && cd "$out_dir" && pwd)
fi

consumer=$(mktemp -d "${TMPDIR:-/tmp}/termage-consumer.XXXXXX")
cleanup() {
	rm -rf "$consumer"
	if [[ "$owns_out_dir" == true ]]; then
		rm -rf "$out_dir"
	fi
}
trap cleanup EXIT

rm -rf "$out_dir/stage" "$out_dir"/nathansan-termage-*.tgz "$out_dir/publish-dry-run.log" "$out_dir/dist-tag"
source_dir=$PACKAGE
if [[ -n "$release_version" ]]; then
	stage_package="$out_dir/stage/package"
	mkdir -p "$stage_package"
	for path in binding.gyp csrc src lib index.d.ts install-native.cjs THIRD_PARTY_LICENSES.txt package.json README.md LICENSE; do
		cp -R "$PACKAGE/$path" "$stage_package/"
	done
	mkdir -p "$stage_package/wasm"
	for path in core.mjs index.mjs node.mjs index.d.mts version.mjs generated; do
		cp -R "$PACKAGE/wasm/$path" "$stage_package/wasm/"
	done
	python3 "$ROOT/tools/amalgamate.py" --out-dir "$stage_package/csrc" --version "$release_version"
	node - "$stage_package/package.json" "$release_version" <<'NODE'
const fs = require('fs');
const [file, version] = process.argv.slice(2);
const manifest = JSON.parse(fs.readFileSync(file, 'utf8'));
manifest.version = version;
fs.writeFileSync(file, `${JSON.stringify(manifest, null, 2)}\n`);
const versionLiteral = JSON.stringify(version).slice(1, -1).replace(/'/g, "\\'");
fs.writeFileSync(require('path').join(require('path').dirname(file), 'wasm/version.mjs'),
  `export const buildVersion = '${versionLiteral}';\n`);
NODE
	source_dir=$stage_package
fi

pack_json=$(npm pack --json --pack-destination "$out_dir" "$source_dir")
tarball="$out_dir/nathansan-termage-${release_version:-$(node -p "require('$source_dir/package.json').version")}.tgz"
tar -xOf "$tarball" package/THIRD_PARTY_LICENSES.txt | cmp "$ROOT/licenses/THIRD_PARTY_LICENSES.txt" -
node - "$pack_json" "$tarball" <<'NODE'
const fs = require('fs');
const [json, tarball] = process.argv.slice(2);
const packed = JSON.parse(json);
if (packed.length !== 1 || packed[0].filename !== require('path').basename(tarball)) {
  throw new Error('npm pack did not produce the expected tarball');
}
const expected = [
  'LICENSE', 'README.md', 'THIRD_PARTY_LICENSES.txt', 'binding.gyp',
  'csrc/termage.c', 'csrc/termage.h', 'index.d.ts', 'lib/index.js',
  'lib/index.mjs', 'lib/browser.mjs', 'lib/browser.d.mts', 'package.json', 'src/addon.c', 'src/anim.c',
  'src/context.c', 'src/context.h', 'src/detect.c', 'src/handle.h',
  'src/image.c', 'src/surface.c', 'src/write.c',
  'install-native.cjs', 'wasm/core.mjs', 'wasm/index.mjs', 'wasm/node.mjs',
  'wasm/index.d.mts', 'wasm/version.mjs', 'wasm/generated/termage.mjs',
  'wasm/generated/termage.wasm', 'wasm/generated/embedded.mjs', 'wasm/generated/node/termage.mjs',
  'wasm/generated/node/termage.wasm',
].sort();
const actual = packed[0].files.map((file) => file.path).sort();
if (JSON.stringify(actual) !== JSON.stringify(expected)) {
  throw new Error(`unexpected package files: ${actual.join(', ')}`);
}
NODE

expected_count=$(node -p 'JSON.parse(process.argv[1])[0].files.length' "$pack_json")
header_version=$(
	node - "$source_dir/csrc/termage.h" <<'NODE'
const fs = require('fs');
const header = fs.readFileSync(process.argv[2], 'utf8');
const match = header.match(/#define TERMAGE_VERSION_STRING "([^"]+)"/);
if (!match) throw new Error('TERMAGE_VERSION_STRING was not found');
process.stdout.write(match[1]);
NODE
)
expected_version=${release_version:-$header_version}
portable_version=$(node -e 'import(process.argv[1]).then(m => process.stdout.write(m.buildVersion))' "$source_dir/wasm/version.mjs")
(
	cd "$consumer"
	npm install --prefix "$consumer" --no-save --no-package-lock "$tarball"
	node -e 'if (require("@nathansan/termage").version() !== process.argv[1]) process.exit(1)' "$expected_version"
	node --input-type=module -e 'import termage from "@nathansan/termage"; if (termage.version() !== process.argv[1]) process.exit(1)' "$expected_version"
	node --input-type=module -e 'import { initTermage } from "@nathansan/termage/wasm"; const t = await initTermage(); if (t.version() !== process.argv[1]) process.exit(1)' "$portable_version"
)

if [[ -n "$release_version" ]]; then
	if [[ "$release_version" == *-* ]]; then
		dist_tag=${release_version#*-}
		dist_tag=${dist_tag%%.*}
	else
		dist_tag=latest
	fi
	printf '%s\n' "$dist_tag" >"$out_dir/dist-tag"
	(
		cd "$source_dir"
		npm publish --dry-run --access public --tag "$dist_tag" >"$out_dir/publish-dry-run.log" 2>&1
	)
	grep -Eq 'name: +@nathansan/termage' "$out_dir/publish-dry-run.log"
	grep -Eq "total files: +$expected_count([^0-9]|$)" "$out_dir/publish-dry-run.log"
	grep -Fq "+ @nathansan/termage@$release_version" "$out_dir/publish-dry-run.log"
fi

if [[ "$typescript" == true ]]; then
	mkdir -p "$ROOT/build/nodejs"
	FIXTURE=$(mktemp -d "$ROOT/build/nodejs/typescript.XXXXXX")
	cp "$FIXTURE_SOURCE"/{package.json,package-lock.json,tsconfig.json,main.ts,types.ts} "$FIXTURE/"
	cp "$PACKAGE/wasm/test"/{root-types.mts,types.mts,tsconfig.browser.json} "$FIXTURE/"
	npm ci --prefix "$FIXTURE"
	npm install --prefix "$FIXTURE" --no-save --no-package-lock "$tarball"
	npx --prefix "$FIXTURE" --no-install tsc -p "$FIXTURE/tsconfig.json"
	npx --prefix "$FIXTURE" --no-install tsc -p "$FIXTURE/tsconfig.browser.json"
	if [[ -n "$typescript_stdout" ]]; then
		(cd "$FIXTURE" && node dist/main.js) >"$typescript_stdout"
	else
		(cd "$FIXTURE" && node dist/main.js)
	fi
fi
