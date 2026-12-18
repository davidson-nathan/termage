# Kitty graphics detection, placement, and animation

Termage probes still-image support with `a=q`. It validates terminal-paced
animation separately by creating an image with `a=T`, submitting a frame with
`a=f`, checking the reply, and deleting the probe image. The results determine
which transport and animation features Termage enables.

## Image lifetime

- Image ids are allocated from the **creating context** only.
- Context teardown walks its live-id registry and emits one
  `ESC _ G a=d,d=i,i=<id>… ESC \` per id (quiet mode `q=2` by default).
- The library **does not** emit `d=a` (delete all) so a second concurrent
  context's images stay intact.
- Destroying an image handle detaches registry back-links but leaves the
  terminal id live until the owning context cleans up (caller-owned images).

## Inspect terminal replies with probecap

```sh
./build/tools/probecap --probe --kitty-verbose --json
```

Sets `TERMAGE_KITTY_GRAPHICS_VERBOSE=1` for the process (backend `q=0`) and adds
`kitty_verbose` to the JSON/human report.

## Feature flags and supported hosts

| Feature | kitty | ghostty | wezTerm | notes |
| --- | --- | --- | --- | --- |
| `t=d` RGB/RGBA chunked | yes | yes | yes | default direct path |
| `f=100` PNG-wrapped | yes | yes | yes | when smaller than raw |
| `t=f` local file | yes | varies | varies | local regular PNG path only; never over SSH; **not used for animation** |
| `t=s` shared memory | off | n/a | n/a | capability flag kept off; never emitted |
| `z` z-index | yes | yes | yes | placement passthrough |
| `U=1` placeholders | yes | yes | partial | default under tmux wrap |
| `q=2` quiet / `q=0` verbose | yes | yes | yes | verbose via env / probecap |
| animation `a=f` / `a=a` | yes | yes | varies | gated by the independent animation probe, not the still-image probe |
| `o=z` zlib | yes | yes | varies | only when compressed + `,o=z` overhead is strictly smaller |
| `p=` placement ids | yes | yes | varies | stable per-slot ids for the double-buffer fallback |
| `a=c` composition | yes | yes | varies | capability declared; partial frames use `X=1` overwrite instead |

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

See [animation in the C API reference](../api.md#animation) for playback and
cleanup requirements.
