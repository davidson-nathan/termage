from dataclasses import dataclass

from ._ffi import ffi, lib
from .errors import TermageClosedError, TermageIoError, check


@dataclass
class Config:
    write_fd: int = -1
    write_fn: object = None
    probe_timeout_ms: int = 0
    protocol_override: int = 0
    color_depth_hint: int = 0
    background_rgba: int = 0
    sixel_dither: bool = False
    cell_resolution: int = 0
    cell_dither: int = 0
    blockfit_grid: int = 0
    blockfit_glyphs: int = 0

class Context:
    def __init__(self, config=None):
        self._closed = False
        self._callback_error = None
        self._write_callback = None
        native_config = ffi.new("termage_config *") if config is not None else ffi.NULL
        if config is not None:
            c = native_config[0]
            c.write_fd = -1 if config.write_fn else config.write_fd
            if config.write_fn:
                self._write_callback = config.write_fn
                @ffi.callback("int(void *, const void *, size_t)")
                def write_cb(user, data, size):
                    try:
                        payload = bytes(ffi.buffer(data, size))
                        result = self._write_callback(payload)
                        return 0 if result is None or result == 0 else 1
                    except BaseException as exc:  # noqa: BLE001  # Translate exceptions at the C boundary.
                        self._callback_error = exc
                        return 1
                self._c_write_cb = write_cb
                c.write_fn = write_cb
            c.probe_timeout_ms = config.probe_timeout_ms
            c.protocol_override = int(config.protocol_override)
            c.color_depth_hint = config.color_depth_hint
            c.background_rgba = config.background_rgba
            c.sixel_dither = int(config.sixel_dither)
            c.cell_resolution = int(config.cell_resolution)
            c.cell_dither = int(config.cell_dither)
            c.blockfit_grid = config.blockfit_grid
            c.blockfit_glyphs = int(config.blockfit_glyphs)
        out = ffi.new("termage_context **")
        check(lib.termage_context_create(out, native_config), lib)
        self._ptr = out[0]

    def _live(self):
        if self._closed:
            raise TermageClosedError("Context is closed")

    def _check(self, status):
        if self._callback_error is not None:
            error, self._callback_error = self._callback_error, None
            raise TermageIoError(f"write callback failed: {error}", 3) from error
        check(status, lib)

    def close(self):
        if self._closed:
            return
        self._closed = True
        lib.termage_context_destroy(self._ptr)
        self._ptr = ffi.NULL
        self._write_callback = self._c_write_cb = None

    def __enter__(self):
        self._live()
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()

    def __del__(self):
        try:
            self.close()
        except BaseException:  # noqa: BLE001, S110  # Destructor cleanup is best effort.
            pass

    def protocol(self):
        self._live(); out = ffi.new("termage_protocol *")
        self._check(lib.termage_context_get_protocol(self._ptr, out))
        return int(out[0])
    @property
    def cell_metrics(self):
        self._live(); out=ffi.new("termage_cell_metrics *")
        self._check(lib.termage_context_get_cell_metrics(self._ptr,out))
        return tuple(int(getattr(out[0],n)) for n in ("cell_width_px","cell_height_px","grid_cols","grid_rows"))
    @property
    def layer_capabilities(self):
        self._live(); out=ffi.new("uint32_t *")
        self._check(lib.termage_context_get_layer_caps(self._ptr,out)); return int(out[0])

    def detect(self, tty_fd):
        self._live(); self._check(lib.termage_detect(self._ptr, tty_fd)); return self.protocol()
    def probe_begin(self):
        self._live(); self._check(lib.termage_probe_begin(self._ptr))
    def probe_feed(self, data):
        self._live(); b = bytes(data)
        self._check(lib.termage_probe_feed(self._ptr, ffi.from_buffer(b) if b else ffi.NULL, len(b)))
    def probe_end(self):
        self._live(); p = ffi.new("termage_protocol *")
        self._check(lib.termage_probe_end(self._ptr, p)); return int(p[0])
    def probe_read_passthrough(self, capacity=4096):
        self._live(); buf = ffi.new("char[]", capacity); n = ffi.new("size_t *")
        self._check(lib.termage_probe_read_passthrough(self._ptr, buf, capacity, n))
        return bytes(ffi.buffer(buf, n[0]))
    def set_protocol_auto(self):
        self._live(); self._check(lib.termage_set_protocol_auto(self._ptr))
    def set_protocol_preferred(self, protocol):
        self._live(); self._check(lib.termage_set_protocol_preferred(self._ptr, int(protocol)))
    def set_origin(self, col, row, preserve_cursor=False, synchronized_output=False):
        self._live(); o = ffi.new("termage_origin *", (col,row,int(preserve_cursor),int(synchronized_output)))
        self._check(lib.termage_set_origin(self._ptr,o))
    def flush(self):
        self._live(); self._check(lib.termage_flush(self._ptr))
    def clear_screen(self):
        self._live(); self._check(lib.termage_clear_screen(self._ptr))
    def clear_region(self, col,row,cols,rows):
        self._live(); self._check(lib.termage_clear_region(self._ptr,col,row,cols,rows))
    def draw(self, image, placement=None):
        self._live(); image._live()
        self._check(lib.termage_draw(self._ptr,image._ptr,placement._native() if placement else ffi.NULL))
    def load(self, data, kind="auto"):
        from .image import Image
        self._live(); data=bytes(data); buf=ffi.from_buffer(data) if data else ffi.NULL
        out=ffi.new("termage_image **")
        funcs={"auto":lib.termage_image_load,"png":lib.termage_image_load_png,
               "jpeg":lib.termage_image_load_jpeg,"webp":lib.termage_image_load_webp,
               "gif":lib.termage_image_load_gif}
        self._check(funcs[kind](self._ptr,buf,len(data),out)); return Image(out[0])
    def load_file(self, path, kind="auto"):
        from .image import Image
        self._live(); p=os.fsencode(path); out=ffi.new("termage_image **")
        fn=lib.termage_image_load_png_file if kind=="png" else lib.termage_image_load_file
        self._check(fn(self._ptr,p,out)); return Image(out[0])
    def create_rgba(self, pixels, width, height, stride=None):
        from .image import Image
        self._live(); pixels=bytes(pixels); stride=stride or width*4
        if len(pixels)<stride*height: raise ValueError("pixel buffer is shorter than stride * height")
        out=ffi.new("termage_image **")
        self._check(lib.termage_image_create_rgba(self._ptr,ffi.from_buffer(pixels),width,height,stride,out))
        return Image(out[0])
    def surface(self, origin=None, placement=None, *, policy=None):
        from .placement import Placement
        from .surface import Surface
        self._live()
        o=ffi.new("termage_origin *", origin if origin is not None else (0,0,0,0))
        if placement is None:
            placement=Placement(cols=1, rows=1)
        out=ffi.new("termage_surface **")
        if policy is None:
            self._check(lib.termage_surface_create(self._ptr,o,placement._native(),out))
        else:
            opts=ffi.new("termage_surface_options *", policy)
            opts.struct_size=ffi.sizeof("termage_surface_options")
            self._check(lib.termage_surface_create_ex(self._ptr,o,placement._native(),opts,out))
        return Surface(out[0],self)

import os
