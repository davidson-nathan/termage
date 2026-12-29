import ctypes

import termage


def test_native_introspection():
    from importlib.metadata import version

    from packaging.version import Version

    # Python package metadata normalizes prereleases to PEP 440.
    assert Version(termage.c_version()) == Version(version("termage"))
    assert termage.status_string(0) == "ok"


def test_cffi_integer_and_struct_abi_matches_unix_header_types():
    from termage import ffi

    assert ffi.sizeof("uint64_t") == ctypes.sizeof(ctypes.c_uint64)
    assert ffi.sizeof("size_t") == ctypes.sizeof(ctypes.c_size_t)
    assert ffi.sizeof("ptrdiff_t") == ctypes.sizeof(ctypes.c_ssize_t)

    class SurfaceStats(ctypes.Structure):
        _fields_ = [
            ("frames", ctypes.c_uint64),
            ("bytes_written", ctypes.c_uint64),
            ("write_ns", ctypes.c_uint64),
            ("packets", ctypes.c_uint64),
        ]

    class ColorInfo(ctypes.Structure):
        _fields_ = [
            ("struct_size", ctypes.c_uint32),
            ("version", ctypes.c_uint32),
            ("primaries", ctypes.c_uint32),
            ("transfer", ctypes.c_uint32),
            ("matrix", ctypes.c_uint32),
            ("range", ctypes.c_uint32),
        ]

    class FrameView(ctypes.Structure):
        _fields_ = [
            ("struct_size", ctypes.c_uint32),
            ("version", ctypes.c_uint32),
            ("planes", ctypes.c_void_p * 4),
            ("strides", ctypes.c_ssize_t * 4),
            ("width", ctypes.c_uint32),
            ("height", ctypes.c_uint32),
            ("plane_count", ctypes.c_uint8),
            ("format", ctypes.c_int),
            ("pts_ns", ctypes.c_uint64),
            ("duration_ns", ctypes.c_uint64),
            ("color", ColorInfo),
        ]

    assert ffi.sizeof("termage_surface_stats") == ctypes.sizeof(SurfaceStats)
    assert ffi.offsetof("termage_surface_stats", "bytes_written") == SurfaceStats.bytes_written.offset
    assert ffi.sizeof("termage_frame_view") == ctypes.sizeof(FrameView)
    assert ffi.offsetof("termage_frame_view", "strides") == FrameView.strides.offset
    assert ffi.offsetof("termage_frame_view", "pts_ns") == FrameView.pts_ns.offset
