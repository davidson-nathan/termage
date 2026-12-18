# Terminal graphics protocols and text-cell renderers

Termage uses Kitty graphics, iTerm2, or SIXEL to display images as pixels.
BlockFit, Dot-cell, and Halfblock display images using colored Unicode
characters. Let Termage detect the renderer automatically or set
`TERMAGE_PROTOCOL` to choose one.

## Available renderers

| Renderer | Selector | Output |
| --- | --- | --- |
| [Kitty graphics](protocols/kitty-graphics.md) | `kitty` | Bitmap graphics with image IDs, placement, and animation capabilities. |
| [iTerm2](protocols/iterm2.md) | `iterm2` | Inline bitmap graphics sent through OSC 1337. |
| [SIXEL](protocols/sixel.md) | `sixel` | Palette-based bitmap graphics encoded in six-pixel bands. |
| BlockFit | `blockfit` | Fits a block or shade glyph and two colors to each terminal cell. |
| Dot-cell | `dot-cell` | Uses a 2×4 Braille pattern and two colors per cell. |
| Halfblock | `halfblock` | Uses an upper-half-block glyph to display two stacked color regions per cell. |

See [Terminal compatibility](terminals.md) for supported hosts and settings.

## Automatic selection and overrides

`TERMAGE_PROTOCOL=auto` is the only `TERMAGE_PROTOCOL` value that delegates to
detection. A named selector forces that renderer, including `blockfit`,
`dot-cell`, and `halfblock`; it does not check that the terminal can display the
selected glyphs or support the selected image protocol. `none` is not a valid
selector. An invalid value is ignored by the environment scan.

Without an override, the resolver prefers halfblock when `STY` identifies a GNU
Screen session, then a successful Kitty graphics probe, then a successful SIXEL
probe, then conclusive environment candidates for Kitty, iTerm2, SIXEL, and
halfblock. If no candidate resolves, it selects BlockFit. In particular,
automatic detection does not select Dot-cell. In tmux, a suitable TTY enables
graphics probing through passthrough. Environment scanning still runs when
active probing is unavailable. See [Terminal matrix](terminals.md) for
terminal-specific detection behavior.

## Display images with a graphics protocol

From the repository root, build the viewer and try automatic detection:

```sh
make lib c-sample-build
./build/showpng_c samples/data/chicky_512.png 40
```

On a compatible terminal, use the matching selector to force a graphics
protocol:

```sh
TERMAGE_PROTOCOL=kitty ./build/showpng_c samples/data/chicky_512.png 40
TERMAGE_PROTOCOL=iterm2 ./build/showpng_c samples/data/chicky_512.png 40
TERMAGE_PROTOCOL=sixel ./build/showpng_c samples/data/chicky_512.png 40
```

Replace the sample path with your image. The final argument sets the width in
terminal columns. Omit the optional row argument to let Termage compute the
height. Inside tmux, see [graphics passthrough setup](protocols/tmux.md).

All six renderers can display PNG, JPEG (`.jpg` or `.jpeg`), WebP, GIF, and QOI
images. Builds with optional SVG support can also display static SVG. See
[Image formats and limits](image-formats.md) for details.

