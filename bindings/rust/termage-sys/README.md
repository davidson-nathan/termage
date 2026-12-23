# termage-sys

Low-level Rust FFI declarations for the [Termage C ABI](../../../include/termage.h).
Use the safe [`termage` crate](../termage/README.md) for ownership and lifetime
checks in application code.

## Build the native library

The default `static` feature compiles the C sources and vendored codecs with the
[`cc` crate](https://crates.io/crates/cc). A C compiler is required. The build
script follows the source lists in `CMakeLists.txt` and configures the vendored
WebP sources with `HAVE_CONFIG_H`.

To link an installed `libtermage` instead, disable default features and make the
matching library available to the linker.

```toml
[dependencies]
termage-sys = { path = "path/to/bindings/rust/termage-sys", default-features = false }
```

## Maintain the bindings

The declarations are maintained against `include/termage.h` and are included
in the crate. Consumers do not need libclang or bindgen. When changing the
public header, review the raw declarations and the safe wrapper together.

See the [C API reference](../../../docs/api.md) for ownership, status codes, and
threading requirements.
