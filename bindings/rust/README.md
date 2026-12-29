# Termage for Rust

Use [`termage`](termage/README.md) to render images and animations in a
terminal. It manages native resources and reports errors through `Result`.
Use [`termage-sys`](termage-sys/README.md) for direct access to the C API.
Native Windows x64 is a target pending emulator validation.

## Add from GitHub

Install a C compiler and a compatible C toolchain. The default build compiles the C
library and bundled codecs. Add this dependency to your application's
`Cargo.toml`.

```toml
[dependencies]
termage = { git = "https://github.com/davidson-nathan/termage.git" }
```

Cargo uses the default branch. To pin a commit, add `rev = "COMMIT_SHA"`
to the dependency. Run `cargo update -p termage` to refresh the lockfile.

## Try the sample viewer

Run this command from the Termage repository root.

```sh
cargo run --manifest-path bindings/rust/Cargo.toml -p termage \
    --example showpng -- samples/data/chicky_512.png
```

## Use a local checkout

From your application's directory, point Cargo at the safe crate.

```sh
cargo add --path /path/to/termage/bindings/rust/termage
```

## Use a release bundle

For a vendored application, copy the generated bundle to
`thirdparty/termage/` and use this path dependency.

```toml
[dependencies]
termage = { path = "thirdparty/termage/rust" }
```

The bundle includes `termage-sys` and the C sources. Keep the directory
structure intact so Cargo can resolve the local dependency.

## Embedded surfaces

Animations and surfaces borrow their creating `Context`. Drop them before
the context. Serialize calls that share a terminal writer.

- Create a surface with `Context::new_surface`. Use `SurfaceOptions` and
  `Origin` to position it in a reserved terminal rectangle.
- Call `Surface::draw` for an image or `Surface::present_rgba` for each
  decoded frame on your own clock.
- Check `Context::layer_capabilities` before choosing `Layer::above_text`,
  `Layer::behind_text`, or `Layer::behind_background`. Set the initial layer
  with `Placement::builder().layer(...)`. Use `Surface::set_layer` to change
  it without clearing the surface.
- Mask popups on cell backends with `Surface::set_occlusions` and remove
  the mask with `Surface::clear_occlusions`.

See the [embedding guide](https://github.com/davidson-nathan/termage/blob/main/docs/embedding.md#embedded-images-video-and-animations)
for placement, compositor and cleanup guidance.
