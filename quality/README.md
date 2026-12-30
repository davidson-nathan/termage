# Rendering quality tools

Developer-only tools for comparing image quality. Normal library builds, public
headers, bindings and installation do not depend on this directory. The
`experiments/` and `results/` directories are ignored. Keep local algorithm
implementations and protocol adapters in `experiments/`.

## Build and run

Requires CMake, a C compiler, Python 3 and Pillow (`python3 -m pip install Pillow`
in a virtual environment).

```sh
cmake -S . -B build-quality -DTERMAGE_BUILD_QUALITY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-quality --target quality_capture
python3 quality/run.py --renderer dotcell --suite quick
python3 quality/run.py --renderer blockfit --suite synthetic
python3 quality/run.py --renderer sixel --suite photos
python3 quality/run.py --renderer halfblock --image /path/to/photo.png
```

Open the printed report path in a browser. Each run creates a fresh directory
under `quality/results/` with the reference, raw output, reconstructed preview,
absolute difference, CSV and JSON metrics. Use repeated `--image` arguments for
custom datasets. `--output` accepts a new directory and refuses existing ones.
Use `--capture` to select a different build of the capture executable.

```sh
python3 quality/run.py --renderer dotcell --variants baseline,production \
  --baseline-capture /path/to/older-build/quality/quality_capture
```

The older build must expose the same capture command interface. Build it from
a separate checkout with the harness available.

## Local experiments

Create `quality/experiments/my-algorithm/experiment.json` with

```json
{
  "name": "my-algorithm",
  "renderer": "dotcell",
  "command": ["python3", "adapter.py"]
}
```

The command runs in the manifest directory. It receives one JSON request on
stdin, with `input` (absolute source path), `output_dir` (absolute directory),
`cols`, `rows`, `cell_width`, `cell_height`, `depth`, and `renderer`.
Write `preview.png` into the output directory and exit successfully. Its size
must equal columns times cell width by rows times cell height. Save the actual
encoded output there as well, for example `output.ansi` or `output.bin`.
The adapter owns encoding and decoding for any experimental protocol. It can
invoke a C executable, a script, or another local tool. Commands execute with
your user permissions, so use trusted adapters.

For a new renderer or protocol, give `renderer` any descriptive name. Compare
multiple experimental variants even before a production implementation exists.

```sh
python3 quality/run.py --list
python3 quality/run.py --renderer dotcell --variants production,my-algorithm \
  --image samples/data/building.jpg --cell 8x16
python3 quality/run.py --variants first-protocol,second-protocol --suite photos
```

The last command requires local manifests with those names. The selected
`--renderer` applies to the production and baseline variants. A local
`ppm-demo` adapter may be present as an example; ignored files are local and
will not be included in a checkout.

## Interpretation and limitations

Cell previews use approximate Unicode geometry by default, including
Braille dots and shade patterns. Supply `--font /path/to/monospace.ttf` to
rasterize glyphs with Pillow. Font rendering can differ from the terminal's
fallback fonts and native block drawing. The requested cell dimensions are
passed to Termage through `TERMAGE_CELL`.

Kitty, iTerm2 and SIXEL still-image payloads are decoded by the harness.
Decoders cover the subsets emitted by Termage, and are not general terminal
emulators. Bitmap previews are resized to the comparison canvas. Actual
terminal scaling, placement and transparency behavior can differ.

The reference is composited over black and stretched to the requested canvas
using box resampling. MAE and RMSE use RGB channel values on that canvas.
They provide diagnostics and can favor smooth output over visually pleasing
detail. Inspect previews at native scale and compare actual terminal
screenshots before selecting an algorithm. A preview supplied by an adapter
is only as accurate as its decoder or rasterizer.

## Checks

```sh
python3 -m unittest discover -s quality -p 'test_*.py'
```

The harness supports still images. Animation metrics, SSIM, automated
screenshot capture and font-aware cell inspection remain future extensions.

## Retain and promote results

Every run generates local images and reports under the ignored `quality/results/`
directory. Promote only the runs worth retaining in Git.

```sh
python3 quality/manage.py keep quality/results/RUN
python3 quality/manage.py promote quality/results/RUN --name dotcell-adaptive \
  --notes "Reduced visible texture on the building image."
python3 quality/manage.py list
```

`keep` creates a local `.keep` marker. There is currently no automatic cleanup
command. Promotion copies metrics and metadata into
`quality/baselines/YYYY-MM-DD/NAME/`, using the run's UTC date. Older runs
without a timestamp use the UTC modification date of `results.json`.
Each folder contains `manifest.json`, `metrics.csv` and `summary.md`.
Existing names on the same date are protected from overwrite. Edit the summary
to record your visual assessment before committing.

Promoted text files are eligible for Git tracking. Generated images, raw output,
local experiments and reports remain ignored by default. Promotion does not
stage or commit files. Experiment file hashes are recorded when available,
but recovering the implementation requires retaining its source separately.

For example, multiple results on one day and a later run would be organized as

```text
quality/baselines/
  2026-12-30/
    blockfit-building/
    dotcell-synthetic/
    halfblock-gradient/
  YYYY-MM-DD/
    another-experiment/
```
