# Termage for Go

The package provides a Unix cgo binding over the public C ABI. Import it with

```go
import "github.com/nathansandev/termage/bindings/go"
```

The default link mode is vendored. The module contains the generated native
implementation in `internal/native/termage.c` and `internal/native/termage.h`,
so cgo compiles it as part of a normal Go build. No system `libtermage`,
pkg-config, or `LD_LIBRARY_PATH` is needed.

Enable cgo and install a C compiler. The package uses Unix build constraints
and does not support Windows or a pure-Go build.

## Add from GitHub

Run this from your application's Go module:

```sh
go get github.com/nathansandev/termage/bindings/go@latest
```

For a specific revision, replace `latest` with a version or commit SHA. If
access requires authentication, configure Git credentials and set
`GOPRIVATE=github.com/nathansandev/termage` for the fetch. For a local
`replace` example, see the [Go quickstart](../../docs/bindings.md#go).

## Build and test the checkout

From `bindings/go`, generate the version adapters and run the tests.

```sh
sh ../../scripts/version.sh generate go-module version_generated.go
sh ../../scripts/version.sh generate c-header internal/native/termage_version_generated.h
env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false \
  go test -tags termage_version_generated ./...
```

The generated Go adapter is ignored by Git. The commands above pass the
resolved checkout version to the bundled C build. For normal vendored
dependency builds, `Version()` uses the Go module version from build metadata
when the C library reports its development fallback. Local builds without
module version metadata report `0.0.0-dev`.

To test against an installed C library instead, use the `termage_system` build
tag. This mode requires pkg-config and the matching library headers.

```sh
go test -tags termage_system ./...
```

Applications must close `Animation` before `Context`. `PushFrameRef` keeps the
pixel slice pinned until the C layer releases the frame, then invokes the
release callback exactly once. Rejected pushes release ownership synchronously
when the C layer has taken ownership; wrapper validation failures do not take
ownership or invoke the callback.

After changing the native sources, refresh the committed amalgamation from
the repository root.

```sh
make go-amalgamation-sync
```

## Embedded surfaces

The following example creates a surface for a video pane.

Create the surface once on a detected or protocol-pinned context. Use
zero-based cell coordinates and positive dimensions. Serialize access to the
context, its children and the terminal writer. Close every surface before
its context. The parent returns `ErrAnimationLive` while a child is open.

```go
func openVideo(ctx *termage.Context) (*termage.Surface, error) {
    return ctx.NewSurface(termage.SurfaceOptions{
        Origin: termage.Origin{Col: 4, Row: 2, PreserveCursor: true},
        Placement: termage.Placement{
            Cols: 60, Rows: 16, PreserveAspect: true,
            Layer:   termage.BehindBackground(0),
            Padding: termage.CellPaddingSymmetric(1, 2),
        },
    })
}
```

- Call `video.Draw(img)` for a still image or `video.PresentRGBA(pixels, width, height, stride)`
  for each decoded frame on your playback clock. Both flush synchronously.
  Pixel storage is reusable on return. `Present` also supports RGB24 and BGRA32.
- For a decoded GIF, WebP or finite animation built with `FeedFrame`, use
  `video.Play(ctx, anim, termage.PlaybackOptions{Loops: -1, DropLate: true})`.
  Here `ctx` is a cancellable Go `context.Context`. Play blocks until completion,
  cancellation or error. Zero options play once at source speed. Set `Speed`
  to 2 for double speed or `MinDelay` to a minimum frame interval. The last
  frame stays visible. For event-driven playback, use the existing
  `Animation.Play` and `Tick` API on a context anchored with `SetOrigin`.
- Call `video.Configure(options)` to clear and reposition, `video.Clear()`
  to hide, and `video.Close()` to release. Check errors on each call.
  `video.Stats()` reports submissions and writer activity. `Placement.Padding`
  takes a `CellPadding`: `CellPaddingAll(n)` or `CellPaddingSymmetric(vertical,
  horizontal)`; each padded axis needs an explicit size larger than its
  padding.
- Use `video.SetOcclusions(rects...)` on cell backends for menus and toasts.
  Clear it with `video.ClearOcclusions()` and present another frame. On Kitty,
  a non-empty set is accepted only while the layer is `BehindBackground`;
  other native graphics protocols return an error matching `ErrUnsupported`.
  `ctx.LayerCapabilities()` reports the supported strategy so callers do not
  branch on protocol names. `video.SetLayer(...)` changes the layer without
  clearing the surface.

If your compositor brackets output itself, leave `PreserveCursor` and
`SynchronizedOutput` off. See [placement and compositor rules](../../docs/embedding.md#placement-and-compositor-rules)
for terminal limitations and cleanup behavior.

For a complete viewer, see [samples/go/showpng](../../samples/go/showpng).
