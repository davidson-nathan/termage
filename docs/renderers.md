# Terminal graphics protocols and text-cell renderers

Termage offers two ways to display images. Kitty graphics, iTerm2, and SIXEL
send pixel graphics. BlockFit, Dot-cell, and Halfblock use colored Unicode
characters. Let Termage detect the renderer or set `TERMAGE_PROTOCOL` to
choose one.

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

Without an override, Termage checks for a GNU Screen session first. Otherwise,
it tries Kitty and SIXEL probes, then checks the environment for Kitty, iTerm2,
SIXEL, or Halfblock. If no candidate matches, it selects BlockFit. Automatic
detection never selects Dot-cell. In tmux, a suitable TTY enables
graphics probing through passthrough. Environment scanning still runs when
active probing is unavailable. See [Terminal matrix](terminals.md) for
terminal-specific detection behavior.

Selection precedence during detection is

1. A named `TERMAGE_PROTOCOL` forces its renderer.
2. `termage_config.protocol_override` forces its renderer until either setter clears it.
3. GNU Screen selects Halfblock.
4. An allowed application preference selects its renderer.
5. The automatic ranking above selects the first matching protocol.

Use `termage_set_protocol_preferred` to set a preference and
`termage_set_protocol_auto` to clear both the preference and config override.
Both invalidate the current resolution. Selection occurs at detection time and
does not retry after a drawing error.

| Preference | Evidence required |
| --- | --- |
| Kitty graphics | Successful Kitty graphics probe. Errors, timeouts and absent probes reject the preference. |
| SIXEL | A positive DA1 reply, or no DA1 reply and no contradictory environment candidate set. A DA1 reply without attribute 4 rejects the preference. |
| iTerm2 | No candidate set, or an environment candidate set containing iTerm2. There is no iTerm2 capability query, so an unidentified terminal may display the OSC payload as text. |
| Halfblock, BlockFit, Dot-cell | Always allowed after the higher-priority rules. |

A contradictory candidate set contains at least one known candidate and excludes
the preferred protocol. These sets reflect the existing detection rules and may
omit support available in some terminal builds. See [terminal detection](terminals.md).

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

These behaviors reduce output and per-frame allocation when frames share
content. Measure your image sequence with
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
