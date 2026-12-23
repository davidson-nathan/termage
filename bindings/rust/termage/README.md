# termage

The safe Rust binding for the [Termage terminal image library](https://github.com/nathansandev/termage)
wraps the C ABI with owned handles, `Drop` cleanup, and `Result` errors.

## Add the dependency

Add the following to your application's `Cargo.toml`.

```toml
[dependencies]
termage = { git = "https://github.com/nathansandev/termage.git" }
```

The default build compiles the bundled C sources. Install a C compiler and a
POSIX shell. To pin a revision, add `rev = "COMMIT_SHA"` to the dependency.

## Display an image

Save this example as `src/main.rs` and provide a `photo.png` in the working
directory.

```rust
use termage::{Config, Context, Placement, Protocol};

fn main() -> Result<(), termage::Error> {
    let mut ctx = Context::new(
        Config::new()
            .write_fd(1)
            .protocol_override(Protocol::Halfblock),
    )?;
    let image = ctx.load_png_file("photo.png")?;
    let place = Placement::builder().cols(40).preserve_aspect(true).build();
    ctx.draw(&image, Some(&place))?;
    ctx.flush()?;
    Ok(())
}
```

Run with `cargo run` in an interactive terminal.

## Animation and surfaces

Create animations with `ctx.create_animation()`, or load GIF and WebP files
with `ctx.load_gif_animation(...)` and `ctx.load_webp_animation(...)`.
Animations and surfaces borrow their creating context and are dropped before it.

See the [Rust binding guide](../README.md) for build options and the
[embedding guide](../../../docs/embedding.md) for surface usage. The repository
viewer is in [samples/rust/showpng.rs](../../../samples/rust/showpng.rs).
