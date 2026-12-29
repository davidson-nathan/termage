# Termage for Python

Render images and animations in a terminal with CPython or PyPy.
Native Windows x64 is a target pending emulator validation.

## Install from a checkout

Use Python 3.10 or newer and a C compiler. The package builds the bundled
C library during installation. Run this command from the repository root.

```sh
python -m pip install ./bindings/python
```

For an editable development install, add `-e` before the path.
Call `termage.c_version()` to check the native library version. It matches
the Python package version.

## Display an image

Run this example in an interactive terminal with `picture.png` in the working
directory. The context probes the terminal through standard input and writes
the image to standard output.

```python
import termage

with termage.Context(termage.Config(write_fd=1)) as context:
    context.detect(0)
    image = context.load_file("picture.png")
    try:
        context.draw(image, termage.Placement(cols=40))
        context.flush()
    finally:
        image.close()
```

To try the bundled sample image, run the viewer from the repository root.

```sh
TERMAGE_PROTOCOL=halfblock python samples/python/showpng.py samples/data/gradient.png 20
```

## Cleanup and threading

- Contexts are not thread-safe. Serialize access or use one context per thread.
- Write callbacks receive immutable `bytes`. Exceptions are captured and
  reported as `TermageIoError` on the next native operation.
- Images may outlive their context. Close animations and surfaces before
  closing their parent context.
- `detect()` blocks until the terminal probe finishes.

## Animation

For finite animations, use your application clock to schedule `tick()` at
the deadlines returned by `play()` and subsequent ticks. Streaming animations
use bounded queues.

See the [language quickstarts](https://github.com/davidson-nathan/termage/blob/main/docs/bindings.md#python) and
[embedding guide](https://github.com/davidson-nathan/termage/blob/main/docs/embedding.md) for playback and surface examples.

On Windows, install the Visual Studio C build tools. Paths passed to file loaders use UTF-8. See the [Windows terminal limitations](../../docs/terminals.md#windows-terminal-and-classic-console-host).

## Protocol selection

Use `set_protocol_auto()` and `set_protocol_preferred(protocol)` to change selection between operations. Detect again before drawing. A preference falls back to automatic selection when the available evidence rules it out. A named `TERMAGE_PROTOCOL` takes priority.
