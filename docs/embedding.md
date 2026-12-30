# Embed Termage in a terminal application

For foreground menus and host-managed cleanup, see
[Managed surfaces and foreground UI](surface-occlusion.md).

For complete playback examples, see [Play video and animations](playback.md).

Start with [drawing a still image](#draw-a-still-image). Your application owns
terminal I/O, the event loop, and terminal state. Use
[blocking detection](#quick-path-blocking-detect) in a simple program. Use the
[probe-feed API](#probe-feed-pattern-host-event-loop) if your event loop already
reads terminal input. For frame scheduling, see the
[animation host loop](#animation-host-loop).

## Integration checklist

1. Choose [inline drawing](#draw-a-still-image) or a
   [surface](#embedded-images-video-and-animations) for a reserved rectangle.
2. Select a detection path and preserve input received during probing.
3. Serialize terminal writes and restore host-managed terminal state on exit.
4. Follow the [cleanup checklist](#restore-on-exit-checklist).

## Embedded images, video and animations

Use a **surface** when your application reserves a rectangular area of the
terminal. Termage uses a separate encoder and image IDs for each surface.
Each output packet repositions itself if other UI writes moved the cursor. Keep
the host text renderer out of the reserved cells and serialize calls that share
a context or output sink.

Choose the playback interface by who owns the clock.

| Use case | C | C++ | Rust | Go |
| --- | --- | --- | --- | --- |
| Album art or preview | `termage_surface_draw` | `Surface::Draw` | `Surface::draw` | `surface.Draw(img)` |
| Frames paced by an audio or video player | `termage_surface_present` | `Surface::Present` | `Surface::present` | `Surface.Present` |
| Decoded finite animation with a surface helper | — | Pace `Surface::Present` yourself | Pace `Surface::present` yourself | `surface.Play` |
| Existing event-loop animation | Set origin, then use `termage_animation_play` | `SetOrigin`, then `Animation::Play` | `set_origin`, then `Animation::play` | `SetOrigin`, then `Animation.Play` |

The higher-level bindings expose the same choices:

| Use case | Python | JavaScript and TypeScript |
| --- | --- | --- |
| Album art or preview | `surface.draw(img)` | `surface.draw(image)` |
| Frames paced by an audio or video player | `surface.present_rgba(...)` | `surface.present(...)` |
| Decoded finite animation with a surface helper | Pace `present_rgba` yourself | Pace `present` yourself |
| Existing event-loop animation | `set_origin`, then `Animation.play` | `setOrigin`, then `Animation.play` |

### C example

This helper creates a surface on a detected or protocol-pinned context.
Keep the surface between calls to your decoder.

```c
#include <termage.h>

termage_status open_video(termage_context *ctx, termage_surface **out)
{
    termage_origin origin = {.col = 4, .row = 2, .preserve_cursor = 1};
    termage_placement box = {.cols = 60, .rows = 16, .preserve_aspect = 1,
                             .layer = {TERMAGE_LAYER_BEHIND_BACKGROUND, 0}};
    return termage_surface_create(ctx, &origin, &box, out);
}

termage_status display_frame(termage_surface *video, const uint8_t *rgba,
                             uint32_t width, uint32_t height, ptrdiff_t stride)
{
    termage_frame_view frame = TERMAGE_FRAME_VIEW_INIT;
    frame.planes[0] = rgba;
    frame.plane_count = 1;
    frame.strides[0] = stride;
    frame.width = width;
    frame.height = height;
    frame.format = TERMAGE_PIXFMT_RGBA32;
    return termage_surface_present(video, &frame);
}
```

Provide valid storage for every row. Termage borrows the pixels only until
the call returns. It also accepts RGB24 and BGRA32. The caller controls when
to submit each frame. No push, tick or separate flush is required. Each
submission is synchronous and can block on terminal output.

Call `termage_surface_configure` to move or resize. It clears the old
rectangle and applies the new options to the next frame. Changing the input
dimensions also restarts the prepared renderer. Use
`termage_surface_clear` to hide the surface and `termage_surface_destroy`
to release it before destroying its parent. Check return values, including
cleanup errors. The surface inherits the parent's geometry, protocol,
background, color depth, dither and glyph settings at creation. Recreate it
after changing the parent terminal or its measured cell geometry.

### Placement and compositor rules

- Origins are zero-based cells. Surface width and height must be positive.
  Choose a rectangle that fits the current terminal, including any Kitty
  pixel offsets. The library cannot determine the host's scroll margins.
  Use distinct, non-overlapping rectangles. The older low-level
  `termage_clear_region` takes one-based terminal coordinates.
- Set `preserve_cursor` to save and restore the cursor inside each packet.
  Leave it off if the host already saves the cursor. DEC save slots are
  shared. Enable `synchronized_output` only on supported terminals when the
  host does not already bracket its writes with mode 2026.
- Embedded Sixel output avoids scroll compensation and rounds larger
  rasters down to full six-pixel bands. Allow at least six pixels of height.
  Sixel and iTerm2 replacement, scrolling at the bottom margin and erasure
  depend on the emulator. Test the target terminal at its smallest layout.
- For Blockfit, Halfblock and Dot Cell, `termage_surface_set_occlusions` skips
  absolute menu and toast rectangles on future draws and clears. Paint those
  regions in the host. Clear the set and submit another frame when they close.
  Graphics protocols return `TERMAGE_STATUS_UNSUPPORTED` for non-empty sets,
  except Kitty, which accepts them as a no-op when the surface sits in
  `TERMAGE_LAYER_BEHIND_BACKGROUND`. Use
  `termage_context_get_layer_caps` to choose an overlay strategy instead of
  branching on protocol names.
- `termage_surface_get_stats` counts successful submissions, output bytes,
  writer time in nanoseconds and writer calls up to the stats call. Destroy
  may write additional cleanup output after the last stats query. These
  counters cannot tell when the emulator displayed a frame.
- For the existing draw and play/tick APIs, flush pending output before
  changing the origin. Stop the active animation first. Pass NULL to
  `termage_set_origin` to restore the default cursor-relative behavior.

See the [Go surface example](../bindings/go/README.md#embedded-surfaces)
for automatic animation timing and cancellation.

### C++ surface

`Context::CreateSurface` returns a move-only `Surface`. Keep it with the UI
component that owns the reserved rectangle and call `Present` whenever that
component has a frame ready. A `termage_frame_view` follows the same layout and
pixel-format rules as the C example:

```cpp
termage::SurfaceOptions options;
options.origin.col = 4;
options.origin.row = 2;
options.origin.preserveCursor = true;
options.placement.Cols(60).Rows(16);

auto created = context.CreateSurface(options);
if (!created.Ok())
    return created.GetStatus();
termage::Surface video = std::move(created).Value();

termage_frame_view frame = TERMAGE_FRAME_VIEW_INIT;
frame.planes[0] = rgba;
frame.strides[0] = stride;
frame.width = width;
frame.height = height;
frame.plane_count = 1;
frame.format = TERMAGE_PIXFMT_RGBA32;
return video.Present(frame);
```

The wrapper closes its tracked surfaces before destroying or releasing the
parent `Context`. Explicitly call `Surface::Close` when the rectangle is no
longer needed. `Surface::GetStats` reports successful submissions and writer
activity.

### Rust surface

The safe wrapper borrows the parent context for the surface lifetime. It
accepts packed RGB24, RGBA32 or BGRA32 data, and borrows the pixel slice only
for the synchronous call:

<!-- snippet: embedding-rust-surface -->
```rust
use termage::{Config, Context, Origin, Placement, Protocol, SurfaceOptions};

fn show_frames(frames: &[&[u8]], width: u32, height: u32, stride: u32)
    -> termage::Result<()>
{
    let ctx = Context::new(
        Config::new().write_fd(1).protocol_override(Protocol::Halfblock)
    )?;
    let mut video = ctx.new_surface(SurfaceOptions {
        origin: Origin { col: 4, row: 2, preserve_cursor: true,
                         synchronized_output: false },
        placement: Placement::builder().cols(60).rows(16).build(),
    })?;
    for rgba in frames {
        video.present_rgba(rgba, width, height, stride)?;
    }
    Ok(())
}
```

Use `Surface::draw` for a decoded `Image`, `Surface::configure` to move or
resize the rectangle, and `Surface::set_occlusions` to keep cell-rendered
popups visible. Rust also allows a borrowed `Animation` and `Surface` to
coexist; schedule frames on the host clock and submit their pixels with
`present`.

### Python surface

```python
import termage

with termage.Context(termage.Config(write_fd=1)) as context:
    context.detect(0)
    surface = context.surface(
        origin=(4, 2, 1, 0),
        placement=termage.Placement(cols=60, rows=16),
    )
    try:
        surface.present_rgba(rgba, width, height, stride)
    finally:
        surface.close()
```

The origin tuple is `(col, row, preserve_cursor, synchronized_output)`.
`Surface.present_rgba` submits RGBA32 pixels. The surface also exposes `draw`,
`configure`, `set_layer`, `set_occlusions`, `clear`, and a `stats` property.
Keep it open across frames and close it before its context. Contexts are not
thread-safe, so serialize calls or use one context per thread.

### JavaScript and TypeScript surface

```js
import { Context } from '@nathansan/termage';

const context = new Context({ writeFd: 1 });
try {
  await context.detect(0);
  const surface = context.createSurface({
    col: 4, row: 2, preserveCursor: true,
    cols: 60, rows: 16,
  });
  try {
    surface.present(rgba, width, height, stride, 2);
  } finally {
    surface.close();
  }
} finally {
  context.close();
}
```

`createSurface` takes a flat `SurfaceOptions` object that combines the `Origin`
fields (`col`, `row`, `preserveCursor`, `synchronizedOutput`) with the
`PlacementOptions` fields (`cols`, `rows`, `offsetXPx`, `offsetYPx`,
`preserveAspect`, `hAlign`, `vAlign`). `Surface.present` takes a `Buffer` or
`Uint8Array`, width, height, stride, and an optional pixel format (`2` is
RGBA32). The wrapper also provides `draw`, `configure`, `setOcclusions`,
`setLayer`, `clear`, and `getStats`. Detection is the only asynchronous context
call: `detect()` runs on the libuv worker pool and rejects concurrent calls on
the same context with `Context is busy`. Use a file-descriptor sink for
detection because JavaScript write callbacks cannot run on the worker thread.

## Draw a still image

The [`showpng` sample](../samples/c/showpng.c) demonstrates the steps for
loading and displaying a still image. From the repository root:

```sh
make lib c-sample-build
./build/showpng_c samples/data/chicky_512.png 40
```

The width is in terminal columns. Omit the optional row argument to let Termage
compute the height. In a terminal without a graphics protocol, use a
[text-cell renderer](renderers.md#display-images-without-a-graphics-protocol).

1. Create a context with stdout as the output sink and detect the terminal. The
   sample forces Halfblock if the resolved protocol is `NONE`, or if
   `TERMAGE_PROTOCOL` is unset and detection fails or stdout is redirected.
1. Load the file with `termage_image_load_file`. The sample's `--format` option
   pins the decoder. For QOI, it validates the `qoif` signature and uses the
   automatic loader. See [Image formats and limits](image-formats.md).
1. Set the placement, call `termage_draw`, then call `termage_flush` to write
   the buffered image output. The sample sends diagnostics to stderr.
1. Destroy the image when finished. An embedded application should also destroy
   its context during cleanup. The one-shot sample lets the process reclaim its
   context on success so the Kitty image remains visible after exit. Context
   teardown would delete the Kitty image IDs it registered.

The [API reference](api.md) documents ownership, drawing, and flushing.

## Host responsibilities

1. **You own I/O.** Supply one output sink, `write_fd` or `write_fn`. When using
   `write_fn`, set `write_fd` to a negative value. Call `termage_flush` when you
   need bytes on the wire.
1. **One context per thread.** Contexts are not thread-safe.
1. **Detect once, re-probe on resize.** Cache stays on the context; `SIGWINCH` →
   update metrics (re-run detect or probe).
1. **Restore the terminal.** If you enter raw mode yourself, restore on every
   exit path. `termage_detect` saves/restores termios around its own probe; the
   feed API does not change termios.
1. **Own handles explicitly.** C contexts do not own images, animations or
   surfaces. An image may be destroyed before or after its context; animations
   and surfaces must be destroyed before it. The C++ wrapper closes tracked
   surfaces and animations before its context, and Rust ties child handles to
   the context lifetime. Kitty context teardown deletes only IDs registered by
   that context.

## Choose a detection path

- Call `termage_detect` once, right after `termage_context_create`. The resolved
  protocol and cell metrics are stored on the context and reused by every draw;
  read them back with `termage_context_get_protocol`.
- The library reads the `TERMAGE_PROTOCOL` env var
  (`kitty|iterm2|sixel|halfblock|blockfit|dotcell|auto`) during detection. Here
  `kitty` is the short selector for the Kitty graphics protocol. A named
  protocol skips capability selection and is forced; `auto` runs normal
  detection. It is the only value that delegates to detection.
- Active probing is gated on the `tty_fd` argument (not on whether stdout is a
  tty). A non-tty `tty_fd` skips probes only; the env scan still runs and can
  resolve the Kitty graphics protocol, iTerm2, or SIXEL from the environment
  into a pipe. Hosts that want deterministic piped output typically force
  halfblock themselves when stdout is not a tty (see `samples/*/showpng`).
- If nothing conclusive is found, resolution falls back to BlockFit. Dot-cell is
  available as an explicit selection, but is not an automatic fallback. GNU
  Screen sessions identified by `STY` select halfblock. See
  [terminals.md](terminals.md) for terminal behavior and
  [renderers.md](renderers.md) for cell-renderer configuration and font
  considerations.

To prefer a renderer while retaining automatic fallback, call
`termage_set_protocol_preferred` before detection. Call
`termage_set_protocol_auto` to clear the preference and config override, then
detect again. Change selection only between operations with output flushed and
no live Kitty images.

<!-- snippet: embedding-preferred-protocol -->
```c
#include "termage.h"

termage_status detect_preferred_sixel(int tty_fd, termage_protocol *selected)
{
    termage_context *ctx = NULL;
    termage_status status;
    if (selected == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    status = termage_context_create(&ctx, NULL);
    if (status == TERMAGE_STATUS_OK)
        status = termage_set_protocol_preferred(ctx, TERMAGE_PROTOCOL_SIXEL);
    if (status == TERMAGE_STATUS_OK)
        status = termage_detect(ctx, tty_fd);
    if (status == TERMAGE_STATUS_OK)
        status = termage_context_get_protocol(ctx, selected);
    termage_context_destroy(ctx);
    return status;
}
```

## Quick path (blocking detect)

<!-- snippet: embedding-blocking-detect -->
```c
#include "termage.h"
#include <unistd.h>

int show_file(const char *path)
{
    termage_config cfg = {0};
    termage_context *ctx = NULL;
    termage_image *img = NULL;
    termage_status st;

    cfg.write_fd = STDOUT_FILENO;
    st = termage_context_create(&ctx, &cfg);
    if (st != TERMAGE_STATUS_OK)
        return 1;

    st = termage_detect(ctx, STDOUT_FILENO);
    if (st != TERMAGE_STATUS_OK) {
        termage_context_destroy(ctx);
        return 1;
    }

    st = termage_image_load_file(ctx, path, &img);
    if (st != TERMAGE_STATUS_OK) {
        termage_context_destroy(ctx);
        return 1;
    }

    st = termage_draw(ctx, img, NULL);
    if (st == TERMAGE_STATUS_OK)
        st = termage_flush(ctx);

    termage_image_destroy(img);
    termage_context_destroy(ctx);
    return st == TERMAGE_STATUS_OK ? 0 : 1;
}
```

## Probe-feed pattern (host event loop)

Use when the host already reads the tty (editors, multiplexers, async apps).
termage only emits queries and parses responses you forward.

Start a probe with `termage_probe_begin` and flush the queries to the terminal.
Forward each read to `termage_probe_feed` until the host's deadline, then call
`termage_probe_end`. Drain `termage_probe_read_passthrough` into the host's
input decoder so keystrokes and unrecognized replies are preserved.

### Linux event loop with epoll

This C example uses `epoll` to wait for terminal input on Linux. The host must
configure the terminal for reading before starting the probe and restore its
settings afterward. Integrate the passthrough bytes with the host's input
decoder where indicated.

<!-- snippet: embedding-epoll platform=linux -->
```c
#include "termage.h"

#include <sys/epoll.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>

/* Illustrative only: error handling elided. */
static int write_stdout(void *user, const void *data, size_t size)
{
    (void)user;
    const uint8_t *p = data;
    size_t off = 0;
    while (off < size) {
        ssize_t n = write(STDOUT_FILENO, p + off, size - off);
        if (n <= 0)
            return -1;
        off += (size_t)n;
    }
    return 0;
}

int probe_with_epoll(int tty_fd)
{
    termage_config cfg;
    termage_context *ctx = NULL;
    termage_protocol proto = TERMAGE_PROTOCOL_NONE;
    struct epoll_event ev, got;
    int ep = -1;
    uint8_t buf[512];

    memset(&cfg, 0, sizeof cfg);
    cfg.write_fd = -1;
    cfg.write_fn = write_stdout;
    if (termage_context_create(&ctx, &cfg) != TERMAGE_STATUS_OK)
        return -1;

    ep = epoll_create1(0);
    if (ep < 0)
        goto fail;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN;
    ev.data.fd = tty_fd;
    if (epoll_ctl(ep, EPOLL_CTL_ADD, tty_fd, &ev) < 0)
        goto fail;

    if (termage_probe_begin(ctx) != TERMAGE_STATUS_OK)
        goto fail;
    (void)termage_flush(ctx);

    for (;;) {
        int n = epoll_wait(ep, &got, 1, /*timeout_ms*/ 200);
        if (n == 0) {
            /* deadline: finalize with whatever was seen */
            break;
        }
        if (n < 0)
            goto fail;
        {
            ssize_t r = read(tty_fd, buf, sizeof buf);
            if (r > 0)
                (void)termage_probe_feed(ctx, buf, (size_t)r);
            else
                break;
        }
        /* Keep forwarding until the host deadline or its own completion
         * policy. Do not stop merely because one capability reply arrived:
         * this read may also contain user keystrokes. */
    }

    (void)termage_probe_end(ctx, &proto);
    for (;;) {
        size_t count = 0;
        if (termage_probe_read_passthrough(ctx, buf, sizeof buf, &count) !=
                TERMAGE_STATUS_OK || count == 0)
            break;
        /* Dispatch buf[0..count) to the host's normal input decoder. */
    }
    close(ep);
    termage_context_destroy(ctx);
    return (int)proto;

fail:
    if (ep >= 0)
        close(ep);
    termage_context_destroy(ctx);
    return -1;
}
```

### Rust host loop

The Rust example uses a reader that returns `WouldBlock` when no input is
available. In an async application, use the runtime's readiness mechanism and
deadline timer to avoid blocking its executor.

<!-- snippet: embedding-rust-async -->
```rust
// Uses the safe `termage` crate over termage-sys.
// Async shape is fine without a runtime; swap Read for your event-loop wait.
use std::io::{Read, Write};
use std::time::{Duration, Instant};

use termage::{Config, Context, Protocol, Result};

pub async fn probe_async<R, W>(mut reader: R, mut writer: W) -> Result<Protocol>
where
    R: Read,
    W: Write + 'static,
{
    let cfg = Config::new().write_fn(move |data| writer.write_all(data).map_err(|_| ()));
    let mut ctx = Context::new(cfg)?;
    ctx.probe_begin()?;
    ctx.flush()?;

    let mut buf = [0u8; 512];
    let deadline = Instant::now() + Duration::from_millis(200);
    while Instant::now() < deadline {
        match reader.read(&mut buf) {
            Ok(0) => break,
            Ok(n) => ctx.probe_feed(&buf[..n])?,
            Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
            Err(e) if e.kind() == std::io::ErrorKind::WouldBlock => {
                std::thread::yield_now();
                continue;
            }
            Err(_) => break,
        }
    }

    let protocol = ctx.probe_end()?;
    // Drain non-capability bytes into the host input decoder.
    loop {
        match ctx.probe_read_passthrough(&mut buf)? {
            0 => break,
            _n => { /* dispatch buf[0.._n) */ }
        }
    }
    Ok(protocol)
}
```

The **pattern** (begin → feed until deadline → end, then passthrough) is the
contract; names match the safe `termage` crate (`Config::write_fn`,
`Context::new`, `probe_*`).

## Manage raw mode

| Actor | What it touches |
| --- | --- |
| `termage_detect` | Temporarily sets the tty raw/non-canonical for probing; always restores on return (including error paths) |
| `termage_probe_*` | Does **not** change termios; host must already be able to read responses |
| Draw / animation | Emits bytes only; no termios |

Host checklist when you own raw mode:

1. Save the current termios settings before entering raw mode.
1. Arrange to restore settings on normal exit and after handling termination
   signals. The process cannot restore settings after `SIGKILL`.
1. Refresh cell metrics after `SIGWINCH`.
1. Leave alternate screen / mouse / paste modes as you found them — termage does
   not enable mouse tracking.

When using the feed API, always perform the passthrough hand-off after
`termage_probe_end`. It preserves keystrokes that arrived in the same read as a
capability reply, malformed terminal replies, and a final incomplete escape
sequence (including a lone `ESC`).

## Restore-on-exit checklist

- [ ] `termage_animation_stop` on any playing animation
- [ ] `termage_clear_screen` or region clear if you painted over the UI
- [ ] `termage_flush`
- [ ] destroy animations, images, context
- [ ] restore termios if the host changed it
- [ ] leave the cursor visible if you hid it

## Handle signals

| Signal | Action |
| --- | --- |
| `SIGWINCH` | Re-query metrics (`termage_detect` or ioctl + manual metrics if you skip probes) |
| `SIGINT` / `SIGTERM` | Run the restore checklist; avoid calling non-async-signal-safe APIs from the handler itself — set a flag |

## tmux nesting

termage detects outer tmux and wraps graphics sequences with passthrough DCS
when needed. Host still must ensure the tmux server allows passthrough
(`allow-passthrough on`). Half-block always works as plain text without
passthrough.

## Animation host loop

```c
uint64_t now = host_monotonic_ms();
uint64_t next = 0;
termage_animation_play(anim, &placement, now, &next);
for (;;) {
    host_sleep_until(next);
    now = host_monotonic_ms();
    if (termage_animation_tick(anim, now, &next) != TERMAGE_STATUS_OK)
        break;
    if (next == 0)
        break; /* finished finite loop */
    termage_flush(ctx);
}
```

With the Kitty graphics protocol, `tick` is a no-op only for non-streaming
playback when verified terminal-driven animation is active. Kitty basic and
streaming playback use host pacing through `next_due_ms`; `stop` ends either
mode.

### Binding host loops

The Python and JavaScript bindings use the same `play(now)` and `tick(now)`
deadline contract. In Python, `Context.detect()` blocks the calling thread, so
run the loop on the thread that owns the context:

```python
import time
from pathlib import Path

import termage

with termage.Context(termage.Config(write_fd=1)) as context:
    context.detect(0)
    animation = termage.Animation.load(context, Path("animated.gif").read_bytes(), "gif")
    try:
        due = animation.play(int(time.monotonic() * 1000))
        while due:
            time.sleep(max(0, due / 1000 - time.monotonic()))
            due = animation.tick(int(time.monotonic() * 1000))
    finally:
        animation.close()
```

In Node.js, `detect()` is the only asynchronous context call. Animation
playback stays on the event loop:

```js
import { Animation, Context } from '@nathansan/termage';

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const context = new Context({ writeFd: 1 });
try {
  await context.detect(0);
  const animation = Animation.load(context, 'animated.gif');
  try {
    let due = animation.play(Date.now());
    while (due !== 0) {
      await sleep(Math.max(0, due - Date.now()));
      due = animation.tick(Date.now());
    }
  } finally {
    animation.close();
  }
} finally {
  context.close();
}
```

TypeScript callers use the same loop through the package's declarations. See the
[JavaScript and TypeScript quickstart](bindings.md#javascript-and-typescript).

## Native Windows output

The C write descriptor is a CRT descriptor. Console output uses UTF-8 conversion and temporarily enables VT processing. Redirected descriptors receive binary bytes. Hosts can supply a write callback to avoid descriptor ownership and console mode changes. Windows detection never reads console input; use the probe-feed API when the host owns the input stream. See [terminal limitations](terminals.md#windows-terminal-and-classic-console-host).
