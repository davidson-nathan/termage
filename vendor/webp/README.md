# Vendored libwebp decoder

This directory contains the decode-only source subset from **libwebp v1.4.0**.

- Pinned version: `v1.4.0`
- Source URL:
  <https://github.com/webmproject/libwebp/archive/refs/tags/v1.4.0.tar.gz>
- License: `LICENSE` (BSD-3-Clause, copied from the release's `COPYING` file)
- Required include directory: `vendor/webp` (the wrapper includes
  `src/webp/decode.h`, and libwebp's internal headers use the same prefix)

The source layout is preserved because libwebp uses includes such as
`src/dec/vp8_dec.h`. The `src/enc/` directory contains only the two headers
needed by the shared lossless DSP header; no encoder source is compiled.

## Build configuration

Define `HAVE_CONFIG_H` so `src/webp/config.h` disables SIMD and threading.
Do not define `WEBP_USE_SSE2`, `WEBP_USE_SSE41`, `WEBP_USE_AVX2`,
`WEBP_USE_NEON`, `WEBP_USE_MSA`, or other SIMD feature macros. The decoder
uses the scalar path with `use_threads=0`. Encoder and mux C sources are
excluded.

## Compiled source inventory


This is the complete decode-only + demux list (31 C translation units). CMake
and the amalgamation generator must stay in lockstep with it. The list is
intentionally limited to the decoder and animation demux; it does not provide a
public encoder or mux implementation.

### Decoder (`src/dec/`)

```text
src/dec/alpha_dec.c
src/dec/buffer_dec.c
src/dec/frame_dec.c
src/dec/idec_dec.c
src/dec/io_dec.c
src/dec/quant_dec.c
src/dec/tree_dec.c
src/dec/vp8_dec.c
src/dec/vp8l_dec.c
src/dec/webp_dec.c
```

### Scalar DSP (`src/dsp/`)

```text
src/dsp/alpha_processing.c
src/dsp/cpu.c
src/dsp/dec.c
src/dsp/dec_clip_tables.c
src/dsp/filters.c
src/dsp/lossless.c
src/dsp/rescaler.c
src/dsp/upsampling.c
src/dsp/yuv.c
```

### Utilities (`src/utils/`)

```text
src/utils/bit_reader_utils.c
src/utils/color_cache_utils.c
src/utils/filters_utils.c
src/utils/huffman_utils.c
src/utils/palette.c
src/utils/quant_levels_dec_utils.c
src/utils/random_utils.c
src/utils/rescaler_utils.c
src/utils/thread_utils.c
src/utils/utils.c
```

### Animation demux (`src/demux/`)

```text
src/demux/anim_decode.c
src/demux/demux.c
```

The two demux files are required by Plan 070's animated-WebP path. The vendored
backend uses `MODE_RGBA` and sets `use_threads=0` so static and animated
decoding share the same deterministic scalar path. The system build uses the
same `webp_backend.h` seam and links `libwebp` plus `libwebpdemux`, so selecting
system libraries does not remove animation support.

## Updating

Update the pinned release, source inventory, README, and license when needed.
Keep `TERMAGE_WEBP_SOURCES` in `CMakeLists.txt` and `WEBP_REL_SOURCES` in
`tools/amalgamate.py` in sync. Review WebP fixtures and parity/fuzz coverage
with each update. Record any upstream source patches and their reasons here.
See [codec parity tests](../../tests/parity/README.md).
