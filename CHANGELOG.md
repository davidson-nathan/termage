# Changelog

Release notes for Termage are listed in reverse chronological order.

## [0.2.0] — 2026-12-13

### Added

- Add embedded terminal surfaces for caller-paced rendering, placement, cursor control, and cleanup.
- Add bounded frame streaming, nonblocking sources, queue policies, and reusable renderer sessions.
- Add BlockFit and Dot-cell renderers with configurable color depth and dithering.
- Add Kitty animation capability probing, partial frame updates, optional zlib transport, and double buffering.
- Add terminal pixel geometry support for image placement.
- Add a source installer and deterministic release bundles for supported bindings.

### Changed

- Derive release versions from Git metadata and track the shared-library ABI series separately from release versions.
- Split C++ and Go bindings into feature-specific modules.
- Reorganize integration, rendering, installation, and contributor documentation.
- Improve compiler and linker portability through feature checks.
- Expand ABI, cross-language, protocol, and release consumer validation.

### Fixed

- Harden size calculations and allocation limits across image decoding, animation, scaling, and streaming.
- Improve cursor handling, output buffering, and partial-write handling in rendering sessions.

## [0.1.0] — 2026-12-11

### Added

- Introduce the C terminal image rendering library and C++20, Rust, and Go bindings.
- Detect and render Kitty, iTerm2, and SIXEL graphics with a half-block fallback.
- Add PNG, JPEG, WebP, and GIF decoding, plus optional SVG decoding.
- Add animation playback, JPEG EXIF orientation, and vendor or system codec selection.
- Add AVX2 and NEON box downscaling with scalar fallback.
- Add CMake installation, pkg-config metadata, and release packaging.
- Add protocol conformance, codec parity, unit, and fuzz tests.
