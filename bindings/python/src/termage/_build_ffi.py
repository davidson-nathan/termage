import ctypes
import re
import sys
from pathlib import Path

from cffi import FFI

project_root = Path(__file__).resolve().parents[2]
# setuptools rejects absolute paths in extension sources/include_dirs, so the
# C sources are declared relative to the setup.py directory (the project root).
csrc = (project_root / "csrc").relative_to(project_root).as_posix()

# The committed amalgamation uses a tag-independent fallback. Stamp the Python
# build with the distribution version so c_version() matches the wheel.
manifest = (project_root / "pyproject.toml").read_text(encoding="utf-8")
project = re.search(r"(?ms)^\[project\]\s*\n(.*?)(?=^\[|\Z)", manifest)
version_match = re.search(
    r'(?m)^version\s*=\s*"((\d+)\.(\d+)\.(\d+)[^"]*)"', project.group(1)
) if project else None
if not version_match:
    raise ValueError("Expected a project version in pyproject.toml")
version, major, minor, patch = version_match.groups()
version_macros = [
    ("TERMAGE_VERSION_MAJOR", major),
    ("TERMAGE_VERSION_MINOR", minor),
    ("TERMAGE_VERSION_PATCH", patch),
    ("TERMAGE_VERSION_STRING", f'"{version}"'),
]
ffibuilder = FFI()
if ctypes.sizeof(ctypes.c_ulong) == 8:
    uint64_decl = "typedef unsigned long uint64_t;"
else:
    uint64_decl = "typedef unsigned long long uint64_t;"
if ctypes.sizeof(ctypes.c_size_t) == ctypes.sizeof(ctypes.c_ulong):
    size_decl = "typedef unsigned long size_t;"
    ptrdiff_decl = "typedef signed long ptrdiff_t;"
elif ctypes.sizeof(ctypes.c_size_t) == 8:
    size_decl = "typedef unsigned long long size_t;"
    ptrdiff_decl = "typedef signed long long ptrdiff_t;"
else:
    size_decl = "typedef unsigned int size_t;"
    ptrdiff_decl = "typedef signed int ptrdiff_t;"
