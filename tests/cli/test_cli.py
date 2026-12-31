"""Black-box tests for the installed or build-tree CLI."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

EXE = sys.argv.pop(1)
ROOT = Path(__file__).resolve().parents[2]
IMAGE = ROOT / "samples/data/building.jpg"


def run_cli(*args, data=None, env=None):
    clean = {k: v for k, v in os.environ.items() if not k.startswith("TERMAGE_")}
    if env:
        clean.update(env)
    return subprocess.run([EXE, *map(str, args)], input=data, capture_output=True, check=False,
                          env=clean, timeout=20)


class CliTests(unittest.TestCase):
    def test_help_version(self):
        self.assertIn(b"stream FILE", run_cli("--help").stdout)
        self.assertTrue(run_cli("--version").stdout.startswith(b"termage "))

    def test_invalid_arguments(self):
        for args in [("unknown",), ("image",), ("image", IMAGE, "--cols", "0"),
                     ("image", IMAGE, "--renderer", "bogus"), ("doctor", "--unknown"),
                     ("stream", "-", "--width", "2"),
                     ("config", "check", "--padding", "1,0,0,0")]:
            with self.subTest(args=args):
                self.assertEqual(run_cli(*args).returncode, 2)

    def test_config_file_precedence(self):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / "termage.conf"
            config.write_text("renderer=blockfit\ncols=20\ncell-dither=fs\n", encoding="utf8")
            result = run_cli("config", "show", "--config", config, "--cols", "40", "--json")
            settings = json.loads(result.stdout)
            self.assertEqual(settings["renderer"], "blockfit")
            self.assertEqual(settings["cols"], 40)
            self.assertEqual(settings["cell_dither"], "fs")
            config.write_text("cols=nope\n", encoding="utf8")
            self.assertEqual(run_cli("config", "check", "--config", config).returncode, 2)

    def test_kitty_zlib_level(self):
        for level in range(1, 10):
            with self.subTest(level=level):
                result = run_cli("config", "check", "--kitty-zlib-level", level)
                self.assertEqual(result.returncode, 0, result.stderr)
        for level in ("0", "10", "bogus", ""):
            with self.subTest(level=level):
                result = run_cli("config", "check", f"--kitty-zlib-level={level}")
                self.assertEqual(result.returncode, 2, result.stderr)

    def test_environment_validation(self):
        result = run_cli("config", "check", "--json", env={"TERMAGE_PROTOCOL": "bogus"})
        self.assertEqual(result.returncode, 1)
        self.assertFalse(json.loads(result.stdout)["valid"])
        result = run_cli("doctor", "--json", "--no-probe", "--cell-size", "9x18")
        self.assertTrue(json.loads(result.stdout)["valid"])
        result = run_cli("config", "check", "--json", env={"TERMAGE_PROTOCOL": "dotcell"})
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(json.loads(result.stdout)["valid"])
        result = run_cli("config", "show", "--json", "--renderer", "dotcell")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["renderer"], "dotcell")
        result = run_cli("config", "check", "--json", env={"TERMAGE_PROTOCOL": "dot-cell"})
        self.assertEqual(result.returncode, 1)
        self.assertFalse(json.loads(result.stdout)["valid"])
        self.assertEqual(run_cli("config", "show", "--renderer", "dot-cell").returncode, 2)

    def test_info_and_render(self):
        info = json.loads(run_cli("info", IMAGE, "--json").stdout)
        self.assertEqual(info["format"], "jpeg")
        self.assertGreater(info["width"], 0)
        renderers = ["halfblock", "blockfit", "dotcell", "sixel"]
        if os.name != "nt":
            renderers += ["iterm2", "kitty"]
        for renderer in renderers:
            with self.subTest(renderer=renderer):
                result = run_cli("image", IMAGE, "--renderer", renderer, "--cols", "12")
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertTrue(result.stdout)
        self.assertNotEqual(run_cli("info", "-", data=b"invalid").returncode, 0)
        self.assertNotEqual(run_cli("image", ROOT / "missing-file").returncode, 0)

    def test_output_and_pinned_format(self):
        with tempfile.TemporaryDirectory() as directory:
            out = Path(directory) / "render.bin"
            result = run_cli("image", IMAGE, "--renderer", "halfblock", "--cols", "8",
                             "--output", out, "--format", "jpeg")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(out.read_bytes())
        self.assertNotEqual(run_cli("info", IMAGE, "--format", "png").returncode, 0)

    def test_raw_stream(self):
        args = ("stream", "-", "--width", "2", "--height", "2", "--fps", "1000",
                "--renderer", "halfblock")
        result = run_cli(*args, data=bytes([255, 0, 0, 255]) * 8)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(result.stdout)
        self.assertNotEqual(run_cli(*args, data=b"short").returncode, 0)

    def test_animation(self):
        result = run_cli("play", ROOT / "tests/fixtures/gif/animated.gif",
                         "--renderer", "halfblock", "--cols", "8", "--loops", "1")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(result.stdout)

    @unittest.skipIf(os.name == "nt", "POSIX pseudo-terminal")
    def test_terminal_output_restores_mode(self):
        import pty
        import termios
        master, slave = pty.openpty()
        try:
            before = termios.tcgetattr(slave)
            result = subprocess.run([EXE, "image", str(IMAGE), "--renderer", "halfblock",
                                     "--cols", "2", "--no-probe"], stdout=slave, check=False,
                                    stderr=subprocess.PIPE, timeout=10)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(termios.tcgetattr(slave), before)
            self.assertIn(b"\x1b[", os.read(master, 4096))
        finally:
            os.close(master)
            os.close(slave)


if __name__ == "__main__":
    unittest.main()
