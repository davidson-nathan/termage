# iTerm2 inline images and OSC 1337

Termage draws inline images with OSC 1337. It can send the original bytes for
PNG, JPEG, single-frame GIF, and single-frame WebP. Unmodified GIF and WebP
animations can also be sent once for terminal-driven playback.

Termage generates a PNG for multi-frame containers loaded through the still
API, resized or offset placements, oversized payloads, loop-count overrides,
and frames modified after loading. For supported hosts and
required terminal settings, see [Terminal compatibility](../terminals.md).

## Placement and image clearing

Exact stretched placements send width and height in terminal cells. Other
placements can use automatic sizing. Use `TERMAGE_PROTOCOL=iterm2` to force OSC
1337 in a compatible terminal.

`termage_clear_screen` and `termage_clear_region` clear terminal text. OSC 1337
has no image-deletion command that Termage can use to remove an image.