ffibuilder.cdef(r"""
typedef unsigned int uint32_t;
typedef unsigned char uint8_t;
typedef int int32_t;
""" + uint64_decl + """
""" + ptrdiff_decl + """
""" + size_decl + r"""
typedef enum { TERMAGE_STATUS_OK=0, TERMAGE_STATUS_INVALID_ARGUMENT=1,
TERMAGE_STATUS_OUT_OF_MEMORY=2, TERMAGE_STATUS_IO=3, TERMAGE_STATUS_TIMEOUT=4,
TERMAGE_STATUS_UNSUPPORTED=5, TERMAGE_STATUS_DECODE=6, TERMAGE_STATUS_ENCODE=7,
TERMAGE_STATUS_PROTOCOL=8, TERMAGE_STATUS_WOULD_BLOCK=9, TERMAGE_STATUS_STALE=10 } termage_status;
typedef enum { TERMAGE_PROTOCOL_NONE=0, TERMAGE_PROTOCOL_HALFBLOCK=1,
TERMAGE_PROTOCOL_SIXEL=2, TERMAGE_PROTOCOL_ITERM2=3, TERMAGE_PROTOCOL_KITTY_GRAPHICS=4,
TERMAGE_PROTOCOL_BLOCKFIT=5, TERMAGE_PROTOCOL_DOT_CELL=6 } termage_protocol;
typedef enum { TERMAGE_CELL_RESOLUTION_AUTO=0, TERMAGE_CELL_RESOLUTION_LOW=1,
TERMAGE_CELL_RESOLUTION_MEDIUM=2, TERMAGE_CELL_RESOLUTION_HIGH=3,
TERMAGE_CELL_RESOLUTION_EXTRA=4 } termage_cell_resolution;
typedef enum { TERMAGE_CELL_DITHER_INHERIT=0, TERMAGE_CELL_DITHER_OFF=1,
TERMAGE_CELL_DITHER_FS=2 } termage_cell_dither;
typedef enum { TERMAGE_BLOCKFIT_GLYPHS_INHERIT=0, TERMAGE_BLOCKFIT_GLYPHS_MINIMAL=1,
TERMAGE_BLOCKFIT_GLYPHS_STANDARD=2, TERMAGE_BLOCKFIT_GLYPHS_FULL=3 } termage_blockfit_glyphs;
typedef enum { TERMAGE_LAYER_ABOVE_TEXT=0, TERMAGE_LAYER_BEHIND_TEXT=1,
TERMAGE_LAYER_BEHIND_BACKGROUND=2 } termage_layer_plane;
typedef enum { TERMAGE_PIXFMT_UNSPECIFIED=0, TERMAGE_PIXFMT_RGB24=1, TERMAGE_PIXFMT_RGBA32=2, TERMAGE_PIXFMT_BGRA32=3,
TERMAGE_PIXFMT_YUV420P=4, TERMAGE_PIXFMT_NV12=5 } termage_pixel_format;
typedef enum { TERMAGE_ANIMATION_DROP_OLDEST=0, TERMAGE_ANIMATION_DROP_UNTIL_DUE=1,
TERMAGE_ANIMATION_BACKPRESSURE=2 } termage_animation_drop_policy;
typedef int (*termage_write_fn)(void *, const void *, size_t);
typedef void (*termage_frame_release_fn)(void *);
typedef struct termage_context termage_context;
typedef struct termage_image termage_image;
typedef struct termage_animation termage_animation;
typedef struct termage_surface termage_surface;
typedef struct { int write_fd; termage_write_fn write_fn; void *write_user_data;
int probe_timeout_ms; int protocol_override; int color_depth_hint; uint32_t background_rgba;
int sixel_dither; termage_cell_resolution cell_resolution; termage_cell_dither cell_dither;
uint32_t blockfit_grid; termage_blockfit_glyphs blockfit_glyphs; } termage_config;
typedef struct { uint32_t cell_width_px,cell_height_px,grid_cols,grid_rows; } termage_cell_metrics;
typedef struct { uint32_t top,right,bottom,left; } termage_cell_padding;
typedef struct { termage_layer_plane plane; uint32_t order; } termage_layer;
typedef struct { uint32_t cols,rows; int preserve_aspect; int32_t halign,valign;
termage_layer layer; uint32_t offset_x_px,offset_y_px; termage_cell_padding padding; } termage_placement;
typedef struct { uint32_t col,row,cols,rows; } termage_rect;
typedef struct { uint32_t col,row; int preserve_cursor,synchronized_output; } termage_origin;
typedef struct { uint32_t struct_size,flags,cell_width_px,cell_height_px; } termage_surface_options;
typedef struct { uint64_t frames,bytes_written,write_ns,packets; } termage_surface_stats;
typedef struct { uint32_t struct_size,version,primaries,transfer,matrix,range; } termage_color_info;
typedef struct { uint32_t struct_size,version; const uint8_t *planes[4]; ptrdiff_t strides[4];
uint32_t width,height; uint8_t plane_count; termage_pixel_format format; uint64_t pts_ns,duration_ns;
termage_color_info color; } termage_frame_view;
typedef struct { uint32_t struct_size,version; termage_frame_view view;
termage_frame_release_fn release; void *release_userdata; } termage_frame_ref;
typedef struct { uint32_t struct_size,version; int (*next_frame)(void *,termage_frame_ref *);
int (*seek)(void *,uint64_t); void (*close)(void *); void (*cancel)(void *); } termage_frame_source_ops;
typedef struct { uint32_t struct_size,version,queue_depth,working_set_bytes;
termage_animation_drop_policy drop_policy; uint64_t max_lateness_ns; uint32_t prepared_queue_depth,reserved;
} termage_animation_options;
const char *termage_version(void);
const char *termage_status_string(termage_status);
termage_status termage_context_create(termage_context **,const termage_config *);
void termage_context_destroy(termage_context *);
termage_status termage_context_get_protocol(const termage_context *,termage_protocol *);
termage_status termage_context_get_cell_metrics(const termage_context *,termage_cell_metrics *);
termage_status termage_context_get_layer_caps(const termage_context *,uint32_t *);
termage_status termage_detect(termage_context *,int);
termage_status termage_probe_begin(termage_context *);
termage_status termage_probe_feed(termage_context *,const void *,size_t);
termage_status termage_probe_end(termage_context *,termage_protocol *);
termage_status termage_probe_read_passthrough(termage_context *,void *,size_t,size_t *);
termage_status termage_image_load(termage_context *,const void *,size_t,termage_image **);
termage_status termage_image_load_file(termage_context *,const char *,termage_image **);
termage_status termage_image_load_png(termage_context *,const void *,size_t,termage_image **);
termage_status termage_image_load_png_file(termage_context *,const char *,termage_image **);
termage_status termage_image_load_jpeg(termage_context *,const void *,size_t,termage_image **);
termage_status termage_image_load_webp(termage_context *,const void *,size_t,termage_image **);
termage_status termage_image_load_gif(termage_context *,const void *,size_t,termage_image **);
termage_status termage_image_create_rgba(termage_context *,const uint8_t *,uint32_t,uint32_t,uint32_t,termage_image **);
termage_status termage_image_get_size(const termage_image *,uint32_t *,uint32_t *);
void termage_image_destroy(termage_image *);
termage_status termage_set_protocol_auto(termage_context *);
termage_status termage_set_protocol_preferred(termage_context *, termage_protocol);
termage_status termage_set_origin(termage_context *,const termage_origin *);
termage_status termage_surface_create(termage_context *,const termage_origin *,const termage_placement *,termage_surface **);
termage_status termage_surface_create_ex(termage_context *,const termage_origin *,const termage_placement *,const termage_surface_options *,termage_surface **);
termage_status termage_surface_get_caps(const termage_surface *,uint32_t *);
termage_status termage_surface_get_damage(const termage_surface *,termage_rect *);
termage_status termage_surface_ack_damage(termage_surface *);
termage_status termage_surface_set_cell_size(termage_surface *,uint32_t,uint32_t);
termage_status termage_surface_get_generation(const termage_surface *,uint64_t *);
termage_status termage_surface_present_generation(termage_surface *,const termage_frame_view *,uint64_t);
termage_status termage_surface_present(termage_surface *,const termage_frame_view *);
termage_status termage_surface_draw(termage_surface *,const termage_image *);
termage_status termage_surface_configure(termage_surface *,const termage_origin *,const termage_placement *);
termage_status termage_surface_set_occlusions(termage_surface *,const termage_rect *,size_t);
termage_status termage_surface_set_layer(termage_surface *,termage_layer);
termage_status termage_surface_clear(termage_surface *);
termage_status termage_surface_get_stats(const termage_surface *,termage_surface_stats *);
termage_status termage_surface_destroy(termage_surface *);
termage_status termage_draw(termage_context *,const termage_image *,const termage_placement *);
termage_status termage_clear_screen(termage_context *);
termage_status termage_clear_region(termage_context *,uint32_t,uint32_t,uint32_t,uint32_t);
termage_status termage_flush(termage_context *);
termage_status termage_animation_create(termage_context *,termage_animation **);
void termage_animation_destroy(termage_animation *);
termage_status termage_animation_feed_frame(termage_animation *,const uint8_t *,uint32_t,uint32_t,uint32_t,uint32_t);
termage_status termage_animation_push_frame_copy(termage_animation *,const termage_frame_view *,uint64_t,uint64_t);
termage_status termage_animation_push_frame_ref(termage_animation *,termage_frame_ref *);
termage_status termage_animation_set_source(termage_animation *,const termage_frame_source_ops *,void *);
termage_status termage_animation_end_stream(termage_animation *);
termage_status termage_animation_set_options(termage_animation *,const termage_animation_options *);
termage_status termage_animation_set_loop(termage_animation *,uint32_t);
termage_status termage_animation_load_gif(termage_context *,const void *,size_t,termage_animation **);
termage_status termage_animation_load_webp(termage_context *,const void *,size_t,termage_animation **);
termage_status termage_animation_get_frame_count(const termage_animation *,uint32_t *);
termage_status termage_animation_get_size(const termage_animation *,uint32_t *,uint32_t *);
termage_status termage_animation_get_frame_delay(const termage_animation *,uint32_t,uint32_t *);
termage_status termage_animation_get_frame_pixels(const termage_animation *,uint32_t,const uint8_t **,uint32_t *);
termage_status termage_animation_play(termage_animation *,const termage_placement *,uint64_t,uint64_t *);
termage_status termage_animation_tick(termage_animation *,uint64_t,uint64_t *);
termage_status termage_animation_stop(termage_animation *);
""")
ffibuilder.set_source("termage._ffi", '#include "termage.h"', include_dirs=[csrc],
                      sources=[f"{csrc}/termage.c"], libraries=[] if sys.platform == "win32" else ["m"], define_macros=version_macros,
                      extra_compile_args=["/std:c17"] if sys.platform == "win32" else ["-std=c17"])
if __name__ == "__main__":
    ffibuilder.compile(verbose=True)
