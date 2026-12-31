# Termage CLI

The installed `termage` executable displays images, plays animations and raw
frames, and reports terminal configuration. Build it with
`-DTERMAGE_BUILD_CLI=ON` (the default). It links the static Termage library.

## Commands

```sh
termage image picture.png
termage image picture.jpg --renderer blockfit --cols 80 --cell-resolution extra
termage image picture.png --renderer kitty --layer behind-text --order 2
termage info picture.webp --json
termage detect --json
termage doctor --no-probe
termage config check --renderer sixel --sixel-dither
termage config show --json --cols 60 --depth 256
termage play animation.gif --loops 2
termage stream frames.rgba --width 640 --height 360 --fps 30 --pixel-format rgba32
termage clear
termage --help
termage --version
```

`image`, `info`, `play` and `stream` accept `-` for stdin. Use `--` before a
filename beginning with a dash. Still images support PNG, JPEG, WebP, GIF,
QOI and optional SVG. SVG requires a build with `TERMAGE_SVG=ON` and the
runtime dependencies described in the [build guide](installing-and-packaging.md).
Kitty and iTerm2 renderers are unavailable on native Windows builds.
`play` loads GIF or WebP animations. `--loops 0` repeats until interrupted.
Raw streams contain consecutive packed frames with no headers or row padding.
The CLI reads RGB24, RGBA32 or BGRA32. The input must end on a frame boundary.

## Configuration

Pass options as `--name value` or `--name=value`. Boolean flags can be
written as `--stretch`, `--stretch=true` or `--stretch=false`. Use
`--config settings.conf` to load a UTF-8 text file with one `name=value`
setting per line. Blank lines and lines beginning with `#` are ignored.

```ini
renderer=blockfit
cols=80
cell-resolution=extra
cell-dither=fs
background=202020FF
```

```sh
termage config check --config settings.conf
termage config show --config settings.conf --json --cols 50
termage image picture.png --config settings.conf --cols 50
```

CLI flags override file settings. The library gives a named
`TERMAGE_PROTOCOL` priority over `--renderer`. Explicit cell settings
override their corresponding environment variables. The environment controls
unspecified settings. Options such as `--cell-size` set the corresponding
library environment setting for this process only.

`config check` validates option values, configuration files, cross-field
padding constraints and known `TERMAGE_*` settings without probing the
terminal. `config show` prints requested settings, including inherited values
as defaults or empty overrides. It does not resolve terminal capabilities.
`doctor` and `detect` report the resolved renderer, cell dimensions, grid
and layer capability bitmask. Probes use stderr when it is a terminal.
`--no-probe` disables active queries and still permits environment detection.
The JSON field `probed` indicates probing was enabled for a terminal, and
does not guarantee a particular terminal responded.

### Options

| Options | Meaning |
| --- | --- |
| `--renderer auto\|kitty\|iterm2\|sixel\|halfblock\|dotcell\|blockfit` | Select the renderer. Named `TERMAGE_PROTOCOL` takes precedence. |
| `--cols N --rows N --stretch` | Size in terminal cells; preserve aspect by default. |
| `--halign left\|center\|right --valign top\|center\|bottom` | Align within the target box. |
| `--padding TOP,RIGHT,BOTTOM,LEFT` | Cell padding. Each padded axis needs an explicit larger size. |
| `--offset XxY --layer above-text\|behind-text\|behind-background --order N` | Pixel offsets and stacking for Kitty. |
| `--origin COL,ROW --preserve-cursor --sync-output` | Zero-based origin and cursor controls. Enable synchronized output only if the terminal supports it. |
| `--probe-timeout MS --no-probe` | Set the probe timeout, 0 for the library default, or disable probing. |
| `--depth 0\|16\|256\|24 --background RRGGBBAA` | Color depth hint and background. Zero depth inherits. |
| `--cell-resolution auto\|low\|medium\|high\|extra` | Text-cell sampling preset. |
| `--cell-dither auto\|off\|fs --sixel-dither --dither` | Set cell/SIXEL dithering. `--dither` sets both. |
| `--blockfit-grid 0\|2\|4\|8 --blockfit-glyphs auto\|minimal\|standard\|full` | BlockFit settings. |
| `--cell-size WxH --exif on\|off` | Override cell pixel size and JPEG orientation handling. |
| `--kitty-payload auto\|raw\|png --kitty-zlib-level 1..9 --kitty-verbose on\|off` | Kitty transport and diagnostic settings. |
| `--windows-output auto\|native\|vt` | Windows console output mode. |
| `--format auto\|png\|jpeg\|webp\|gif\|qoi\|svg` | Require an input format for image/info/play. |
| `--loops N` | Number of animation loops, with 0 for infinite playback. |
| `--width N --height N --fps N --pixel-format rgb24\|rgba32\|bgra32` | Raw stream format and rate. |
| `--queue-depth N --prepared-depth 0\|1\|2 --working-set-mib N` | Streaming queue and memory settings. |
| `--drop-policy oldest\|late\|backpressure --max-lateness-ms N` | Streaming scheduling policy. |
| `--output FILE` | Write rendered bytes to a file. Default is stdout. |
| `--json` | Emit machine-readable output for info, detect, doctor and config. |

Some settings apply only to particular backends. Raw input is read
synchronously, and larger queue depths may wait for additional frames before
rendering. Terminal-driven animation is stopped when the command exits.
Application callbacks, custom frame sources, independent surfaces and
occlusion rectangles require the embedding APIs described in [Embedding](embedding.md).

## Output and exit status

Rendering goes to stdout or `--output`; messages go to stderr. Redirected
automatic rendering uses Halfblock unless a renderer is explicitly selected.
Explicit graphics output may contain terminal escape sequences. File output
is opened for replacement. Use a distinct output path.

Diagnostic JSON contains no terminal control sequences. `config show --json`
reports requested settings. `detect --json` and `doctor --json` include
`valid`, `stdout_tty`, `probed`, `renderer`, cell dimensions, grid dimensions,
`layer_caps` and `detection_status` (the library status number).
`info --json` reports `format`, `width`, `height` and encoded `bytes`.

Exit status is 0 for success, 1 for processing or validation failures, 2 for
invalid arguments or configuration syntax, and 130 when playback is interrupted.
