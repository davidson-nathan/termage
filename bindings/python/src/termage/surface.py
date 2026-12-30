from ._ffi import ffi, lib
from .errors import TermageClosedError, check


class Surface:
    def __init__(self,ptr,parent): self._ptr,self._parent,self._closed=ptr,parent,False
    def _live(self):
        if self._closed: raise TermageClosedError("Surface is closed")
    def draw(self,image):
        self._live(); image._live(); check(lib.termage_surface_draw(self._ptr,image._ptr),lib)
    def present_rgba(self,pixels,width,height,stride=None,*,generation=None):
        self._live(); pixels=bytes(pixels); stride=stride or width*4
        if len(pixels)<stride*height: raise ValueError("pixel buffer is shorter than stride * height")
        view=ffi.new("termage_frame_view *"); view.struct_size=ffi.sizeof("termage_frame_view")
        view.version=1; view.planes[0]=ffi.from_buffer(pixels); view.strides[0]=stride
        view.width=width; view.height=height; view.plane_count=1; view.format=2
        if generation is None: check(lib.termage_surface_present(self._ptr,view),lib)
        else: check(lib.termage_surface_present_generation(self._ptr,view,generation),lib)
    def configure(self,origin=None,placement=None):
        self._live(); o=ffi.NULL if origin is None else ffi.new("termage_origin *",origin)
        p=ffi.NULL if placement is None else placement._native()
        check(lib.termage_surface_configure(self._ptr,o,p),lib)
    def clear(self): self._live(); check(lib.termage_surface_clear(self._ptr),lib)
    def set_layer(self,plane,order=0):
        self._live(); layer=ffi.new("termage_layer *"); layer.plane=int(plane); layer.order=order
        check(lib.termage_surface_set_layer(self._ptr,layer[0]),lib)
    def set_occlusions(self,rectangles):
        self._live(); rects=ffi.new("termage_rect[]",rectangles) if rectangles else ffi.NULL
        check(lib.termage_surface_set_occlusions(self._ptr,rects,len(rectangles)),lib)
    @property
    def caps(self):
        self._live(); out=ffi.new("uint32_t *")
        check(lib.termage_surface_get_caps(self._ptr,out),lib)
        return int(out[0])
    @property
    def damage(self):
        self._live(); out=ffi.new("termage_rect *")
        check(lib.termage_surface_get_damage(self._ptr,out),lib)
        return {name:int(getattr(out[0],name)) for name in ("col","row","cols","rows")}
    def ack_damage(self):
        self._live(); check(lib.termage_surface_ack_damage(self._ptr),lib)
    def set_cell_size(self,width,height):
        self._live(); check(lib.termage_surface_set_cell_size(self._ptr,width,height),lib)
    @property
    def generation(self):
        self._live(); out=ffi.new("uint64_t *")
        check(lib.termage_surface_get_generation(self._ptr,out),lib)
        return int(out[0])
    @property
    def stats(self):
        self._live(); s=ffi.new("termage_surface_stats *")
        check(lib.termage_surface_get_stats(self._ptr,s),lib)
        return {name:int(getattr(s[0],name)) for name in ("frames","bytes_written","write_ns","packets")}
    def close(self):
        if not self._closed:
            self._closed=True; status=lib.termage_surface_destroy(self._ptr); self._ptr=ffi.NULL
            check(status,lib)
    def __del__(self):
        try:self.close()
        except BaseException:pass  # noqa: BLE001, S110  # Best-effort cleanup must not escape.
