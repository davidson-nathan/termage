"""Render captured Windows console cells for inspection (requires Pillow)."""
import argparse
import json
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

parser = argparse.ArgumentParser()
parser.add_argument("directory", type=Path)
args = parser.parse_args()
directory = args.directory
font = ImageFont.truetype(r"C:\Windows\Fonts\consola.ttf", 20)
cw, ch = 12, 24
source = Image.new("RGB", (32, 32))
source.putdata([(x * 8, y * 8, ((x // 8 + y // 8) % 2) * 255)
                for y in range(32) for x in range(32)])
source.save(directory / "original.png")
previews = []
for name in ("halfblock", "blockfit", "dot-cell"):
    data = json.loads((directory / f"{name}.json").read_text())
    palette = [tuple(c) for c in data["palette"]]
    image = Image.new("RGB", (16 * cw, 8 * ch))
    draw = ImageDraw.Draw(image)
    for y, row in enumerate(data["rows"]):
        for x, (glyph, attr) in enumerate(row):
            left, top = x * cw, y * ch
            fg, bg = palette[attr & 15], palette[(attr >> 4) & 15]
            draw.rectangle((left, top, left + cw - 1, top + ch - 1), fill=bg)
            # Render each glyph in its own tile to prevent overlap.
            tile = Image.new("RGB", (cw, ch), bg)
            ImageDraw.Draw(tile).text((0, 0), chr(glyph), font=font, fill=fg)
            image.paste(tile, (left, top))
    image.save(directory / f"{name}.png")
    previews.append((name, image))
comparison = Image.new("RGB", (16 * cw, 3 * (8 * ch + 24)), "white")
draw = ImageDraw.Draw(comparison)
for i, (name, image) in enumerate(previews):
    top = i * (8 * ch + 24)
    draw.text((4, top + 3), name, fill="black")
    comparison.paste(image, (0, top + 24))
comparison.save(directory / "comparison.png")
