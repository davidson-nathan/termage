# Termage for C++20

The C++ binding is a header-only RAII layer over the frozen C ABI. It uses
move-only `Context`, `Image`, `Animation`, and `Surface` handles plus
status-bearing `Result<T>` values; no C++ exception is allowed to cross the C
boundary.

Include the umbrella header in your application.

```cpp
#include <termage/termage.hpp>
```

For a source checkout, add `bindings/cpp/include` to the include path. The
umbrella header includes the focused modules for configuration, placement,
images, animation, and context management.

## Link an installed library

```sh
c++ -std=c++20 -I"$HOME/.local/include" app.cpp \
    -L"$HOME/.local/lib" -ltermage -lm -o app
```

The source project's CMake install places both the C headers and this
header-only C++ wrapper under the prefix's `include/` directory. To install a
release, follow the [installation guide](../../docs/installation.md). You can
also use `pkg-config --cflags --libs termage` to obtain compiler and linker flags.

## Build from vendored sources

From the repository root, generate the C amalgamation and copy it and the C++
headers into your application. Run the compilation commands from the application
root after copying the files.

```sh
python3 tools/amalgamate.py
mkdir -p third_party/termage/include
cp dist/termage.c dist/termage.h third_party/termage/
cp -r bindings/cpp/include/termage third_party/termage/include/
cc -std=c17 -Ithird_party/termage -c third_party/termage/termage.c -o termage.o
c++ -std=c++20 -Ithird_party/termage/include -Ithird_party/termage \
    app.cpp termage.o -lm -o app
```

## Resource lifetimes

`Animation` is bound to its creating `Context`. The wrapper tracks bound
animations and destroys them before the C context during normal scope teardown;
an explicitly released raw handle remains the caller's responsibility and must
be destroyed before its context. Images are independent caller-owned handles and
may outlive their context, but drawing requires a live context.

## Embedded surfaces

`Context::CreateSurface` creates a caller-paced renderer for a reserved terminal
rectangle. The context tracks its surfaces and closes them before destroying the
native context. Use `Surface::Present` for a `termage_frame_view` or
`Surface::Draw` for an existing image. `SurfaceOptions` combines an `Origin`
with a `Placement`; `SurfaceStats` reports submission and writer totals. Calls
sharing a terminal writer should be serialized.

`Placement` takes a `Layer` via `Placement::SetLayer` and a `CellPadding` via
`Placement::Padding`. Build layers with `Layer::AboveText`, `Layer::BehindText`,
or `Layer::BehindBackground`. `Context::GetLayerCapabilities` returns the
`termage_layer_cap` bitmask for the resolved backend; `Surface::SetOcclusions`
and `Surface::ClearOcclusions` mask cell-rendered popups, and
`Surface::SetLayer` restacks without clearing the surface.
See the [embedding guide](../../docs/embedding.md#embedded-images-video-and-animations)
for placement, compositor and cleanup guidance.

For a complete viewer, see [samples/cpp/showpng.cpp](../../samples/cpp/showpng.cpp).
