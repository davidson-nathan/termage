# Termage for C++20

Render images and animations in a terminal with the header-only C++20
wrapper. Link your application against the Termage C library. Native Windows x64 is a target pending emulator validation.

## Display an image

Save this as `app.cpp` alongside `picture.png`. The example uses half-block
characters to display the image at 40 columns without probing the terminal.

```cpp
#include <termage/termage.hpp>
#include <utility>

int main() {
    termage::Config config;
    config.WriteFd(1);
    config.ProtocolOverride(termage::Protocol::Halfblock);
    auto result = termage::Context::Create(config);
    if (!result.Ok()) return 1;
    auto context = std::move(result).Value();

    auto image = context.LoadPngFile("picture.png");
    if (!image.Ok()) return 1;
    termage::Placement placement;
    placement.Cols(40).PreserveAspect(true);
    if (context.Draw(image.Value(), placement) != termage::Status::Ok) return 1;
    return context.Flush() == termage::Status::Ok ? 0 : 1;
}
```

## Build with an installed library

The [installation guide](https://github.com/davidson-nathan/termage/blob/main/docs/installation.md) covers both the C library
and the C++ headers. If you installed them under `$HOME/.local`, run the
following commands in your application directory.

```sh
c++ -std=c++20 -I"$HOME/.local/include" app.cpp \
    -L"$HOME/.local/lib" -ltermage -lm -o app
./app
```

If you use pkg-config, get the compiler and linker flags with
`pkg-config --cflags --libs termage`.

## Build from vendored sources

From the Termage repository root, set `app` to your application directory
and copy the generated C source and headers into it.

```sh
app=/path/to/your/application
python3 tools/amalgamate.py
mkdir -p "$app/third_party/termage/include"
cp dist/termage.c dist/termage.h "$app/third_party/termage/"
cp -R bindings/cpp/include/termage "$app/third_party/termage/include/"
```

Then compile the C source and link it with your C++ application.

```sh
cd "$app"
cc -std=c17 -Ithird_party/termage -c third_party/termage/termage.c -o termage.o
c++ -std=c++20 -Ithird_party/termage/include -Ithird_party/termage \
    app.cpp termage.o -lm -o app
```

## Resource lifetimes

The move-only handles release their resources when they go out of scope.
A context destroys its animations and surfaces before releasing the native
context. If you release a raw animation handle, destroy it yourself before
its context. Images can outlive their context, but drawing requires a live one.

## Embedded surfaces

Use `Context::CreateSurface` to reserve a terminal rectangle. Set its origin
and placement in `SurfaceOptions`. Serialize calls that share a terminal writer.

- Draw an image with `Surface::Draw` or submit a `termage_frame_view` with
  `Surface::Present` on your own clock. Check `SurfaceStats` for submission
  and writer totals.
- Set cell padding with `Placement::Padding`. Pass `Layer::AboveText`,
  `Layer::BehindText`, or `Layer::BehindBackground` to `Placement::SetLayer`.
- Check `Context::GetLayerCapabilities` before changing layers. Use
  `Surface::SetLayer` to restack without clearing the surface.
- Mask popups on cell backends with `Surface::SetOcclusions` and remove
  the mask with `Surface::ClearOcclusions`.

See the [embedding guide](https://github.com/davidson-nathan/termage/blob/main/docs/embedding.md#embedded-images-video-and-animations)
for placement, compositor and cleanup guidance.

For a complete viewer, see [samples/cpp/showpng.cpp](https://github.com/davidson-nathan/termage/blob/main/samples/cpp/showpng.cpp).

For DLL consumers define `TERMAGE_USE_DLL` and put the DLL on PATH. For static linking use `termage_static.lib`.

## Protocol selection

Use `SetProtocolAuto()` and `SetProtocolPreferred(Protocol)` to change selection between operations. Detect again before drawing. A preference falls back to automatic selection when the available evidence rules it out. A named `TERMAGE_PROTOCOL` takes priority.
