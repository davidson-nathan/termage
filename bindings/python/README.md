# Termage for Python

The `termage` package provides a cffi API-mode binding for CPython 3.10+
and PyPy on Unix. It builds the bundled C library locally, so installation
requires a C compiler.

## Install from a checkout

From the repository root, run

```sh
python -m pip install ./bindings/python
```

For an editable development install, add `-e` before the path.
The native `c_version()` value matches the Python distribution version.

## Display an image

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

Run this example in an interactive terminal. Replace `picture.png` with a local
image path. To run the repository's viewer instead, use

```sh
TERMAGE_PROTOCOL=halfblock python samples/python/showpng.py samples/data/gradient.png 20
```

## Resource and threading rules

- Contexts are not thread-safe. Serialize access or use one context per thread.
- Write callbacks receive immutable `bytes`. Exceptions are captured and
  reported as `TermageIoError` on the next native operation.
- Images may outlive their context. Close animations and surfaces before
  closing their parent context.
- `detect()` blocks while probing. Finite animations use host-clock deadlines
  with `play()` and `tick()`. Streaming animations use bounded queues.

See the [language quickstarts](../../docs/bindings.md#python) and
[embedding guide](../../docs/embedding.md) for playback and surface examples.
