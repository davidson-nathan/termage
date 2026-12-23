# Integration tests

The suite checks the release bundle with direct C and C++ compilation and CMake
`add_subdirectory`. It also builds and tests Rust and Go consumers.

## Run from the repository root

```sh
env -u PKG_CONFIG_PATH -u LD_LIBRARY_PATH PKG_CONFIG=/bin/false \
  bash tests/integration/test.sh
```

The script generates a bundle in a temporary workspace by default. To check
an existing bundle, pass its directory as the first argument.

```sh
bash tests/integration/test.sh dist/bundle
```

The suite requires C and C++ compilers, CMake, Python 3, Go, and Cargo. It
removes the temporary workspace on exit and prints the failing step's log if a
check fails.
