# Halfblock golden fixtures

These fixtures provide the input image and exact output bytes used by
[`test_halfblock.c`](../../unit/test_halfblock.c).

| File | Purpose |
| --- | --- |
| `halfblock_quad.png` | 2×2 RGBA image with red and lime above blue and white, used for PNG-to-draw tests. |
| `truecolor_2x1.bin` | Truecolor SGR output for two columns and one row, with two pixels per cell. |
| `xterm256_2x1.bin` | The same layout with `color_depth_hint = 256`. |
| `xterm16_2x1.bin` | The same layout with `color_depth_hint = 16`. |
| `truecolor_collapse_2x1.bin` | Identical adjacent cells share one SGR sequence. |

## Regenerate

From the repository root, run

```sh
python3 tools/gen_fixtures.py
git diff -- tests/fixtures
```

The generator also writes PNG decoder fixtures under `tests/fixtures/png/`.
Update the generator when changing expected output, then review the generated
files alongside the unit tests.
