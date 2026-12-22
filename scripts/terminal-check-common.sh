#!/bin/sh
# Shared helpers for optional interactive terminal checks.

terminal_check_root()
{
    CDPATH='' cd "$(dirname "$0")/.." && pwd
}

terminal_check_skip()
{
    printf 'SKIP: %s conformance: %s\n' "$1" "$2" >&2
    exit 77
}

terminal_check_is_tty()
{
    [ -t 0 ] && [ -t 1 ]
}

terminal_check_fake()
{
    candidate=${TERMAGE_FAKE_TERMINAL:-$1/build/tests/termage_fake_terminal}
    if [ ! -x "$candidate" ] && [ -x "$1/build/termage_fake_terminal" ]; then
        candidate=$1/build/termage_fake_terminal
    fi
    printf '%s\n' "$candidate"
}
