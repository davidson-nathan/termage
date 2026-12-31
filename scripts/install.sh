#!/bin/sh
# Install the Termage CLI and C/C++ development SDK.
set -eu

REPOSITORY=${TERMAGE_REPOSITORY:-davidson-nathan/termage}
RELEASES_URL="https://github.com/$REPOSITORY/releases"
VERSION=latest
PREFIX=
SOURCE=0

usage() {
    cat <<'EOF'
Install Termage from a GitHub release.

Usage: install.sh [--version VERSION|latest] [--prefix DIRECTORY] [--source]

Options:
  --version VERSION  Install a release such as 0.3.2 or v0.3.2 (default: latest)
  --prefix DIRECTORY Install under DIRECTORY (default: $HOME/.local)
  --source           Build from source instead of using a verified SDK archive
  -h, --help         Show this help

Requires curl and tar. SDK verification requires sha256sum or shasum.
Source builds also require CMake and a C23-capable C compiler.
EOF
}

fail() {
    printf 'termage installer: %s\n' "$1" >&2
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --version)
            [ "$#" -ge 2 ] || fail "--version requires a value"
            VERSION=$2
            shift 2
            ;;
        --prefix)
            [ "$#" -ge 2 ] || fail "--prefix requires a directory"
            PREFIX=$2
            shift 2
            ;;
        --source)
            SOURCE=1
            shift
            ;;
        --help|-h)
            usage
            exit 0
            ;;
        *)
            fail "unknown option: $1 (try --help)"
            ;;
    esac
done

if [ -z "$PREFIX" ]; then
    [ -n "${HOME:-}" ] || fail "HOME is unset; pass --prefix DIRECTORY"
    PREFIX="$HOME/.local"
fi
command -v curl >/dev/null 2>&1 || fail "curl is required"
command -v tar >/dev/null 2>&1 || fail "tar is required"

tmp_dir=$(mktemp -d "${TMPDIR:-/tmp}/termage-install.XXXXXX") || fail "could not create a temporary directory"
trap 'rm -rf "$tmp_dir"' 0
trap 'exit 1' HUP INT TERM

if [ "$VERSION" = latest ]; then
    release_url=$(curl -fsSL -o /dev/null -w '%{url_effective}' "$RELEASES_URL/latest") || \
        fail "could not resolve the latest GitHub release"
    release_url=${release_url%/}
    tag=${release_url##*/}
    case "$tag" in
        v[0-9]*) VERSION=${tag#v} ;;
        *) fail "GitHub returned an unexpected latest release URL: $release_url" ;;
    esac
else
    case "$VERSION" in
        v[0-9]*) VERSION=${VERSION#v} ;;
    esac
    case "$VERSION" in
        ''|*[!0-9A-Za-z.+-]*) fail "invalid version: $VERSION" ;;
    esac
    case "$VERSION" in
        *.*.*) ;;
        *) fail "version must look like 1.2.3 (optionally with prerelease/build metadata)" ;;
    esac
    tag="v$VERSION"
fi

printf 'Installing Termage %s into %s\n' "$VERSION" "$PREFIX"
platform=
case "$(uname -s):$(uname -m)" in
    Linux:x86_64) platform=linux-x64 ;;
    Linux:aarch64|Linux:arm64) platform=linux-arm64 ;;
    Darwin:x86_64) platform=macos-x64 ;;
    Darwin:arm64) platform=macos-arm64 ;;
