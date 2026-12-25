# termage-sys

Use `termage-sys` to call the [Termage C API](https://github.com/davidson-nathan/termage/blob/main/include/termage.h)
directly from Rust on Unix. Windows is not supported. For automatic cleanup
and lifetime checks, use the safe [`termage` crate](https://github.com/davidson-nathan/termage/blob/main/bindings/rust/termage/README.md).

## Build from source

The default `static` feature uses the [`cc` crate](https://crates.io/crates/cc)
to compile the C sources and bundled codecs. Install a C compiler and a POSIX
shell, then add the dependency to your application's `Cargo.toml`.

```toml
[dependencies]
termage-sys = { git = "https://github.com/davidson-nathan/termage.git" }
```

## Link an installed library

Install pkg-config and make the matching `libtermage` available to the linker.
Check that `pkg-config --modversion termage` reports the installed version,
then disable the default features in `Cargo.toml`.

```toml
[dependencies]
termage-sys = { git = "https://github.com/davidson-nathan/termage.git", default-features = false }
```

## Maintain the bindings

The crate includes the declarations, so consumers do not need libclang or
bindgen. When changing `include/termage.h`, review the raw declarations and
the safe wrapper together.

See the [C API reference](https://github.com/davidson-nathan/termage/blob/main/docs/api.md) for ownership, status codes, and threading requirements.
