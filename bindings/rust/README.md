# Termage for Rust

The workspace contains `termage-sys` (raw ABI declarations) and `termage` (safe,
ownership-aware wrappers). The default `static` feature compiles the Unix C
sources and pinned vendored codecs, so a system `libtermage` is not required.

## Add from GitHub

Add this to your application's `Cargo.toml`:

```toml
[dependencies]
termage = { git = "https://github.com/nathansandev/termage.git" }
```

Cargo resolves the default branch and builds the C sources using a C compiler
and a POSIX shell. To refresh an existing lockfile, run
`cargo update -p termage`. To pin a commit, add `rev = "COMMIT_SHA"`.

## Use a local checkout or bundle

```sh
cargo add --path bindings/rust/termage
cargo run -p termage --example showpng -- samples/data/chicky_512.png
```

For a vendored application, copy the generated bundle to
`thirdparty/termage/` and use this path dependency.

```toml
[dependencies]
termage = { path = "thirdparty/termage/rust" }
```

The bundled Rust crates use a child path for `termage-sys`, set
`publish = false`, and compile the bundled C source with the `cc` crate. A C
compiler is required. Use the Git dependency or a local path to obtain the
crate.

## Lifetimes and surfaces

Animation and surface values borrow their creating `Context` in the safe API,
which makes the required destroy-before-context ordering explicit. The raw
crate mirrors every function in `include/termage.h` for advanced FFI use.

`Context::new_surface` creates a caller-paced renderer for a reserved terminal
rectangle. Rust borrows the parent context until the surface is dropped. Use
`Surface::present_rgba` for decoded frames or `Surface::draw` for
an existing image; `Origin`, `SurfaceOptions`, and `SurfaceStats` are exported
from the crate root. Calls sharing a terminal writer should be serialized.

`Placement` carries a `Layer` (`LayerPlane` plus an `order` tie-breaker) and a
`CellPadding`. Build them with `Layer::above_text`, `Layer::behind_text`,
`Layer::behind_background`, and `Placement::builder().layer(...)`. Query
`Context::layer_capabilities` for the resolved backend, then use
`Surface::set_occlusions` / `Surface::clear_occlusions` to mask cell-rendered
popups and `Surface::set_layer` to restack without clearing the surface.
`Layer`, `LayerPlane`, `LayerCapabilities`, `Rect`, and `CellPadding` are
exported from the crate root.
See the [embedding guide](../../docs/embedding.md#embedded-images-video-and-animations)
for placement, compositor and cleanup guidance.

For a minimal application, see the [safe crate guide](termage/README.md).
For raw FFI declarations, see the [sys crate guide](termage-sys/README.md).
