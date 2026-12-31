# Building and testing Termage

Run commands from the repository root unless a command specifies another
directory. For installation, packaging, codec selection, and Windows linking
details, see [Installing and packaging Termage](installing-and-packaging.md).

## Build from source

On Unix, install CMake 3.21 or newer, a POSIX shell, and a C23-capable C
compiler. Python 3 is needed for the CLI and installer tests when enabled.
The default build uses the bundled JPEG and WebP codecs.

```sh
cmake -S . -B build
cmake --build build --parallel
```

Use a separate build directory for each configuration. For example, a release
build with viewer samples can be configured with

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DTERMAGE_BUILD_SAMPLES=ON
cmake --build build-release --parallel
```

Common options include

| Option | Default | Purpose |
| --- | --- | --- |
| `TERMAGE_BUILD_TESTS` | ON | Build and register the test suite |
| `TERMAGE_BUILD_CLI` | ON for a top-level build | Build the CLI |
| `TERMAGE_BUILD_SAMPLES` | OFF | Build C viewer samples |
| `TERMAGE_WARNINGS_AS_ERRORS` | ON | Treat compiler warnings as errors |
| `TERMAGE_JPEG`, `TERMAGE_WEBP` | vendor | Select bundled or system codecs |
| `TERMAGE_SVG` | OFF | Enable optional SVG runtime support on Unix |

For native Windows x64, use an x64 Visual Studio developer shell with CMake,
Ninja, Python 3.10+, and LLVM clang-cl 19.1.7 installed.

```powershell
cmake -S . -B build/windows -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DTERMAGE_BUILD_SAMPLES=ON
cmake --build build/windows
ctest --test-dir build/windows --output-on-failure --no-tests=error
```

## Run tests

Configure with tests enabled, build, and run CTest

```sh
cmake -S . -B build -DTERMAGE_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure --no-tests=error
```

List registered tests with `ctest --test-dir build -N`. Run a subset by name
with `ctest --test-dir build -R <pattern> --output-on-failure`.

On Unix, the Makefile also provides `make build` and `make test` as
convenience targets. Both refresh the checked-in Go binding snapshot, so check
the working tree for generated changes after running them.

## Language bindings

Run the relevant suite for the binding you are changing. These commands require
the corresponding language toolchains and test dependencies.

```sh
make cpp-test-run
(cd bindings/rust && cargo test --workspace)
(cd bindings/go && go test ./...)
python3 -m pytest bindings/python/tests
(cd bindings/nodejs && npm install && npm test)
```

The C++ target builds the native library first. Install the Python binding and
pytest in a virtual environment before running its tests. See the
[binding quickstarts](bindings.md) for setup and language-specific details.

## CI and additional checks

The Unix CI scripts provide grouped checks. The native check requires C++,
Rust, Go, Python, and the associated lint tools. It refreshes binding snapshots
and generates version files. The Python and Node checks create or stage builds
under `build/` and install dependencies.

```sh
bash scripts/ci-check.sh native
bash scripts/ci-check.sh python
bash scripts/ci-check.sh node
bash scripts/ci-check.sh contract
```

The contract check expects the native and Python CI builds to exist first.
For generic Unix portability checks, run `sh scripts/check-posix-portability.sh`.
Native Windows CI uses `scripts/ci-windows.cmd` from a developer shell.

## Windows static analysis on Linux

Clang-Tidy analyzes the Windows platform sources with a MinGW-w64
sysroot on Linux. On Debian or Ubuntu, install `clang-tidy` and
`mingw-w64-x86-64-dev`, then run

```sh
python3 scripts/check-clang-tidy-windows.py --sysroot /usr/x86_64-w64-mingw32
```

Add `--all` to include shared library and CLI sources. This broader mode can
report known analyzer false positives that require review. The platform-only
check runs in CI and treats analyzer warnings as errors. Cross-analysis uses
MinGW headers and does not replace the native Windows build.