Kitty graphics supports
[image layering](protocols/kitty-graphics.md#text-overlays) and
[animation](protocols/kitty-graphics.md#animation-capabilities-and-fallbacks).
iTerm2 can reuse retained PNG, JPEG, and single-frame GIF/WebP bytes, passes
unmodified GIF/WebP animations through as one original-byte payload, and
encodes other sources as PNG. SIXEL and the three text-cell renderers play GIF
and WebP animations host-paced; BlockFit and Dot-cell redraw in place through a
saved-cursor anchor.
With SIXEL, pass `--dither` to the viewer or set `termage_config.sixel_dither`
in an application to enable Floyd–Steinberg palette dithering.

Kitty payload selection for still images is controlled by
`TERMAGE_KITTY_GRAPHICS_PAYLOAD` (`raw`, `png`, or `auto`): `auto`, the default,
sends raw pixels locally and PNG when an SSH variable is non-empty. See
[Kitty payload selection](protocols/kitty-graphics.md#payload-selection).
Repeated still draws on Kitty or Ghostty can reuse the transmitted raster with
an `a=p` placement-only command; see
[Redraw reuse](protocols/kitty-graphics.md#redraw-reuse-ap).

### SIXEL palette and dithering

`sixel_dither` is opt-in (`termage_config.sixel_dither`, the viewer's
`--dither`, or `probecap --dither` for reporting only). It selects the SIXEL
encoder policy:

| `sixel_dither` | Palette limit | Dithering |
| --- | --- | --- |
| `0` (default) | 32 colors | off |
| `1` | 256 colors | Floyd–Steinberg |

Dithering reduces banding on gradients and photos but adds visible dither
texture and uses a larger palette. It is a quality tradeoff, not a guaranteed
speed improvement; compare both settings with
`bench_render --protocol sixel --sixel-dither on` and `off` on the same
workload. Values other than `0` and `1` are rejected at context creation.

## Display images without a graphics protocol

Use BlockFit, Dot-cell, or Halfblock in QTerminal, Alacritty, or any terminal
where a graphics protocol is unavailable. These renderers use terminal glyphs
and colors and work inside multiplexers without graphics passthrough.

```sh
TERMAGE_PROTOCOL=blockfit ./build/showpng_c samples/data/chicky_512.png 40
TERMAGE_PROTOCOL=dot-cell ./build/showpng_c samples/data/chicky_512.png 40
TERMAGE_PROTOCOL=halfblock ./build/showpng_c samples/data/chicky_512.png 40
```

Applications can select any renderer through
[`termage_config.protocol_override`](api.md#termage_config).

### Text-cell settings

The following environment values are read during detection. An equivalent
explicit `termage_config` value takes precedence over the corresponding
environment setting. Zero/inherit values leave the setting available to
environment configuration.

| Variable | Accepted values | Effect |
| --- | --- | --- |
| `TERMAGE_RES` | `low`, `medium`, `high`, `extra` | Selects the cell sampling preset. Defaults to `high`. |
| `TERMAGE_DITHER` | `off`, `fs` | Disables or enables Floyd-Steinberg dithering for cell renderers. The default is off except where a preset supplies another default. |
| `TERMAGE_DEPTH` | `16`, `256`, `24` | Selects VGA 16-color, xterm-256, or truecolor output for cell renderers. Defaults to 24. |
| `TERMAGE_BLOCKFIT_GRID` | `2`, `4`, `8` | Sets BlockFit source samples per cell dimension. Defaults to 8. |
| `TERMAGE_BLOCKFIT_GLYPHS` | `minimal`, `standard`, `full` | Selects BlockFit's glyph candidate set. Defaults to `standard`. |
| `TERMAGE_CELL` | `<width>x<height>` | Supplies explicit cell dimensions in pixels and skips the cell-size query. |

The presets set these inherited values:

| Preset | Grid | BlockFit glyphs | Dithering |
| --- | --- | --- | --- |
| `low` | 2×2 | minimal | off |
| `medium` | 4×4 | standard | off |
| `high` | 8×8 | standard | off |
| `extra` | 8×8 | full | Floyd-Steinberg |

Explicit `TERMAGE_BLOCKFIT_GRID`, `TERMAGE_BLOCKFIT_GLYPHS`, and
`TERMAGE_DITHER` values override the corresponding preset defaults. A
`termage_config` value explicitly supplied by the application takes precedence
over environment values. `color_depth_hint` accepts 16, 256, or 24; zero allows
`TERMAGE_DEPTH` to set the depth during detection.

### Prepared sessions and redraw

During animation and repeated draws, BlockFit and Dot-cell keep their working
buffers in the prepared renderer session instead of allocating them for every
frame, and emit only cells whose output changed.

- **BlockFit:** when dithering is off, a cell whose source samples are
  byte-identical to the previous frame reuses the previous fitted glyph and
  colors. With Floyd–Steinberg dithering, sample reuse is disabled because
  quantization error diffuses across cell boundaries; changed output cells are
  still skipped. Protected (occluded) cells are never fitted or overwritten.
- **Dot-cell:** compares the final Braille codepoint, foreground, and background
  per cell. An unchanged frame emits no cell bytes. In dense mode, each
  non-occluded cell is emitted with its own cursor move and SGR pair instead of
  grouping contiguous changes into runs. Protected cells are not overwritten.

These behaviors reduce emitted output and per-frame allocation. They are not a
universal speed guarantee; measure a specific image sequence with
`bench_render --mode anim --workload localized`.

### Streaming queues and drop policies

Streaming animation uses a bounded queue
(`termage_animation_options.queue_depth`, default 3, maximum 4096). A deeper
queue absorbs bursts but adds latency and working memory; a shallow queue keeps
playback closer to the source. When the queue is full:

| Policy | Full-queue behavior | Favors |
| --- | --- | --- |
| `TERMAGE_ANIMATION_DROP_OLDEST` | Releases the oldest queued frame | Freshest frame and low latency |
| `TERMAGE_ANIMATION_DROP_UNTIL_DUE` | Releases only frames whose due time has passed; returns `WOULD_BLOCK` if none can be released | Keeping not-yet-due frames without waiting on future frames |
| `TERMAGE_ANIMATION_BACKPRESSURE` | Returns `WOULD_BLOCK` | Preserving every frame; the producer retries |

See [`termage_animation_drop_policy`](api.md#termage_animation_drop_policy) for
the exact return behavior.

### Compare text-cell image quality

At the same output size and color depth, a starting order for typical photos
from lower to higher fidelity is **Halfblock → Dot-cell → BlockFit**. The image
and terminal font can change that order. Dot-cell can show fine, high-contrast
lines when the font renders Braille clearly. Halfblock's solid color regions can
look smoother on gradients.

| Renderer | Quality controls |
| --- | --- |
| Halfblock | Adjust color depth, dithering, and output size. Each cell always represents two vertical color regions. The resolution preset affects only the inherited dithering setting. |
| Dot-cell | Adjust the shared controls and use `TERMAGE_RES` to change source sampling. `low` uses 2×2 samples per cell, `medium` uses 4×4, and `high` and `extra` both use 8×8. The output uses a 2×4 Braille pattern at every preset. |
| BlockFit | Offers the most controls. Use the shared controls and `TERMAGE_RES`, or set `TERMAGE_BLOCKFIT_GRID` and `TERMAGE_BLOCKFIT_GLYPHS` independently. Larger grids give the fitter more source samples, and larger glyph sets give it more shapes to choose from. |

- Increase the output size in terminal columns and rows to give the renderer
  more cells for detail. Use `TERMAGE_CELL` with the measured cell dimensions if
  the terminal reports the wrong size and the image looks stretched.
- Set `TERMAGE_DEPTH=24` for truecolor on supported terminals, or use `256` or
  `16` for a smaller palette. At 256 or 16 colors, `TERMAGE_DITHER=fs` can
  reduce gradient banding, while `off` avoids dither texture. Dithering has no
  effect at 24-bit color depth.
- For photos with truecolor, try
  `TERMAGE_PROTOCOL=blockfit TERMAGE_RES=extra TERMAGE_DEPTH=24`. Use
  `TERMAGE_RES=low` for a smaller sampling grid and a simpler glyph set, or
  `high` for the default balance.

### Compare text-cell presets in the gallery

Run the gallery from the repository root to compare the renderers at the same
target size. The script builds the sample and supplies the bundled images.

```sh
TERMAGE_PROTOCOL=halfblock ./scripts/gallery.sh 18 10
TERMAGE_PROTOCOL=dot-cell TERMAGE_RES=high ./scripts/gallery.sh 18 10
TERMAGE_PROTOCOL=blockfit TERMAGE_RES=low ./scripts/gallery.sh 18 10
TERMAGE_PROTOCOL=blockfit TERMAGE_RES=extra ./scripts/gallery.sh 18 10
```

To tune BlockFit explicitly at a lower color depth, choose a grid, glyph set,
and dithering mode together:

```sh
TERMAGE_PROTOCOL=blockfit TERMAGE_BLOCKFIT_GRID=8 TERMAGE_BLOCKFIT_GLYPHS=full \
  TERMAGE_DEPTH=256 TERMAGE_DITHER=fs ./scripts/gallery.sh 18 10
```

See the [gallery guide](gallery.md) for layout options and graphics protocol
examples.

### Troubleshoot glyphs and aspect ratio

- Check that the terminal font contains the block and Braille characters used by
  the selected strategy. Missing glyphs and font fallback can change widths or
  appearance.
- Compare output at the actual terminal size and font. Cell pixel dimensions
  influence scaling and aspect preservation.
- If a font renders only a limited set of block characters consistently, try
  `TERMAGE_RES=low`. Its BlockFit preset uses the minimal glyph set.
- If BlockFit glyph coverage is still unsuitable, use
  `TERMAGE_PROTOCOL=halfblock`. Halfblock uses a single glyph and is the
  automatic choice under GNU Screen.
- Set `TERMAGE_CELL=8x16` (or the measured cell dimensions) when the terminal
  does not report accurate cell dimensions.

## Benchmark renderers

`bench_render` is a developer benchmark built from `benchmarks/bench-render.c`. See
the [benchmark framework](../benchmarks/README.md) for comparisons and saved results. It
renders the committed sample images through each backend into a counting write
sink, so it does not need a compatible terminal. Build the `bench_render`
target and run the binary from the build directory:

```sh
cmake --build build --target bench_render
./build/benchmarks/bench_render --protocol all --mode still --workload photo --cols 80 --rows 24 --frames 10 --warmup 2
./build/benchmarks/bench_render --protocol sixel --sixel-dither on --json
```

`bench_render` links `termage_bench_static`, a separate static build of the
library compiled with `TERMAGE_BENCH_INSTRUMENT=1`. That build adds timing hooks
around the box scaler and background compositor. The normal `termage_static` and
`termage_shared` libraries are built without the define, so production draw
paths carry no benchmark timing instrumentation. The counting write sink is
also benchmark-only: it records bytes and callback time instead of writing to a
terminal.

| Option | Values | Default |
| --- | --- | --- |
| `--protocol` | `all`, `blockfit`, `halfblock`, `dot-cell`, `kitty`, `iterm2`, `sixel` | `all` |
| `--mode` | `still`, `anim` | `still` |
| `--workload` | `photo`, `gradient`, `localized` | `photo` |
| `--cols`, `--rows` | positive integers | `80`, `24` |
| `--frames`, `--warmup` | frame counts | `10`, `2` |
| `--json` | structured JSON instead of table rows | off |
| `--res` | `low`, `medium`, `high`, `extra` | inherit |
| `--blockfit-grid` | `2`, `4`, `8` | inherit |
| `--blockfit-glyphs` | `minimal`, `standard`, `full` | inherit |
| `--dither` | `off`, `fs` | inherit |
| `--sixel-dither` | `on`, `off` | unset |

The `photo` workload uses the sample JPEG, `gradient` the sample PNG, and
`localized` regenerates a moving high-contrast region each frame. `--mode still`
calls `termage_draw` and `termage_flush` per frame, creating a fresh image handle
from the source pixels each time so repeated draws do not reuse a prior Kitty
raster. `--mode anim` drives the host-paced streaming animation pipeline: it
pushes RGBA frame copies with 10 ms presentation timestamps and durations into a
`termage_animation` configured with queue depth 3 and `DROP_OLDEST`, calls
`termage_animation_play` for the first frame, waits until `next_due_ms`, and
calls `termage_animation_tick` for later frames. After the last frame it calls
`termage_animation_end_stream` and ticks once more to drain the queue.

Each result reports thread CPU time (`CLOCK_THREAD_CPUTIME_ID`) and wall time
(`CLOCK_MONOTONIC`) separately. Every `_cpu_ms` field uses the thread CPU clock;
every `_wall_ms` field uses the monotonic wall clock.

| Metric | Meaning |
| --- | --- |
| `median_wall_ms`, `p95_wall_ms` | Median and 95th percentile of per-frame wall time around the draw or play/tick call for measured frames (warmup excluded) |
| `median_cpu_ms`, `p95_cpu_ms` | Median and 95th percentile of per-frame thread CPU time for the same calls and measured frames |
| `render_cpu_ms` | Sum of per-frame thread CPU time over measured frames |
| `render_wall_ms` | Sum of per-frame wall time over measured frames |
| `scale_composite_cpu_ms` | Sum of thread CPU time inside the box scaler and background compositor over measured frames |
| `backend_encode_cpu_ms` | Sum over measured frames of `max(0, frame CPU time - scale/composite CPU time - write-callback CPU time)`; a residual covering dithering, quantization, packing, encoding, and other backend work |
| `write_callback_cpu_ms` | Sum of thread CPU time spent in the counting write callback over measured frames |
| `write_sink` | Literal `counting_simulated`: no terminal I/O, only byte counting and callback timing |
| `total_cpu_ms_per_frame` | `render_cpu_ms` divided by `--frames` |
| `total_wall_ms_per_frame` | `render_wall_ms` divided by `--frames` |
| `bytes`, `bytes_per_frame` | Bytes passed to the sink for measured frames, and the per-frame average |
| `dropped_frames` | Streaming frames released without display, counted across the whole animation run |
| `dropped_frames_scope` | `full_playback_including_warmup` in `anim` mode; `not_applicable` in `still` mode |

Warmup frames are excluded from the CPU and wall percentiles, the render totals,
and the byte and write-callback totals. The wait until `next_due_ms` happens
before each frame is timed, so pacing delay is not included in any per-frame
metric. `dropped_frames` is the exception to warmup exclusion: it is
the delta of the streaming dropped-frame counter from before playback starts
through the final drain, so it includes drops during warmup, the measured
frames, and the drain. The counter increments when the queue policy releases a
frame, when a later due frame supersedes an older one during selection, and when
a frame exceeds a configured lateness limit; `bench_render` leaves the lateness
limit at its default. In `still` mode the field is 0 and the scope is
`not_applicable`.

The `cell_resolution`, `cell_dither`, `blockfit_grid`, `blockfit_glyphs`, and
`sixel_dither` fields are read from the created context, so they report resolved
settings rather than requested option values. No fixed FPS, speedup, or byte
ratio is published here: run the tool on the target host with the image mix and
settings you care about. The benchmark fixes the drop policy at `DROP_OLDEST`;
use the streaming APIs to compare queue and drop policies.
