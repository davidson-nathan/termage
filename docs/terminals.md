# Terminal compatibility and protocol detection

Use the [feature matrix](#feature-matrix) to review protocol support and known
limitations. For QTerminal, Alacritty, or other setups without a usable graphics
protocol, see [text-cell rendering](renderers.md#display-images-without-a-graphics-protocol).

Termage checks for GNU Screen through `STY` before probing for Kitty graphics
and SIXEL. If probes are unavailable or inconclusive, it checks the terminal
environment. An unresolved terminal uses BlockFit. Select Dot-cell explicitly
with `TERMAGE_PROTOCOL=dot-cell`. Use `TERMAGE_PROTOCOL=auto` for detection or a
named [renderer selector](renderers.md#available-renderers) to force one.
Applications can also set `termage_config.protocol_override`. To try a renderer
and fall back automatically when evidence rules it out, use
`termage_set_protocol_preferred` before detection. With host-driven probing,
wait for the relevant replies before calling `termage_probe_end`. Ending early
can reject a Kitty preference. See [selection rules](renderers.md#automatic-selection-and-overrides).

## Feature matrix

Version bands are compatibility guidance, not verified minimum versions.
Individual features depend on the terminal build, configuration, font, and
multiplexer. Use the probe and a visual smoke test on the target terminal before
relying on a feature. The matrix describes terminal capabilities and does not
guarantee that automatic detection selects a particular renderer.

| Terminal | Version band | Kitty graphics | iTerm2 (OSC 1337) | SIXEL | BlockFit | Dot-cell | halfblock | animation notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Kitty | 0.28+ | yes | — | — | yes | yes | yes | Native Kitty graphics protocol animation (`a=f` / `a=a`) |
| Ghostty | 1.0+ | yes | — | — | yes | yes | yes | Kitty graphics protocol compatible |
| Alacritty | any | — | — | — | yes | yes | yes | Env match (`ALACRITTY_WINDOW_ID` / `TERM=alacritty*`) selects halfblock; only a cell-metrics query is sent on a tty |
| WezTerm | 202402+ | yes | yes | yes | yes | yes | yes | Prefers Kitty graphics protocol when advertised |
| foot | 1.14+ | — | — | yes | yes | yes | yes | Sixel primary |
| xterm | 369+ | — | — | yes\* | yes | yes | yes | `*vt340` / sixel enabled in termcap; verify `DECSDM` |
| iTerm2 | 3.5+ | — | yes | — | yes | yes | yes | Original PNG/JPEG/single-frame GIF/WebP bytes; unmodified GIF/WebP animations use original-byte passthrough; otherwise generated PNG fallback |
| mintty | 3.6+ | — | yes | yes | yes | yes | yes | Windows terminal under POSIX builds is out of scope; mintty on Cygwin/MSYS is best-effort |
| Konsole | 22.12+ | yes | yes | yes | yes | yes | yes | Detected as supporting the Kitty graphics protocol (env: `TERM_PROGRAM=konsole` / `KONSOLE_VERSION`); SIXEL support varies by build flags |
| tmux (outer) | 3.2+ | passthrough | passthrough | passthrough | yes | yes | yes | Requires `allow-passthrough on` (or equivalent) for graphics APCs/OSC |
| VS Code integrated terminal | stable | — | yes | — | yes | yes | yes | Falls back to BlockFit if no candidate resolves. For OSC 1337, select iTerm2 and enable `terminal.integrated.enableImages`. |
| Linux console (tty1) | — | — | — | — | yes | yes | yes | Unicode glyph rendering depends on the console font |

`—` indicates no known support in this matrix. “partial” means sequences may be stripped or ignored depending on settings.
Support also depends on the terminal build and configuration.

### Kitty graphics feature bits (per host)

| Host | `t=d` | `f=100` | `t=f` | `t=s` | `z` | `U=1` | `a=p` reuse | Notes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| kitty 0.28+ | yes | yes | yes (local) | off in termage | yes | yes | yes | Reference implementation |
| Ghostty 1.0+ | yes | yes | varies | — | yes | yes | yes | Treat as Kitty-compatible |
| WezTerm 202402+ | yes | yes | varies | — | yes | partial | no | Rank prefers Kitty when advertised |
| Konsole 22.12+ | yes | yes | no (termage) | — | partial | partial | no | Env-detected; termage forces `t=d` |

Termage keeps the `t=s` shared-memory transport disabled. Kitty and Ghostty
reuse an already-transmitted still raster with an `a=p` placement-only command
when the image is redrawn at the same raster dimensions and format; Konsole,
unknown hosts, tmux wrappers, and animation sessions retransmit instead. See
[Redraw reuse](protocols/kitty-graphics.md#redraw-reuse-ap) for the full gating
rules.

SIXEL palette dithering is an application setting (`sixel_dither` or the
viewer's `--dither`), not a terminal capability. See
[SIXEL palette and dithering](renderers.md#sixel-palette-and-dithering).

## Terminal settings

| Terminal | Setting |
| --- | --- |
| tmux | `set -g allow-passthrough on` (tmux 3.3+) or `terminal-features` / `terminal-overrides` for sixel; nest detection is automatic in termage |
| xterm | Configure with sixel support; `XTerm*decTerminalID: vt340` (or similar) |
| Kitty | Kitty graphics protocol enabled by default; no extra config for stills |
| iTerm2 | Images enabled (default) |
| VS Code | Set `terminal.integrated.enableImages: true` (workbench setting) for OSC 1337 inline images |

## Known rendering differences

| Terminal | Quirk |
| --- | --- |
| tmux | Without passthrough, Kitty graphics protocol, iTerm2, and SIXEL draws are swallowed; halfblock still works as text |
| WezTerm | May advertise multiple protocols; termage rank picks Kitty graphics protocol first |
| foot | Cell metrics via the CSI 16 t probe (all tiers); probe timeout if no cell-size response |
| iTerm2 | Exact stretched boxes use width and height in cell units; placements without a target size use auto sizing |
| Konsole | Sixel palette depth and private-mode handling differ; dither off by default (`sixel_dither=0`) |
| mintty | OSC 1337 is available on many builds; sixel also present on many builds |

## Transport selection

- iTerm2 receives original encoded PNG, JPEG, single-frame GIF, and
  single-frame WebP bytes when the image came from an encoded loader. It passes
  an unmodified GIF or WebP animation through once as an original-byte payload.
  Multi-frame containers loaded through the still API, pixel-created images,
  QOI, SVG, resized or offset placements, oversized payloads, loop-count
  overrides, and post-load frame mutations are scaled/composited and encoded as
  PNG.
- For non-retained-PNG stills, Kitty sends raw pixels (`f=24`/`f=32`) by
  default on local sessions. With
  `TERMAGE_KITTY_GRAPHICS_PAYLOAD=auto` (the default), a session where
  `SSH_TTY`, `SSH_CONNECTION`, or `SSH_CLIENT` is non-empty wraps the pixels as
  PNG (`f=100`). `raw` and `png` force one form;
  `TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD=0` maps to `raw` when the newer variable
  is unset. The values are resolved when the context is created. See
  [Kitty payload selection](protocols/kitty-graphics.md#payload-selection).
- Kitty uses `t=f,f=100` only on Kitty or Ghostty hosts, for a retained PNG path
  that is revalidated as a readable regular local file at draw time. The path is
  never used on Konsole, unknown terminals, or when `SSH_TTY`, `SSH_CONNECTION`,
  or `SSH_CLIENT` is non-empty. Konsole markers (`KONSOLE_VERSION` /
  `TERM_PROGRAM=konsole`) take precedence over Kitty or Ghostty markers. SSH,
  missing or changed files, unsafe paths, and file validation failures use
  direct `t=d,f=100` with the retained PNG bytes.
- On a second still draw at the same raster size and format, Kitty and Ghostty
  may receive an `a=p` placement-only command with no payload. Reuse is
  disabled under tmux, on Konsole or unknown hosts, during animation sessions,
  and when any SSH variable is non-empty.
- Kitty image IDs belong to the creating termage context. Context teardown emits
  one `d=i,i=<id>` command per ID it registered; it does not use the
  protocol-wide `d=a` delete-all command. Images remain caller-owned and may be
  destroyed independently of the context.

## Detection notes

- Env scan reads `TERM`, `TERM_PROGRAM`, `KITTY_WINDOW_ID`, `WEZTERM_*`, `TMUX`,
  etc.
- Active capability probes issue primary DA / XTVERSION-style queries and Kitty
  graphics protocol / SIXEL feature queries within `probe_timeout_ms`. Tier A
  environment matches request cell metrics, grid dimensions, and window
  dimensions (CSI 16 t, CSI 18 t, and CSI 14 t).
- Cached per `termage_context`; call `termage_detect` again after `SIGWINCH` if
  cell metrics matter.
- Env fast path: a single conclusive env signal (iTerm2, foot → sixel, alacritty
  → halfblock) skips protocol capability probes but still requests cell, grid,
  and window geometry; Kitty graphics-only envs run a short verification probe
  that also requests grid and window geometry (env can lie through SSH
  `SendEnv`); `TERMAGE_PROTOCOL` keeps the selected renderer but still queries
  cell size; `TERMAGE_CELL` supplies an explicit size and skips that query. If
  the query is unanswered, pixel dimensions from `TIOCGWINSZ` are used when
  available, followed by the 8×16 fallback.
- Detected-as mapping: xterm → SIXEL (probe-verified; env alone is
  inconclusive), Konsole → Kitty graphics protocol, Alacritty → halfblock. Set
  `TERMAGE_PROTOCOL=iterm2` or `protocol_override` to select iTerm2 explicitly
  in VS Code.

For a live probe, build the `probecap` utility and use
`./build/tools/probecap --probe --json` (add `--dither` to report the opt-in
SIXEL setting; add `--kitty-verbose` to set `TERMAGE_KITTY_GRAPHICS_VERBOSE=1`
and report `kitty_verbose`). Its JSON preserves the historical fields and adds
`window_ok`, `xtgettcap_ok`, `cursor_ok`, `kitty_graphics_error`,
`kitty_verbose`, `jpeg_backend`, and `webp_backend`; without `--probe` it
reports environment/default resolution only. The codec fields are the actual
linked implementations (`vendor` or `system`), not an environment guess.

The C viewer accepts the same rendering switch: `showpng --dither image.png`. It
only affects SIXEL palette remapping; the default is off and other protocols
ignore it. See [protocols/sixel.md](protocols/sixel.md) for SIXEL placement and
scroll behavior.

## Windows Terminal and Classic Console Host

Native Windows support targets SIXEL and the three text renderers in Windows
Terminal. Classic Console Host targets Halfblock, BlockFit and Dot-cell when VT
output and the selected font support them. Kitty and iTerm2 return
`TERMAGE_STATUS_UNSUPPORTED` on native Windows. SIXEL in Classic Console Host
is unsupported. Force `TERMAGE_PROTOCOL=blockfit` for text output when needed.

A local console with a nonempty `WT_SESSION` is a SIXEL candidate. The variable
can be inherited, so it cannot identify the visible emulator. SSH and multiplexer
environment hints suppress this candidate. Redirected output and callbacks do
not establish terminal identity. Explicit protocol overrides request the encoder
and do not verify display support.

Windows reads the visible console viewport for the grid. Cell pixels use
host-fed responses or explicit overrides when available and otherwise use the
8×16 fallback. Console output requires VT processing. If activation fails,
detection returns UNSUPPORTED. The library does not read console input to
discover capabilities. Font coverage and color depth affect text fidelity.

### Windows cell output

Halfblock, BlockFit and Dot-cell can use the native console screen buffer API.
Set `TERMAGE_WINDOWS_OUTPUT` to select the output method.

| Value | Behavior |
| --- | --- |
| `auto` (default) | Uses native cell output on Windows console handles. |
| `native` | Uses `WriteConsoleOutputW` for cell renderers on a console handle. |
| `vt` | Uses the existing VT encoder and writer. |

For example, in CMD:

```bat
set TERMAGE_PROTOCOL=blockfit
set TERMAGE_WINDOWS_OUTPUT=native
showpng image.png
```

Native output maps colors to the console's current 16-entry palette. It preserves
the palette and requires suitable glyph coverage. SIXEL continues to use VT
output. The setting has no effect on redirected descriptors or callbacks, which
retain their encoded byte streams. Unknown values use VT output. Clear the
setting with `set TERMAGE_WINDOWS_OUTPUT=` to restore the default.

Native output uses the console’s 16-color palette. Select `vt` for truecolor
output on terminals that support it.

For reliable output, choose a font with the required block and Braille glyphs.
If automatic selection produces a renderer your terminal cannot display, set
`TERMAGE_PROTOCOL=blockfit` or select another supported text renderer.
