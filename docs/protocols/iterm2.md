# iTerm2 inline images and OSC 1337

Termage draws inline images using OSC 1337. PNG, JPEG, single-frame GIF, and
single-frame WebP can reuse the original encoded bytes. Unmodified GIF and
WebP animations are sent once through the same original-byte path, so the
terminal drives playback. Multi-frame containers loaded through the still API,
resized or offset placements, oversized payloads, loop-count overrides, and
post-load frame mutations fall back to a generated PNG. For supported hosts and
required terminal settings, see [Terminal compatibility](../terminals.md).

## Placement and image clearing

Exact stretched placements send width and height in terminal cells. Other
placements can use automatic sizing. Use `TERMAGE_PROTOCOL=iterm2` to force OSC
1337 in a compatible terminal.

`termage_clear_screen` and `termage_clear_region` clear terminal text. OSC 1337
has no image-deletion command that Termage can use to remove an image.
