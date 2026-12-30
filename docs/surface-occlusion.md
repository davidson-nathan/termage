# Managed surfaces and foreground UI

Surfaces use absolute, zero-based terminal cells. Serialize all calls sharing
a context. The host owns the terminal writer and its text grid.

## Renderer support

| Renderer | Foreground strategy | Cleanup |
| --- | --- | --- |
| Halfblock, Blockfit, Dot Cell | `CellOcclusion` skips protected cells. Mask changes invalidate the previous-cell cache so the next frame repaints exposed cells. | Managed cleanup leaves text restoration to the host. |
| Kitty | Use `BehindBackground(0)` and opaque UI cell backgrounds on a terminal supporting native layering. Background-plane occlusions are a no-op. | Owned image IDs are deleted on clear/close. Changing layer recreates the placement on the next frame. |
| Sixel | Opt into `RasterClip` with verified uniform cell pixel dimensions. The renderer scales and quantizes the frame once, then emits positioned visible tiles. | Managed cleanup reports damage; old raster may remain until the host restores it. |
| iTerm2 | Default remains unsupported for occlusion. `ExperimentalITerm2` enables positioned PNG tiles only with explicit raster clipping. | Inline images have no portable selective deletion. Tile replacement and memory behavior require real-terminal validation. |

Kitty background layering is not advertised through tmux, and the background
occlusion no-op is rejected there. Raster clipping is also rejected through
tmux. Terminal support varies even with direct output.

The context's `RasterOcclusion` bit describes availability of the Sixel
clipping implementation. It does not establish terminal geometry or safe
erasure. Query `Surface.Capabilities()` to confirm the options enabled on
the actual surface. The existing `SupportsForegroundUI()` helper remains
conservative and does not enable raster clipping automatically.

## Go usage

```go
opts := termage.SurfaceOptions{
    Origin: termage.Origin{Col: videoCol, Row: videoRow, PreserveCursor: true},
    Placement: termage.Placement{
        Cols: videoCols, Rows: videoRows, PreserveAspect: true,
    },
}
policy := termage.SurfacePolicy{HostManaged: true}
if protocol == termage.ProtocolSixel && verifiedUniformGeometry {
    policy.RasterClip = true
    policy.CellWidthPx, policy.CellHeightPx = cellWidthPx, cellHeightPx
}
surface, err := ctx.NewSurfaceWithPolicy(opts, policy)
if err != nil {
    return err
}
defer surface.Close()
```

The host must establish uniform cell dimensions for its actual terminal and
transport. The fallback 8×16 metrics are not verification. Clipping assumes
one cell spans exactly the supplied pixel dimensions, with images anchored at
cell boundaries. Fractional or unknown geometry, unsupported transports,
pixel placement offsets, and terminals that paint past partial Sixel bands
require a fallback. The raster planner bounds tile fragmentation and fails
before emitting a packet if its limit is exceeded.

For Kitty, set `opts.Layer = termage.BehindBackground(0)` before creating the
surface. Check `BehindBackground` on the resolved context. For text renderers
use `SetOcclusions` with absolute menu rectangles.

## Menu transitions

The host must serialize menu transitions with its physical terminal writer.
Termage's synchronous presentation and mask setter do not cancel bytes already
accepted by an external queue.

For asynchronously prepared frames, capture `surface.Generation()` and use
`PresentAtGeneration` when submitting. A changed generation returns
`ErrStale` without writing. Serialize these calls with configuration changes.
Clear, geometry changes and internal resets (including frame-size changes)
also advance the generation. Refresh the token after a reset. A generation
check cannot cancel a packet already accepted by the host's writer.

1. Stop admitting frames for the old menu layout and drain accepted packets.
2. Call `surface.SetOcclusions(menuRects...)` for text or opted-in raster
   surfaces. This call performs no terminal writes.
3. Read `surface.Damage()`. Restore host content in that conservative bounding
   rectangle using the host's terminal-specific restoration procedure.
   Previously drawn raster may require terminal-specific clearing before
   redrawing text. If restoration cannot be verified, hide the video or use a
   cell renderer.
4. Call `surface.AckDamage()` after restoration, then draw the menu and resume
   frame admission. Discard frames encoded for an older layout.
5. On menu movement repeat the transition. On close, call
   `surface.ClearOcclusions()` and present the current frame immediately,
   including when playback is paused.

Kitty background-plane placements can remain beneath opaque menus without
mask updates. Its native stacking still requires the correct layer and a
compatible terminal. Never assume a successful write means the terminal has
finished displaying it.

For example, the host can run the following transition while holding its
terminal-output lock, after draining any previously accepted packets. The
callbacks must restore the terminal using the host's own compositor.

```go
func showMenus(s *termage.Surface, masks []termage.Rect,
    restore func(termage.Rect) error, drawMenus func() error) error {
    if err := s.SetOcclusions(masks...); err != nil {
        return err
    }
    damage, err := s.Damage()
    if err != nil {
        return err
    }
    if damage.Cols != 0 && damage.Rows != 0 {
        if err := restore(damage); err != nil {
            return err
        }
        if err := s.AckDamage(); err != nil {
            return err
        }
    }
    return drawMenus()
}
```

Capture the generation before preparing a frame. Acquire the same output
lock before calling `PresentAtGeneration` and discard `ErrStale`. Closing
a menu uses the same transition with an empty mask and immediately presents
the current frame, even if playback is paused. On any restoration error,
keep frame admission stopped until the host can recover or switch renderers.

## Lifecycle and resize

The default `NewSurface` retains legacy cleanup. With `HostManaged`, clear,
reconfigure, frame-size changes and close avoid destructive text/raster
erasure. Kitty still deletes its own image IDs. Text and raster residue can
remain. Call `Clear`, retrieve `Damage`, restore the host's content and then
close the surface if the host needs the final damage report.

After a resize, drain output, call `SetCellSize` with the new verified
dimensions and restore the reported old footprint. Reconfigure the surface
with the new origin and placement as needed. Check errors before resuming.
This method refreshes the surface's cell metrics; it does not discover
terminal geometry or update the parent context.

Damage is conservative and accumulates until acknowledged. It describes
possible host repaint requirements, including newly protected cells and old
surface bounds. It does not remove retained pixels. A failed output callback
may have partially written a packet. Restore the reported bounds and restart
presentation only after the writer has recovered.

## C API

Use `termage_surface_create_ex` with `TERMAGE_SURFACE_OPTIONS_INIT`.
`TERMAGE_SURFACE_RASTER_CLIP` requires `TERMAGE_SURFACE_HOST_MANAGED` and
nonzero verified cell dimensions. Add `TERMAGE_SURFACE_EXPERIMENTAL_ITERM2`
only for the iTerm2 experiment. Use `termage_surface_get_caps`,
`termage_surface_get_damage`, `termage_surface_ack_damage` and
`termage_surface_set_cell_size` for the corresponding operations.

Test Sixel partial bands, cursor positioning, erasure and scrolling in each
target terminal. The iTerm2 experiment requires verification of pixel size
interpretation, repeated image replacement and memory growth. Byte-level
tests cannot establish these display guarantees.
