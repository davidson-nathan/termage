from ._ffi import ffi, lib
from .errors import TermageClosedError, check


class Image:
    def __init__(self, ptr):
        self._ptr, self._closed = ptr, False
    def _live(self):
        if self._closed: raise TermageClosedError("Image is closed")
    @property
    def size(self):
        self._live(); w=ffi.new("uint32_t *"); h=ffi.new("uint32_t *")
        check(lib.termage_image_get_size(self._ptr,w,h),lib); return int(w[0]),int(h[0])
    def close(self):
        if not self._closed:
            self._closed=True; lib.termage_image_destroy(self._ptr); self._ptr=ffi.NULL
    def __del__(self):
        try: self.close()
        except BaseException: pass  # noqa: BLE001, S110  # Best-effort cleanup must not escape.
