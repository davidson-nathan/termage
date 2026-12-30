#!/usr/bin/env python3
"""Local rendering quality comparisons. Requires Pillow."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from datetime import datetime, timezone
from html import escape
from PIL import Image, ImageDraw, ImageFont, ImageChops, ImageStat
from protocols import DECODERS

ROOT = Path(__file__).resolve().parents[1]
HERE = Path(__file__).resolve().parent
BUILTINS = ("halfblock", "dotcell", "blockfit")
BITS = ((0, 3), (1, 4), (2, 5), (6, 7))
CSI = re.compile(r"\x1b\[([0-9;?]*)([ -/]*)([@-~])")
PALETTE = [(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),(192,192,192),
           (128,128,128),(255,0,0),(0,255,0),(255,255,0),(0,0,255),(255,0,255),(0,255,255),(255,255,255)]


def palette256(n):
    if n < 16:
        return PALETTE[n]
    if n < 232:
        levels = (0, 95, 135, 175, 215, 255)
        n -= 16
        return levels[n//36], levels[n//6 % 6], levels[n % 6]
    return (8 + (n-232)*10,) * 3


def read_cells(data, cols, rows):
    """Parse the SGR and cursor subset emitted by the cell backends."""
    cells = [[None for _ in range(cols)] for _ in range(rows)]
    fg, bg = (255,255,255), (0,0,0)
    x = y = 0
    i = 0
    while i < len(data):
        match = CSI.match(data, i)
        if match:
            raw, _, op = match.groups()
            nums = [int(v or 0) for v in raw.split(";")] if raw else [0]
            n = nums[0] or 1
            if op == "m":
                j = 0
                while j < len(nums):
                    v = nums[j]
                    if v == 0:
                        fg, bg = (255,255,255), (0,0,0)
                    elif v in (38, 48):
                        mode = nums[j+1]
                        if mode == 2:
                            color = tuple(nums[j+2:j+5]); j += 4
                        elif mode == 5:
                            color = palette256(nums[j+2]); j += 2
                        else:
                            raise ValueError("unsupported SGR color")
                        if v == 38: fg = color
                        else: bg = color
                    elif 30 <= v <= 37: fg = PALETTE[v-30]
                    elif 40 <= v <= 47: bg = PALETTE[v-40]
                    elif 90 <= v <= 97: fg = PALETTE[v-90+8]
                    elif 100 <= v <= 107: bg = PALETTE[v-100+8]
                    else: raise ValueError(f"unsupported SGR {v}")
                    j += 1
            elif op == "D": x -= n
            elif op == "C": x += n
            elif op == "A": y -= n
            elif op == "B": y += n
            elif op == "G": x = n-1
            elif op in ("H", "f"):
                y = n-1
                x = (nums[1] or 1)-1 if len(nums) > 1 else 0
            else: raise ValueError(f"unsupported CSI {op}")
            i = match.end()
            continue
        if data.startswith("\x1bD", i):
            y += 1; i += 2; continue
        ch = data[i]; i += 1
        if ch == "\r": x = 0; continue
        if ch == "\n": y += 1; x = 0; continue
        if ch == "\x1b": raise ValueError("unsupported escape")
        if 0 <= x < cols and 0 <= y < rows:
            cells[y][x] = (ch, fg, bg)
        x += 1
    return cells


def rasterize(cells, cw, ch, font_path=None):
    rows, cols = len(cells), len(cells[0])
    out = Image.new("RGB", (cols*cw, rows*ch))
    font = ImageFont.truetype(str(font_path), ch) if font_path else None
    for y, row in enumerate(cells):
        for x, cell in enumerate(row):
            if cell is None:
                raise ValueError(f"missing output cell {x},{y}")
            glyph, fg, bg = cell
            tile = Image.new("RGB", (cw,ch), bg)
            draw = ImageDraw.Draw(tile)
            if font:
                # Fit the font's monospaced advance and baseline into the cell.
                box = font.getbbox("M")
                layer = Image.new("L", (max(1, round(font.getlength("M"))), ch), 0)
                ImageDraw.Draw(layer).text((0, -box[1]), glyph, font=font, fill=255)
                tile.paste(fg, (0,0), layer.resize((cw,ch), Image.Resampling.LANCZOS))
            else:
                cp = ord(glyph)
                if 0x2800 <= cp <= 0x28ff:
                    mask = cp-0x2800
                    for dy in range(4):
                        for dx in range(2):
                            if mask & (1 << BITS[dy][dx]):
                                cx, cy = (dx+.5)*cw/2, (dy+.5)*ch/4
                                rx, ry = cw*.15, ch*.075
                                draw.ellipse((round(cx-rx),round(cy-ry),round(cx+rx)-1,round(cy+ry)-1), fill=fg)
                elif cp == 32: pass
                elif cp == 0x2588: draw.rectangle((0,0,cw-1,ch-1), fill=fg)
                elif cp == 0x2580: draw.rectangle((0,0,cw-1,ch//2-1), fill=fg)
                elif cp == 0x2584: draw.rectangle((0,ch//2,cw-1,ch-1), fill=fg)
                elif 0x2581 <= cp <= 0x2587:
                    draw.rectangle((0,ch-round(ch*(cp-0x2580)/8),cw-1,ch-1), fill=fg)
                elif 0x2589 <= cp <= 0x258f:
                    draw.rectangle((0,0,round(cw*(0x2590-cp)/8)-1,ch-1), fill=fg)
                elif cp == 0x2590: draw.rectangle((cw//2,0,cw-1,ch-1), fill=fg)
                elif cp in (0x2591,0x2592,0x2593):
                    for yy in range(ch):
                        for xx in range(cw):
                            if (xx+2*yy) % 4 < cp-0x2590:
                                draw.point((xx,yy), fill=fg)
                elif cp in (0x2596,0x2597,0x2598,0x2599,0x259a,0x259b,0x259c,0x259d,0x259e,0x259f):
                    masks = {0x2596:4,0x2597:8,0x2598:1,0x2599:13,0x259a:9,0x259b:7,
                             0x259c:11,0x259d:2,0x259e:6,0x259f:14}
                    for q in range(4):
                        if masks[cp] & (1<<q):
                            xx, yy = q%2*cw//2, q//2*ch//2
                            draw.rectangle((xx,yy,xx+cw//2-1,yy+ch//2-1), fill=fg)
                else: raise ValueError(f"unsupported glyph U+{cp:04X}; supply --font")
            out.paste(tile, (x*cw,y*ch))
    return out


def measure(ref, image):
    if ref.size != image.size:
        raise ValueError(f"preview size {image.size} differs from reference {ref.size}")
    diff = ImageChops.difference(ref, image.convert("RGB"))
    stat = ImageStat.Stat(diff)
    mse = sum(v*v for v in stat.rms)/3
    return {"mae": sum(stat.mean)/3, "rmse": mse**.5}, diff


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--capture", type=Path, default=ROOT/"build-quality/quality/quality_capture")
    p.add_argument("--baseline-capture", type=Path, help="optional historical quality_capture executable")
    p.add_argument("--suite", choices=("quick", "photos", "synthetic"), default="quick")
    p.add_argument("--image", type=Path, action="append")
    p.add_argument("--renderer", choices=BUILTINS + tuple(DECODERS), default="dotcell")
    p.add_argument("--variants", default="production", help="production or names from experiments/<name>/experiment.json")
    p.add_argument("--experiments", type=Path, default=HERE/"experiments")
    p.add_argument("--cols", type=int, default=80)
    p.add_argument("--rows", type=int, default=24)
    p.add_argument("--cell", default="8x16")
    p.add_argument("--depth", type=int, choices=(16,256,24), default=24)
    p.add_argument("--font", type=Path)
    p.add_argument("--output", type=Path)
    p.add_argument("--list", action="store_true")
    a = p.parse_args()
    manifests = {}
    for path in sorted(a.experiments.glob("*/experiment.json")):
        m = json.loads(path.read_text())
        name = m["name"]
        if name in ("production", "baseline") or name in manifests:
            p.error(f"duplicate or reserved experiment name {name}")
        manifests[name] = (path, m)
    if a.list:
        print("production:", ", ".join(BUILTINS), "kitty, iterm2, sixel")
        for name, (_, m) in manifests.items(): print(name, m.get("renderer", "custom"))
        return
    try: cw, ch = map(int, a.cell.split("x"))
    except ValueError: p.error("cell must be WIDTHxHEIGHT")
    if min(cw,ch,a.cols,a.rows) <= 0: p.error("dimensions must be positive")
    variants = a.variants.split(",")
    for v in variants:
        if v == "baseline" and a.baseline_capture: continue
        if v != "production" and v not in manifests: p.error(f"unknown variant {v}")
    images = a.image or {
        "quick": [ROOT/"samples/data/building.jpg", ROOT/"samples/data/gradient.png"],
        "photos": [ROOT/"samples/data"/n for n in ("building.jpg","baboon.jpg","butterfly.jpg","fruits.jpg","home.jpg")],
        "synthetic": []
    }[a.suite]
    out = a.output or HERE/"results"/datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    out.mkdir(parents=True, exist_ok=False)
    if a.suite == "synthetic" and not a.image:
        from fixtures import generate
        images = generate(out/"fixtures")
    records = []
    for index, source in enumerate(images):
        folder = out/str(index); folder.mkdir()
        with Image.open(source) as im:
            ref = im.convert("RGBA")
            base = Image.new("RGBA", ref.size, (0,0,0,255)); base.alpha_composite(ref)
            ref = base.convert("RGB").resize((a.cols*cw,a.rows*ch), Image.Resampling.BOX)
        ref.save(folder/"reference.png")
        for number, variant in enumerate(variants):
            dest = folder/str(number); dest.mkdir()
            if variant in ("production", "baseline"):
                env = {k:v for k,v in os.environ.items() if not k.startswith("TERMAGE_")}
                env["TERMAGE_CELL"] = a.cell
                capture = a.baseline_capture if variant == "baseline" else a.capture
                subprocess.run([str(capture.resolve()), a.renderer, str(source.resolve()), str(a.cols),
                                str(a.rows), str(a.depth), str((dest/"output.raw").resolve())],
                               check=True, env=env)
                raw = (dest/"output.raw").read_bytes()
                if a.renderer in DECODERS:
                    rgba = DECODERS[a.renderer](raw)
                    bg = Image.new("RGBA", rgba.size, (0,0,0,255))
                    bg.alpha_composite(rgba)
                    preview = bg.convert("RGB").resize(ref.size, Image.Resampling.BOX)
                else:
                    cells = read_cells(raw.decode("utf-8"), a.cols, a.rows)
                    preview = rasterize(cells, cw, ch, a.font)
            else:
                path, manifest = manifests[variant]
                request = {"input": str(source.resolve()), "output_dir": str(dest.resolve()),
                           "cols": a.cols, "rows": a.rows, "cell_width": cw, "cell_height": ch,
                           "depth": a.depth, "renderer": manifest.get("renderer", variant)}
                command = manifest["command"]
                subprocess.run(command, cwd=path.parent, input=json.dumps(request), text=True, check=True)
                with Image.open(dest/"preview.png") as im: preview = im.convert("RGB")
            preview.save(dest/"preview.png")
            metrics, diff = measure(ref, preview)
            diff.save(dest/"difference.png")
            records.append({"image": str(source), "sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
                            "variant": variant, "renderer": a.renderer if variant in ("production", "baseline") else manifests[variant][1].get("renderer", variant),
                            "reference": f"{index}/reference.png", "preview": f"{index}/{number}/preview.png", "difference": f"{index}/{number}/difference.png", **metrics})
    experiment_hashes = {}
    for variant in variants:
        if variant in manifests:
            path, manifest = manifests[variant]
            experiment_hashes[variant] = {
                "manifest": manifest,
                "manifest_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                "files_sha256": {str(f.relative_to(path.parent)): hashlib.sha256(f.read_bytes()).hexdigest()
                    for f in sorted(path.parent.rglob("*")) if f.is_file()
                    and "__pycache__" not in f.parts}
            }
    (out/"results.json").write_text(json.dumps({"created_utc":datetime.now(timezone.utc).isoformat(),
        "experiment_metadata":experiment_hashes, "cols":a.cols,"rows":a.rows,"cell":[cw,ch],"depth":a.depth,
        "reconstruction":str(a.font) if a.font else "approximate geometry",
        "capture_sha256":hashlib.sha256(a.capture.read_bytes()).hexdigest() if a.capture.is_file() else None,
        "baseline_sha256":hashlib.sha256(a.baseline_capture.read_bytes()).hexdigest() if a.baseline_capture else None,
        "results":records}, indent=2))
    with (out/"metrics.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=records[0].keys()); writer.writeheader(); writer.writerows(records)
    cards = []
    for r in records:
        cards.append(f'<section><h2>{escape(r["image"])} — {escape(r["variant"])}</h2>'
                     f'<p>MAE {r["mae"]:.3f} · RMSE {r["rmse"]:.3f}</p>'
                     f'<div>Reference · Preview · Difference</div>'
                     f'<img alt="Reference" src="{r["reference"]}"><img alt="Preview" src="{r["preview"]}">'
                     f'<img alt="Difference" src="{r["difference"]}"></section>')
    (out/"report.html").write_text('<!doctype html><meta charset="utf-8"><title>Termage quality</title>'
        '<style>body{font:16px system-ui;background:#222;color:white}img{max-width:32%;image-rendering:pixelated;vertical-align:top}section{border-bottom:1px solid #666}</style>'
        '<h1>Termage quality</h1><p>Preview and absolute difference. Reference in each image directory.</p>' + "".join(cards))
    print(out/"report.html")


if __name__ == "__main__":
    main()
