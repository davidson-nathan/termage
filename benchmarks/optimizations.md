# BlockFit and Kitty performance

The [saved comparison](results/2026-12-18.csv) measures the combined working-tree
changes against `da2249d`. The results do not isolate individual optimizations.
See the [benchmark guide](README.md) for measurement settings and limitations.

## BlockFit

BlockFit approximates each terminal cell with a block glyph and foreground/background colors. It evaluates candidate glyph masks against a grid of sampled pixels and chooses the lowest weighted color error.

- **Less repeated work in fitting.** `Blockfit_FitCell` now loads RGB samples into local arrays once per cell. The sample-to-mask bit positions are prepared once per encode, and candidate masks are static tables. The earlier loop recalculated positions and addressed the image for each candidate and each pass. The same weighted error calculation still selects the glyph.
- **Reuse across animation frames.** In prepared sessions, the encoder compares each cell's scaled samples with the previous frame. When samples and rendering settings match, it reuses the fitted cell. Unchanged cells can also be omitted from terminal output. This saves repeated candidate searches when only a small area changes.
- **Limits.** Sample reuse requires dithering to be off and matching dimensions, grid, color depth and glyph settings. Scaling and comparison still run. A fully changing frame needs fitting again.

The still-photo median fell from 19.675 to 15.297 ms (22.3%). Localized animation fell from 13.537 to 1.881 ms (86.1%). The larger animation gain is consistent with avoiding expensive fits for unchanged cells.

Source: [BlockFit encoder](../src/backends/blockfit.c).

## Kitty

Kitty can receive raw RGB/RGBA pixels or PNG data. Both are base64-encoded and sent in protocol chunks.

- **Avoid PNG encoding locally.** The previous default encoded PNG and compared its size with raw pixels. The new automatic policy uses raw pixels locally and attempts PNG over SSH. Skipping PNG filtering and compression removes a substantial CPU cost on the local path.
- **Cheaper encoding when PNG is selected.** The fast PNG profile uses a fixed Sub filter and low compression level. PNG is retained only when smaller than raw data. Retained PNG inputs have their own pass-through path.
- **Less copying and repeated work.** RGB packing writes directly into reserved space, and chunk encoding writes base64 into the output buffer. Eligible local still images can reuse a transmitted image with a placement command. Animation has separate partial-frame selection and payload handling.

The still-photo median fell from 61.801 to 3.970 ms (93.6%). Output rose from about 525 KB to 857 KB per frame. A separate three-run check with forced PNG measured 62.26 to 14.94 ms.
Local raw output trades bandwidth for CPU time. Actual terminal and network
performance can differ.

The still-image benchmark creates a fresh image for each draw, so the placement-only reuse path does not explain its large speedup. The counting sink also excludes actual terminal transmission.

Related sources include the [Kitty still encoder](../src/backends/kitty_graphics.c),
[animation encoder](../src/backends/kitty_graphics_anim.c),
[PNG encoder](../src/codec/png_encode.c), and
[payload policy](../docs/protocols/kitty-graphics.md).
