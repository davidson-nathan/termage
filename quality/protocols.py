"""Decoders for the subsets emitted by Termage's still-image backends."""
import base64
import io
import re
import zlib

from PIL import Image


def decode_iterm2(data):
    match = re.fullmatch(rb'\x1b\]1337;[^:]*:([A-Za-z0-9+/=]+)(?:\x07|\x1b\\)', data)
    if not match:
        raise ValueError("unsupported iTerm2 frame")
    with Image.open(io.BytesIO(base64.b64decode(match[1], validate=True))) as image:
        return image.convert("RGBA")


def decode_kitty(data):
    frames = re.findall(rb'\x1b_G([^;]*);([A-Za-z0-9+/=]*)\x1b\\', data)
    if not frames:
        raise ValueError("missing Kitty frames")
    options = dict(item.split(b"=", 1) for item in frames[0][0].split(b",") if b"=" in item)
    payload = base64.b64decode(b"".join(frame[1] for frame in frames), validate=True)
    if options.get(b"o") == b"z":
        payload = zlib.decompress(payload)
    fmt = options.get(b"f")
    if fmt == b"100":
        with Image.open(io.BytesIO(payload)) as image:
            return image.convert("RGBA")
    mode = {b"24":"RGB", b"32":"RGBA"}.get(fmt)
    if mode is None:
        raise ValueError("unsupported Kitty format")
    return Image.frombytes(mode, (int(options[b"s"]), int(options[b"v"])), payload).convert("RGBA")


def decode_sixel(data):
    if not data.startswith(b"\x1bP") or not data.endswith(b"\x1b\\"):
        raise ValueError("unsupported SIXEL envelope")
    body = data[data.index(b"q")+1:-2].decode("ascii").replace(" ", "")
    palette = {0:(0,0,0)}
    pixels = {}
    x = y = color = width = height = 0
    i = 0
    while i < len(body):
        c = body[i]; i += 1
        if c in '#"':
            m = re.match(r'[0-9;]*', body[i:])
            values = [int(v) for v in m[0].split(";") if v]
            i += len(m[0])
            if c == '"':
                if len(values) >= 4: width, height = values[2:4]
            elif values:
                color = values[0]
                if len(values) == 5 and values[1] == 2:
                    palette[color] = tuple(round(min(100,v)*255/100) for v in values[2:])
                elif len(values) > 1:
                    raise ValueError("unsupported SIXEL palette")
        elif c == '$': x = 0
        elif c == '-': x = 0; y += 6
        else:
            repeat = 1
            if c == '!':
                m = re.match(r'[0-9]+', body[i:])
                if not m: raise ValueError("invalid SIXEL repeat")
                repeat = int(m[0]); i += len(m[0])
                c = body[i]; i += 1
            if not '?' <= c <= '~' or repeat > 100000:
                raise ValueError("unsupported SIXEL command")
            bits = ord(c)-63
            for xx in range(x, x+repeat):
                for dy in range(6):
                    if bits & (1 << dy):
                        pixels[xx,y+dy] = palette[color]
            x += repeat
    if not width or not height or width*height > 100_000_000:
        raise ValueError("invalid SIXEL raster dimensions")
    image = Image.new("RGB", (width,height))
    for (xx,yy), rgb in pixels.items():
        if xx < width and yy < height: image.putpixel((xx,yy), rgb)
    return image.convert("RGBA")


DECODERS = {"kitty":decode_kitty, "iterm2":decode_iterm2, "sixel":decode_sixel}
