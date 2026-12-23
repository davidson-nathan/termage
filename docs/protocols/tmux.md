# Render images through tmux

Graphics escape sequences reach the outer terminal when tmux allows passthrough.
Enable [passthrough](#required-tmux-settings) before using a graphics protocol.
After a successful probe, Termage can select graphics and use Kitty Unicode
placeholders to keep images aligned with the tmux grid.

Text-cell renderers work through tmux using ordinary terminal colors and
Unicode. If detection finds no usable graphics or environment candidate, Termage
uses BlockFit. A GNU Screen session identified by `STY` uses Halfblock. See
[text-cell commands](../renderers.md#display-images-without-a-graphics-protocol).

## Required tmux settings

```tmux
set -g allow-passthrough on
```

Prefer tmux 3.3 or newer. Without passthrough, tmux discards Kitty, iTerm2, and
SIXEL graphics. BlockFit, Dot-cell, and Halfblock still work as text, subject to
the outer terminal font's glyph coverage.
