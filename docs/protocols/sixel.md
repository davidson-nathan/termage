# SIXEL raster output, placement, and scrolling

Termage sends SIXEL images as six-pixel raster bands.

## Placement and palette

A stretched SIXEL image may extend up to five pixels below its requested
height. Leave a cell of space before placing other graphics underneath it.
SIXEL raster attributes specify nominal dimensions without clipping encoded
pixels. The gallery reserves space and repaints separators after each graphic.

SIXEL graphics are raster data and do not preserve the terminal's text-cell
background styling. Raster bands can extend below the requested image height, so
cells in the caption line may be affected even when the image itself looks
correct. Applications that place text or colored cells directly below a SIXEL
image should repaint that area after drawing the image. The gallery example
repaints each full caption strip with its card background before writing the
label; this keeps label backgrounds consistent with Kitty, iTerm2, and
half-block output.

## Keep text aligned after scrolling

When the resolved environment looks like a scrolling multiplexer (`TMUX`, `STY`,
`TERM=screen*`, or `TERM=tmux*`), SIXEL drawing may make the terminal scroll
before it places a graphic. The backend attempts compensation only when all of
the following are true:

1. output uses a direct, readable/writable tty file descriptor (a write-only
   stdout may use `/dev/tty` only when it names the same tty);
1. the tty answers a bounded `CSI 6 n` query with a valid cursor report; and
1. the grid height is known and the graphic fits within that viewport.

For a graphic that would cross the bottom, termage emits a bounded CNL/CUU/CHA
prefix before the already-complete SIXEL payload. This moves the cursor through
the scroll region, then returns it to the first row that can contain the
graphic. No absolute CUP is used, so the caller's column and surrounding text
remain owned by the caller.

For callback sinks, pipes, files, silent contexts, unreadable ttys, failed or
timed-out queries, unknown grids, and graphics taller than the viewport, Termage
emits the usual SIXEL bytes. An eligible tty may still receive the cursor query.
Compensation is best effort and does not cause an otherwise valid draw to fail.

## Known terminal differences

Terminal handling can vary with cell metrics, scroll-region modes, SIXEL aspect
defaults, palette interpretation, and multiplexer passthrough.

`--dither` enables Floyd–Steinberg palette remapping for SIXEL only. It has no
effect on halfblock, iTerm2, or Kitty graphics output. The default remains off
for stable, low-bandwidth output and terminal compatibility.
