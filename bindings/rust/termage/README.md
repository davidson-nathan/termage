# Termage for Rust

Render images and animations in a terminal. The safe `termage` crate
releases native resources through `Drop` and returns errors through `Result`.
Native Windows x64 is a target pending emulator validation.

## Add the dependency

Install a C compiler and a compatible C toolchain to build the bundled C sources.
Add the following to your application's `Cargo.toml`.

```toml
[dependencies]
termage = { git = "https://github.com/davidson-nathan/termage.git" }
```

To pin a revision, add `rev = "COMMIT_SHA"` to the dependency.

## Display an image

Save this as `src/main.rs` and put `picture.png` in your project root. The
example uses half-block characters to display the image at 40 columns.

```rust
use termage::{Config, Context, Placement, Protocol};

fn main() -> Result<(), termage::Error> {
    let mut ctx = Context::new(
        Config::new()
            .write_fd(1)
            .protocol_override(Protocol::Halfblock),
    )?;
    let image = ctx.load_png_file("picture.png")?;
    let place = Placement::builder().cols(40).preserve_aspect(true).build();
    ctx.draw(&image, Some(&place))?;
    ctx.flush()?;
    Ok(())
}
```

Run with `cargo run` in an interactive terminal.

## Animation and surfaces

Use `ctx.load_gif_animation(...)` or `ctx.load_webp_animation(...)` to load
a file. To supply frames yourself, start with `ctx.create_animation()`.
Use `ctx.new_surface(...)` to draw in a reserved terminal rectangle.
Animations and surfaces borrow their creating context and are dropped before it.

See the [Rust binding guide](https://github.com/davidson-nathan/termage/blob/main/bindings/rust/README.md) for build options and the
[embedding guide](https://github.com/davidson-nathan/termage/blob/main/docs/embedding.md) for surface usage. The repository
viewer is in [samples/rust/showpng.rs](https://github.com/davidson-nathan/termage/blob/main/samples/rust/showpng.rs).

## Protocol selection

Use `set_protocol_auto()` and `set_protocol_preferred(Protocol)` to change selection between operations. Detect again before drawing. A preference falls back to automatic selection when the available evidence rules it out. A named `TERMAGE_PROTOCOL` takes priority.
