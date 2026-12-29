from ._ffi import ffi, lib
from .errors import TermageClosedError, check


class Animation:
    def __init__(self,ptr,context): self._ptr,self._context,self._closed=ptr,context,False
    @classmethod
    def load(cls,context,data,kind="gif"):
        data=bytes(data); buf=ffi.from_buffer(data); out=ffi.new("termage_animation **")
        fn=lib.termage_animation_load_gif if kind=="gif" else lib.termage_animation_load_webp
        context._check(fn(context._ptr,buf,len(data),out)); return cls(out[0],context)
    @classmethod
    def create(cls,context):
        out=ffi.new("termage_animation **"); context._check(lib.termage_animation_create(context._ptr,out))
        return cls(out[0],context)
    def _live(self):
        if self._closed: raise TermageClosedError("Animation is closed")
    @property
    def frame_count(self):
        self._live(); n=ffi.new("uint32_t *"); check(lib.termage_animation_get_frame_count(self._ptr,n),lib); return int(n[0])
    @property
    def size(self):
        self._live(); w=ffi.new("uint32_t *"); h=ffi.new("uint32_t *")
        check(lib.termage_animation_get_size(self._ptr,w,h),lib); return int(w[0]),int(h[0])
    def frame_delay(self,index):
        n=ffi.new("uint32_t *"); check(lib.termage_animation_get_frame_delay(self._ptr,index,n),lib); return int(n[0])
    def feed_frame(self,pixels,width,height,stride,delay_ms):
        data=bytes(pixels); self._live()
        check(lib.termage_animation_feed_frame(self._ptr,ffi.from_buffer(data),width,height,stride,delay_ms),lib)
    def push_frame_copy(self,view,pts_ns=0,duration_ns=0):
        self._live(); check(lib.termage_animation_push_frame_copy(self._ptr,view,pts_ns,duration_ns),lib)
    def push_rgba_copy(self,pixels,width,height,stride=None,pts_ns=0,duration_ns=0):
        self._live(); pixels=bytes(pixels); stride=stride or width*4
        if len(pixels)<stride*height: raise ValueError("pixel buffer is shorter than stride * height")
        view=ffi.new("termage_frame_view *"); view.struct_size=ffi.sizeof("termage_frame_view")
        view.version=1; view.planes[0]=ffi.from_buffer(pixels); view.strides[0]=stride
        view.width=width; view.height=height; view.plane_count=1; view.format=2
        check(lib.termage_animation_push_frame_copy(self._ptr,view,pts_ns,duration_ns),lib)
    def push_frame_ref(self,pixels,width,height,stride=None,pts_ns=0,duration_ns=0):
        self._live(); pixels=bytes(pixels); stride=stride or width*4
        if len(pixels)<stride*height: raise ValueError("pixel buffer is shorter than stride * height")
        if not hasattr(self,"_frame_refs"): self._frame_refs={}
        token=id(pixels); self._frame_refs[token]=pixels
        ref=ffi.new("termage_frame_ref *"); ref.struct_size=ffi.sizeof("termage_frame_ref")
        ref.version=1; ref.view.struct_size=ffi.sizeof("termage_frame_view"); ref.view.version=1
        ref.view.planes[0]=ffi.from_buffer(pixels); ref.view.strides[0]=stride
        ref.view.width=width; ref.view.height=height; ref.view.plane_count=1; ref.view.format=2
        ref.view.pts_ns=pts_ns; ref.view.duration_ns=duration_ns
        @ffi.callback("void(void *)")
        def release(user):
            self._frame_refs.pop(token,None)
        ref.release=release
        self._release_callbacks=getattr(self,"_release_callbacks",[])+[release]
        check(lib.termage_animation_push_frame_ref(self._ptr,ref),lib)
    def set_source(self, next_frame, seek=None, close=None, cancel=None):
        self._live()
        refs={"next":next_frame,"seek":seek,"close":close,"cancel":cancel}
        ops=ffi.new("termage_frame_source_ops *"); ops.struct_size=ffi.sizeof("termage_frame_source_ops")
        ops.version=1
        @ffi.callback("int(void *, termage_frame_ref *)")
        def next_cb(user,out):
            try: return int(refs["next"](out))
            except BaseException: return -1  # noqa: BLE001  # C callbacks cannot raise.
        @ffi.callback("int(void *, uint64_t)")
        def seek_cb(user,pts):
            try: return 0 if refs["seek"] is None else int(refs["seek"](int(pts)))
            except BaseException: return -1  # noqa: BLE001  # C callbacks cannot raise.
        @ffi.callback("void(void *)")
        def close_cb(user):
            try:
                if refs["close"]: refs["close"]()
            except BaseException: pass  # noqa: BLE001, S110  # Best-effort cleanup must not escape.
        @ffi.callback("void(void *)")
        def cancel_cb(user):
            try:
                if refs["cancel"]: refs["cancel"]()
            except BaseException: pass  # noqa: BLE001, S110  # Best-effort cleanup must not escape.
        ops.next_frame,ops.seek,ops.close,ops.cancel=next_cb,seek_cb,close_cb,cancel_cb
        self._source_refs=(refs,ops,next_cb,seek_cb,close_cb,cancel_cb)
        check(lib.termage_animation_set_source(self._ptr,ops,ffi.NULL),lib)
    def end_stream(self): self._live(); check(lib.termage_animation_end_stream(self._ptr),lib)
    def set_loop(self,count): self._live(); check(lib.termage_animation_set_loop(self._ptr,count),lib)
    def frame_pixels(self,index):
        self._live(); pixels=ffi.new("const uint8_t **"); stride=ffi.new("uint32_t *")
        check(lib.termage_animation_get_frame_pixels(self._ptr,index,pixels,stride),lib)
        w,h=self.size
        return bytes(ffi.buffer(pixels[0],int(stride[0])*h)),int(stride[0]),w,h
    def set_options(self,queue_depth=3,working_set_bytes=536870912,drop_policy=0,max_lateness_ns=0,prepared_queue_depth=1):
        o=ffi.new("termage_animation_options *"); o.struct_size=ffi.sizeof("termage_animation_options"); o.version=1
        o.queue_depth=queue_depth; o.working_set_bytes=working_set_bytes; o.drop_policy=drop_policy
        o.max_lateness_ns=max_lateness_ns; o.prepared_queue_depth=prepared_queue_depth
        self._live(); check(lib.termage_animation_set_options(self._ptr,o),lib)
    def play(self,now_ms,placement=None):
        self._live(); due=ffi.new("uint64_t *")
        check(lib.termage_animation_play(self._ptr,placement._native() if placement else ffi.NULL,now_ms,due),lib)
        return int(due[0])
    def tick(self,now_ms):
        self._live(); due=ffi.new("uint64_t *"); check(lib.termage_animation_tick(self._ptr,now_ms,due),lib); return int(due[0])
    def stop(self): self._live(); check(lib.termage_animation_stop(self._ptr),lib)
    def close(self):
        if not self._closed:
            self._closed=True; lib.termage_animation_destroy(self._ptr); self._ptr=ffi.NULL
            self._source_refs=None
            if hasattr(self,"_frame_refs"): self._frame_refs.clear()
    def __del__(self):
        try:self.close()
        except BaseException:pass  # noqa: BLE001, S110  # Best-effort cleanup must not escape.
