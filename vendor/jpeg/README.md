# stb_image JPEG vendoring

This directory vendors `stb_image.h` from the `nothings/stb` repository at
commit `2c980bb59875b0d32144a71867fbdebb2f77cd20` (the repository's current
`master` commit fetched on 2026-09-07).

Source URL:

<https://raw.githubusercontent.com/nothings/stb/2c980bb59875b0d32144a71867fbdebb2f77cd20/stb_image.h>

The pinned header reports version 2.30. `src/codec/jpeg_decode.c` enables only
the JPEG decoder and uses `stbi_load_from_memory` to produce RGBA8 pixels. The
header is third-party code; see `LICENSE` for its license text.

## Build and update

The vendored `stb_image_impl.c` is the only compiled JPEG vendor translation
unit. Keep the upstream header unchanged. The build uses `STBI_ONLY_JPEG`,
`STBI_NO_STDIO`, `STBI_NO_SIMD`, and `STBI_MAX_DIMENSIONS=16384` in both
the normal build and amalgamation. The system backend uses the internal
`jpeg_backend.h` interface.

For an upstream update, change the pinned commit and source URL above, update
`LICENSE` if needed, and review the JPEG fixtures, parity tests, and fuzz
coverage together. See [codec parity tests](../../tests/parity/README.md).
