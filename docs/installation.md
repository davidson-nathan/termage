# Install Termage

Choose your language below for installation commands and
prerequisites. Release archives are available on
[GitHub Releases](https://github.com/davidson-nathan/termage/releases).

## CLI and C/C++ SDK installation

The installer installs the CLI, static and shared C libraries, C and C++
headers, CMake package files, and pkg-config metadata. It requires curl, tar,
and a SHA-256 tool for verified SDK archives. Source builds require CMake 3.21+
and a C23-capable compiler.

```sh
curl -fsSL https://raw.githubusercontent.com/davidson-nathan/termage/main/scripts/install.sh | sh
```

The installer prefers the latest platform SDK archive, verifies its SHA-256
sidecar, and installs under `$HOME/.local`. It builds from the GitHub source
archive when an SDK is unavailable. GitHub-generated source archives have no
separate Termage checksum. Use `--source` to force a source build. To choose a version or prefix, download the script and pass
options to it explicitly.

```sh
curl -fsSLo install-termage.sh https://raw.githubusercontent.com/davidson-nathan/termage/main/scripts/install.sh
sh install-termage.sh --version VERSION --prefix DIRECTORY
```

Replace `VERSION` and `DIRECTORY` with your chosen release and install path.

If pkg-config cannot find Termage, add the default library directory to its
search path.

```sh
export PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
```
If your platform uses another library directory, point `PKG_CONFIG_PATH` to the
directory containing `termage.pc`. A custom prefix may also require configuring
the runtime library search path for shared libraries.

### Run the CLI

```sh
termage image picture.png
termage doctor
```

See the [CLI guide](cli.md) for all commands and options.

### Use CMake

```cmake
find_package(termage CONFIG REQUIRED)
target_link_libraries(my_c_app PRIVATE termage::termage)
target_link_libraries(my_cpp_app PRIVATE termage::cpp)
```

Use `termage::static` or `termage::shared` to choose linkage explicitly.
The C++ target supplies the header-only C++20 wrapper and links the shared
C library. Set `CMAKE_PREFIX_PATH` to the install prefix if needed.

### Link a C application

Include `<termage.h>` and build with pkg-config.

```sh
cc app.c $(pkg-config --cflags --libs termage) -o app
```

### Link a C++ application

The C++20 wrapper is header-only and links to the C library. Include
`<termage/termage.hpp>`.

```sh
c++ -std=c++20 app.cpp $(pkg-config --cflags --libs termage) -o app
```

## Vendor C and C++ in a project

The release bundle includes the standalone C source, C and C++ headers,
license notices, and a CMake target. Download and verify it from your project
root. The commands use shasum for checksum verification.

```sh
(
  set -eu
  version=0.3.2
  archive="termage-${version}-bundle.tar.gz"
  release="https://github.com/davidson-nathan/termage/releases/download/v${version}"
  curl -fLO "$release/$archive"
  curl -fLO "$release/$archive.sha256"
  shasum -a 256 -c "$archive.sha256"
  mkdir -p third_party/termage
  tar -xzf "$archive" -C third_party/termage --strip-components=1
  rm "$archive" "$archive.sha256"
)
```

### Build with CMake

Add the bundle to your application's CMake project.

```cmake
add_subdirectory(third_party/termage)
target_link_libraries(myapp PRIVATE termage::termage)
```

For the C++ wrapper, enable C++ in the application project and set its C++
standard to 20.

### Build with a compiler

Compile the library as C, then link the resulting object with your application.

```sh
cc -std=c17 -Ithird_party/termage -c third_party/termage/termage.c -o termage.o
cc -Ithird_party/termage app.c termage.o -lm -o app
```

For C++ applications, add the wrapper include directory.

```sh
c++ -std=c++20 -Ithird_party/termage -Ithird_party/termage/cpp/include \
    app.cpp termage.o -lm -o app
```

## Rust

Add the Git dependency to your Cargo project. The build requires a C compiler
for your platform. Choose a tag that contains the Rust binding you need.

```sh
cargo add termage --git https://github.com/davidson-nathan/termage.git --tag v0.3.2
```

Change `--tag` to select another version. Cargo records the resolved commit
in `Cargo.lock`.

## Go

From your Go module, fetch the binding. The Unix binding requires cgo and a
C compiler.

```sh
CGO_ENABLED=1 go get github.com/davidson-nathan/termage/bindings/go
```

Go records the selected version in your project's `go.mod`.

## Python

Install the binding from the repository using pip. Python 3.10+ or PyPy, Git,
and a C compiler are required. The command selects the v0.3.2 release tag.

```sh
python -m pip install "git+https://github.com/davidson-nathan/termage.git@v0.3.2#subdirectory=bindings/python"
```

Replace `v0.3.2` with another tag or commit to select a different source revision. From a checkout, run `python -m pip install ./bindings/python`.

## JavaScript and TypeScript

Install the npm package in your project. Node.js 18+, a C compiler, make,
and Python 3 are required to build the native addon.

```sh
npm install @nathansan/termage@0.3.2
```

The package includes TypeScript declarations. Install Node.js types for
TypeScript projects.

```sh
npm install --save-dev @types/node
```

## Next steps

See the [language quickstarts](bindings.md) for examples and the
[build and packaging guide](installing-and-packaging.md) for build options.

## Windows x64 target

Build from source using CMake, Python 3.10+, and a C23-capable compiler in a Visual Studio developer shell. See the [Windows build guide](installing-and-packaging.md#windows-x64-target) for commands and current validation status.
