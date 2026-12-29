# Private platform organization

Termage currently builds for Linux and macOS. The public header and ABI remain
independent of platform headers. Windows and generic Unix are reserved targets;
neither is enabled for native builds. The existing Emscripten browser build
uses the compatible POSIX providers through `TERMAGE_TARGET_EMSCRIPTEN` and
`TERMAGE_HAS_POSIX_COMPAT`.

## Source selection

`src/platform/platform.h` identifies the target using numeric
`TERMAGE_OS_*` flags. Use `TERMAGE_OS_POSIX` for a shared POSIX facility,
and the individual target flags for target decisions. Compiler and CPU checks
remain separate from OS checks. Apple targets other than macOS are rejected.

Register every C source in `src/platform/sources.txt`. Each line contains a
provider class and a repository-relative path. The supported classes are
`common`, `posix`, `linux` and `macos`. CMake and the Rust build select
providers for the target. The browser build reads the same manifest. The amalgamator emits guarded sections for native
providers and checks the manifest against the source tree. Keep native source
files guarded as well so they can coexist in the generated translation unit.
Regenerate the Go, Python and Node snapshots with
`bash scripts/sync-amalgamation.sh` and verify them with
`bash scripts/check-amalgamation.sh`.

## Private contracts

| Contract | Responsibility |
| --- | --- |
| `platform/io.h` | Write to a borrowed descriptor and report the exact consumed prefix. Buffering and callback policy stay in the writer. |
| `platform/time.h` | Monotonic nanoseconds and optional thread CPU nanoseconds. Failed or overflowing samples return false and leave the output untouched. |
| `platform/file.h` | Bounded reads, owned canonical paths and file identity snapshots. Validate the canonical path, identity, nanosecond timestamps and PNG signature before local transport. |
| `platform/terminal.h` | Borrowed tty identification, independent grid and pixel dimensions, and bounded cursor queries with restoration. |
| `platform/env.h` | Borrow the process environment and retrieve values. Detection also accepts a caller-supplied environment array. |

The POSIX implementations live in `src/platform/*_posix.c` and
`src/detect/probe_posix.c`. The narrow `detect/termios_util.h` contract
contains native types and is guarded for POSIX only. The host-fed probe parser,
renderers, protocol selection and output buffering remain shared. Linux uses
`st_mtim` and `st_ctim`. macOS uses the SDK's POSIX nanosecond members or
its `st_*timespec` members according to feature visibility.

SVG remains optional. Its loader and once-only initialization are contained in
`src/codec/svg.c` behind `TERMAGE_CODEC_SVG`. Loaded libraries are pinned for
the process lifetime. CMake links loader and thread libraries only when SVG is
enabled. CMake checks the optional thread CPU clock; direct builds use the
clock when its identifier is available. Define `TERMAGE_HAS_THREAD_CPU_CLOCK=0`
to disable it explicitly. Unavailable CPU samples are discarded.

The standalone amalgamation defaults to the vendor codecs with SVG disabled.
It supplies feature-test defaults before system headers and respects existing
feature settings. Consumers that define `_POSIX_C_SOURCE` should use
200809L or later and compile with the platform's POSIX/XSI declarations
available.

## Adding a platform

1. Add target identification and configure-time selection, then register the
   required native providers and update the amalgamator and Rust selection.
2. Implement each private contract with explicit ownership, error mapping,
   monotonic deadlines and restoration on every exit. Reuse a POSIX provider
   only when its facilities and behavior are available on the new target.
3. Keep native headers and feature-test definitions in native implementation
   files or narrowly guarded native headers. Avoid changing public structs or
   renderer defaults.
4. Check native static and shared builds, installation, ABI exports, standalone
   C and C++ consumers, bindings, and generated snapshot freshness.
5. Run terminal, file, writer, SIMD parity and optional SVG tests on each
   supported target. Compare detection, writer and renderer performance.

## Review checklist

- [ ] Exactly one provider defines each private operation on each target.
- [ ] No platform header leaks into the installed C API.
- [ ] Clock failures cannot produce a duration or extend a deadline.
- [ ] Partial writes retain the unwritten suffix and do not replay framing.
- [ ] Terminal state and descriptor flags are restored after errors and timeouts.
- [ ] Grid-only operations work without pixel dimensions.
- [ ] File replacement or modification forces direct PNG transport.
- [ ] Generated builds retain guarded native includes and match the manifest.

Windows console I/O, timing, files, environment access and probe handling remain
for Plan 170. Windows support requires native terminal validation. Plan 180
covers a generic Unix target.
