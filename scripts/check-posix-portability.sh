#!/bin/sh
# Compile the generic providers against the Linux host SDK without running
# target code or changing the normal native selection.
set -eu
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then
    echo "This compile-only check requires a Linux host" >&2
    exit 1
fi

for mode in defaults extensions; do
    case "$mode" in
        defaults) features="" ;;
        extensions) features="-DTERMAGE_UNIX_WINSIZE=1 -DTERMAGE_UNIX_WINSIZE_PIXELS=1 -DTERMAGE_UNIX_CURSOR_QUERY=1 -DTERMAGE_UNIX_STAT_TIM=1" ;;
    esac
    while read -r provider source; do
        case "$provider" in
            common|posix|unix_generic)
                # Intentional word splitting for the feature flags.
                "${CC:-cc}" -std=c17 -Wall -Wextra -Werror -fsyntax-only \
                    -DTERMAGE_TEST_GENERIC -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 \
                    $features -Iinclude -Isrc -Isrc/core -Isrc/backends -Isrc/codec \
                    -Isrc/detect -Isrc/passthrough -Ivendor/miniz -Ivendor/jpeg \
                    -Ivendor/webp "$source"
                ;;
        esac
    done < src/platform/sources.txt
    echo "Generic Unix compile-only check passed ($mode)"
done
