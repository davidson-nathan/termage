# Kitty graphics detection, placement, and animation

Termage probes still-image support with `a=q`. It validates terminal-paced
animation separately by creating an image with `a=T`, submitting a frame with
`a=f`, checking the reply, and deleting the probe image. The results determine
which transport and animation features Termage enables.

## Image lifetime

- The creating context allocates and owns the terminal image IDs.
- Context teardown walks its live-id registry and emits one
  `ESC _ G a=d,d=i,i=<id>… ESC \` per id (quiet mode `q=2` by default).
- The library never emits `d=a` (delete all), so other contexts' images stay intact.
- Destroying an image handle detaches registry back-links but leaves the
  terminal id live until the owning context cleans up (caller-owned images).

## Inspect terminal replies with probecap

```sh
./build/tools/probecap --probe --kitty-verbose --json
```

The `--kitty-verbose` flag sets `TERMAGE_KITTY_GRAPHICS_VERBOSE=1` for the process
(backend `q=0`) and adds `kitty_verbose` to the JSON and human-readable reports.

## Feature flags and supported hosts

| Feature | kitty | ghostty | wezTerm | notes |
| --- | --- | --- | --- | --- |
| `t=d` RGB/RGBA chunked | yes | yes | yes | default direct path |
| `f=100` PNG-wrapped | yes | yes | yes | non-retained PNGs: `auto` is raw locally and PNG over SSH; force with `TERMAGE_KITTY_GRAPHICS_PAYLOAD` |
| `t=f` local file | yes | varies | varies | local regular PNG path only; never over SSH; **not used for animation** |
| `t=s` shared memory | off | n/a | n/a | capability flag kept off; never emitted |
| `a=p` placement reuse | yes | yes | no (termage) | reuses a transmitted still raster; local only, disabled over SSH, under tmux, and for animation sessions |
| `z` z-index | yes | yes | yes | placement passthrough |
| `U=1` placeholders | yes | yes | partial | default under tmux wrap |
| `q=2` quiet / `q=0` verbose | yes | yes | yes | verbose via env / probecap |
| animation `a=f` / `a=a` | yes | yes | varies | gated by the independent animation probe, not the still-image probe |
| `o=z` zlib | yes | yes | varies | only when compressed + `,o=z` overhead is strictly smaller; level 1 streaming, level 6 preload by default |
| `p=` placement ids | yes | yes | varies | stable per-slot ids for the double-buffer fallback |
| `a=c` composition | yes | yes | varies | capability declared; partial frames use `X=1` overwrite instead |

## Payload selection

For still images that do not use the retained-PNG pass-through, Termage chooses
between raw pixels (`f=24` for opaque images, `f=32` for images with alpha) and
PNG (`f=100`). The choice is resolved once when the context is created:

| Precedence | Setting | Result |
| --- | --- | --- |
| 1 | `TERMAGE_KITTY_GRAPHICS_PAYLOAD=raw` | Always send raw pixels |
| 2 | `TERMAGE_KITTY_GRAPHICS_PAYLOAD=png` | Try PNG, keeping it only when smaller than raw |
| 3 | `TERMAGE_KITTY_GRAPHICS_PAYLOAD=auto` or unset | `auto`: raw locally, PNG when an SSH variable is non-empty |
| 4 | `TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD=0`, used only when `TERMAGE_KITTY_GRAPHICS_PAYLOAD` is unset | Same as `raw` |

`raw`, `png`, and `auto` are case-insensitive. Any other
`TERMAGE_KITTY_GRAPHICS_PAYLOAD` value warns on stderr and resolves to `auto`.
`TERMAGE_KITTY_GRAPHICS_PNG_THRESHOLD` values other than exactly `0` have no
effect. When both variables are set, `TERMAGE_KITTY_GRAPHICS_PAYLOAD` wins.

`auto` treats the session as remote when `SSH_TTY`, `SSH_CONNECTION`, or
`SSH_CLIENT` is non-empty. In PNG mode Termage uses the fast PNG profile (deflate
level 1 with a fixed Sub filter), keeps the PNG only when it is smaller than the
raw payload, and falls back to raw if PNG encoding fails. Retained PNG sources
always use `f=100`; the payload policy does not change that pass-through.

## Redraw reuse (`a=p`)

When the same still image is drawn again at the same target raster dimensions
and pixel format, Termage can emit a placement-only `a=p,i=<id>` command with
zero payload instead of retransmitting the pixels. The command carries the
applicable placement keys (`c`, `r`, `x`, `y`, `z`, `C=1` on embedded surfaces)
and `q=<quiet>`; it never carries `f=`, `s=`, `v=`, `t=`, or `m=`.

Reuse requires all of the following:

- The host is Kitty or Ghostty (Konsole and unknown hosts retransmit).
- The context is not wrapped by tmux.
- The draw is not an animation or session submission.
- The session is local: no `SSH_TTY`, `SSH_CONNECTION`, or `SSH_CLIENT` value is
  non-empty.
- Basic Kitty graphics support is available.
- The source is not the retained-PNG file path.
- The image is a single-frame still whose registered id was transmitted with
  the same width, height, and format (`24` or `32`).

Placement-only changes such as a new z-index or pixel offset still reuse the
raster and update those keys. A different raster size or format, a cleared
screen or region, an image destroy, or a new context invalidates the stamp and
causes a full retransmission. Konsole, unknown hosts, tmux wrappers, SSH
sessions, and animation sessions always retransmit.

## Text overlays

Kitty's `z` placement index controls image stacking relative to terminal text
and cell backgrounds. Termage maps semantic layers onto Kitty's three bands:

| Termage layer plane | Kitty `z` range | Result |
| --- | --- | --- |
| `TERMAGE_LAYER_ABOVE_TEXT` | `>= 0` | In front of text and backgrounds (default) |
| `TERMAGE_LAYER_BEHIND_TEXT` | `[-2^30, -1]` | Behind text glyphs, above colored backgrounds |
| `TERMAGE_LAYER_BEHIND_BACKGROUND` | `< -2^30` | Behind text and colored backgrounds |

`termage_layer.order` breaks ties within a plane. After `termage_draw` and
`termage_flush`, write text through the application's normal terminal output at
the desired cursor position. In Go, set `Placement.Layer` with
`termage.BehindBackground(0)` (or `BehindText`).

A `BehindBackground` image still sits behind cells that keep the terminal's
default background. Opaque UI panels must paint an explicit background color to
fully cover the image. Terminals that do not distinguish the `-2^30` boundary
may treat every `z < 0` value as `BehindText`; query
`termage_context_get_layer_caps` before relying on background coverage.

TUI frameworks such as Bubble Tea manage their own screen updates. Coordinate
image output with that render cycle instead of writing to the terminal
independently, or a redraw may cover the image. This layering behavior is
Kitty-specific; other protocols do not provide the same z-index guarantee, and
cell renderers use `termage_surface_set_occlusions` instead.

## Animation capabilities and fallbacks

When the separate animation probe succeeds, Termage can preload finite
animations for terminal-paced playback and edit the root frame for live
playback. With basic graphics support, Termage keeps playback host-paced. Finite
sessions can use double buffering with two image IDs. Live sessions can replace
the complete root image. If a finite GIF or WebP animation is too large for one
bounded preload packet, Termage automatically switches to host-paced root edits
(`a=T` then `a=f,r=1`) instead of failing the play call.

## Animation encoding and compression

Each submitted animation frame is encoded at most once per candidate rectangle.
When the partial-frame heuristic compares the full canvas with a candidate
rectangle, both encoded results are kept separately and the selected one is
transmitted without scanning, packing, or compressing again. When the heuristic
is skipped, the frame is encoded once. Measured payloads are not cached across
frames.

Kitty animation uses zlib (`o=z`) only when the terminal advertises it and the
compressed payload plus the `,o=z` overhead is strictly smaller than the raw
payload. The default deflate level is `1` for streaming playback, including the
streaming double-buffer fallback, and `6` for finite preload (non-streaming
playback). Set `TERMAGE_KITTY_ANIM_ZLIB_LEVEL` to `1` through `9` to override
either default; an out-of-range or non-numeric value warns on stderr and uses
the mode default. The value is read when the animation session is prepared.

See [animation in the C API reference](../api.md#animation) for playback and
cleanup requirements.
