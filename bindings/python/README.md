# Termage for Python

`termage` is an out-of-line cffi API-mode binding for CPython 3.10+ and PyPy.
It builds the bundled Termage C amalgamation locally and requires a C compiler.

```sh
python -m pip install .
```

```python
import termage

with termage.Context() as context:
    image = context.load_file("picture.png")
    try:
        context.draw(image, termage.Placement(cols=40))
        context.flush()
    finally:
        image.close()
```

Contexts are not thread-safe. Serialize access or use one context per thread.
Write callbacks receive immutable `bytes`; exceptions are captured and reported
as `TermageIoError` on the next native operation. Images may outlive contexts,
but animations and surfaces must be closed before their parent context.
Finite animation playback uses host-clock `play()` and `tick()` deadlines.
Streaming animation uses bounded native queues and copied frame submissions.
