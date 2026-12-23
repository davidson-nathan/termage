# Compare terminal renderers with the image gallery

The C gallery displays six bundled images across two rows. Use automatic
detection to see the selected renderer, or force a renderer to compare image
quality and placement across terminals.

## Run the gallery and select a renderer

From the repository root, run the gallery in an interactive terminal:

```sh
./scripts/gallery.sh
```

The script builds the C example and uses the bundled images. To select a
renderer explicitly, set `TERMAGE_PROTOCOL`:

```sh
TERMAGE_PROTOCOL=kitty ./scripts/gallery.sh
TERMAGE_PROTOCOL=iterm2 ./scripts/gallery.sh
TERMAGE_PROTOCOL=sixel ./scripts/gallery.sh
TERMAGE_PROTOCOL=halfblock ./scripts/gallery.sh
TERMAGE_PROTOCOL=blockfit ./scripts/gallery.sh
TERMAGE_PROTOCOL=dot-cell ./scripts/gallery.sh
```

The terminal must support the selected protocol. Omit `TERMAGE_PROTOCOL` to let
termage detect the available renderer. Use `./scripts/gallery.sh --help` for
layout and SIXEL dithering options. To set each of the four top-row image
canvases to 18 by 10 cells, run:

```sh
./scripts/gallery.sh 18 10
```

The two feature images remain larger. The width and height arguments apply to
the top-row canvases in terminal cells.

## Compare graphics and text-cell output

Kitty, iTerm2, and SIXEL draw bitmap graphics. Halfblock, BlockFit, and Dot-cell
draw colored text cells. See [Renderer settings](renderers.md) for glyph and
color options.

SIXEL uses raster bands that may extend up to five pixels below the requested
image height. The gallery repaints each caption strip after drawing so the label
background remains consistent. See the
[SIXEL protocol notes](protocols/sixel.md) for details.
