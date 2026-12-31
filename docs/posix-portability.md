# POSIX portability

Linux and macOS have native builds. Windows x64 has a separate native build
and [Windows build instructions](installing-and-packaging.md#windows-x64-target).
Generic Unix provides POSIX source compatibility, unverified on individual
systems. No binary packages are promised for individual Generic Unix systems.

## Build from source

Use CMake 3.21+, Python 3.10+, a C17 or newer compiler, and POSIX.1-2008
development headers and libraries. A monotonic clock, terminal I/O, file
descriptors, and polling are required. The build checks for required facilities
and links separate math or clock libraries when needed.

```sh
cmake -S . -B build
cmake --build build
cmake --install build --prefix "$HOME/.local"
```

See the [installation guide](installation.md) for linking your application.
For language runtimes and compiler requirements, see the
[binding quickstarts](bindings.md). Runtime availability and package
distribution vary by system.

## Terminal and image behavior

Terminal size and pixel measurements depend on the available system and
terminal facilities. Grid dimensions can remain available without pixel
measurements. Use `TERMAGE_CELL` to supply measured cell dimensions when
needed. If a safe cursor query is unavailable, use host-fed detection or
explicit placement where possible. See [terminal detection](terminals.md).

Kitty file transport requires reliable file identity and timestamps.
When those are unavailable, Termage sends image data directly. Optional SVG
support requires pthreads, a dynamic loader, and the librsvg, cairo and
gobject runtime libraries. See [SVG support](image-formats.md#svg).

Standalone source and binding builds use conservative defaults for optional
Unix extensions. Prefer the CMake build when you need automatic detection of
available terminal and file facilities. When compiling a standalone source
file manually, make POSIX.1-2008 and XSI declarations available before any
system headers and link the math and clock libraries required by your system.