esac
if [ "$SOURCE" -eq 0 ] && [ -n "$platform" ]; then
    command -v sha256sum >/dev/null 2>&1 || command -v shasum >/dev/null 2>&1 || \
        fail "sha256sum or shasum is required for SDK verification"
    sdk="termage-$VERSION-$platform.tar.gz"
    sdk_url="$RELEASES_URL/download/$tag/$sdk"
    code=$(curl -sSL -o "$tmp_dir/sdk.sha256" -w '%{http_code}' "$sdk_url.sha256") || \
        fail "could not retrieve SDK checksum"
    case "$code" in
        200)
            curl -fsSL "$sdk_url" -o "$tmp_dir/sdk.tar.gz" || fail "could not download SDK"
            read -r expected rest < "$tmp_dir/sdk.sha256" || fail "invalid SDK checksum"
            case "$expected" in ''|*[!0-9a-fA-F]*) fail "invalid SDK checksum" ;; esac
            [ "${#expected}" -eq 64 ] || fail "invalid SDK checksum length"
            if command -v sha256sum >/dev/null 2>&1; then
                actual=$(sha256sum "$tmp_dir/sdk.tar.gz")
            else
                actual=$(shasum -a 256 "$tmp_dir/sdk.tar.gz")
            fi
            actual=${actual%% *}
            [ "$actual" = "$expected" ] || fail "SDK checksum mismatch"
            mkdir "$tmp_dir/sdk"
            tar -xzf "$tmp_dir/sdk.tar.gz" -C "$tmp_dir/sdk" || fail "could not unpack SDK"
            if [ -x "$tmp_dir/sdk/bin/termage" ] && [ -f "$tmp_dir/sdk/include/termage/termage.hpp" ] &&
               [ -f "$tmp_dir/sdk/include/termage.h" ] &&
               [ -n "$(find "$tmp_dir/sdk" -name termageConfig.cmake -print)" ]; then
                mkdir -p "$PREFIX"
                cp -R "$tmp_dir/sdk/." "$PREFIX/" || fail "could not install SDK"
                printf '\nTermage %s installed in %s\n' "$VERSION" "$PREFIX"
                printf 'CLI: %s/bin/termage\n' "$PREFIX"
                printf 'Add %s/bin to PATH if needed. Use CMAKE_PREFIX_PATH=%s for CMake.\n' "$PREFIX" "$PREFIX"
                printf 'For pkg-config, locate termage.pc under %s.\n' "$PREFIX"
                exit 0
            fi
            printf 'Release SDK lacks the CLI or CMake package; building from source.\n' >&2
            ;;
        404) printf 'No SDK checksum for this release; building from source.\n' >&2 ;;
        *) fail "SDK checksum download returned HTTP $code" ;;
    esac
fi
command -v cmake >/dev/null 2>&1 || fail "CMake is required for source builds"
archive_url="https://github.com/$REPOSITORY/archive/refs/tags/$tag.tar.gz"
curl -fsSL "$archive_url" -o "$tmp_dir/source.tar.gz" || \
    fail "could not download GitHub source archive for $tag"

source_dir="$tmp_dir/source"
mkdir "$source_dir"
tar -xzf "$tmp_dir/source.tar.gz" -C "$source_dir" --strip-components=1 || \
    fail "could not unpack release archive"
[ -f "$source_dir/CMakeLists.txt" ] || fail "release archive has an unexpected layout"
[ -f "$source_dir/cli/cli.h" ] || fail "this release does not include the Termage CLI"
# GitHub archives omit the Git metadata used to determine the build version.
printf '%s\n' "$VERSION" > "$source_dir/.termage-version"

cmake -S "$source_dir" -B "$tmp_dir/build" \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DTERMAGE_BUILD_TESTS=OFF \
    -DTERMAGE_BUILD_CLI=ON \
    -DTERMAGE_JPEG=vendor \
    -DTERMAGE_WEBP=vendor
cmake --build "$tmp_dir/build" --parallel
cmake --install "$tmp_dir/build"

printf '\nTermage %s is installed in %s\n' "$VERSION" "$PREFIX"
printf 'CLI: %s/bin/termage (add %s/bin to PATH if needed)\n' "$PREFIX" "$PREFIX"
printf 'CMake: set CMAKE_PREFIX_PATH=%s if needed.\n' "$PREFIX"
printf 'C++ header: %s/include/termage/termage.hpp\n' "$PREFIX"
printf 'For pkg-config, add %s/lib/pkgconfig to PKG_CONFIG_PATH if needed.\n' "$PREFIX"
printf 'Link C applications with: pkg-config --cflags --libs termage\n'
