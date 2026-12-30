import base64
import io
import unittest

from PIL import Image
from protocols import decode_iterm2, decode_kitty, decode_sixel
from run import measure, rasterize, read_cells


class QualityTests(unittest.TestCase):
    def test_cell_cursor_and_colors(self):
        cells = read_cells("\x1b[38;2;255;0;0;48;2;0;0;0m▀▀\x1b[0m\x1b[2D\x1bD"
                           "\x1b[32;40m▀▀", 2, 2)
        image = rasterize(cells, 8, 16)
        self.assertEqual(image.getpixel((0, 0)), (255, 0, 0))
        self.assertEqual(image.getpixel((0, 8)), (0, 0, 0))
        self.assertEqual(image.getpixel((0, 16)), (0, 128, 0))

    def test_iterm(self):
        buf = io.BytesIO()
        Image.new("RGB", (1, 1), "red").save(buf, format="PNG")
        frame = b"\x1b]1337;File=inline=1:" + base64.b64encode(buf.getvalue()) + b"\x07"
        self.assertEqual(decode_iterm2(frame).getpixel((0, 0)), (255, 0, 0, 255))

    def test_kitty(self):
        frame = b"\x1b_Ga=T,f=24,s=1,v=1;" + base64.b64encode(bytes([1,2,3])) + b"\x1b\\"
        self.assertEqual(decode_kitty(frame).getpixel((0, 0)), (1,2,3,255))

    def test_sixel(self):
        frame = b'\x1bP0;1q"1;1;1;1#0;2;100;0;0@\x1b\\'
        self.assertEqual(decode_sixel(frame).getpixel((0, 0)), (255,0,0,255))

    def test_metric(self):
        a = Image.new("RGB", (1,1), (0,0,0))
        b = Image.new("RGB", (1,1), (10,10,10))
        metrics, _ = measure(a,b)
        self.assertEqual(metrics, {"mae":10, "rmse":10})


if __name__ == "__main__":
    unittest.main()
