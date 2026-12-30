from ._ffi import ffi, lib
from .animation import Animation
from .context import Config, Context
from .enums import (
    BlockfitGlyphs,
    CellDither,
    CellResolution,
    DropPolicy,
    LayerCapability,
    LayerPlane,
    PixelFormat,
    Protocol,
    SurfacePolicyFlag,
)
from .errors import (
    TermageClosedError,
    TermageDecodeError,
    TermageEncodeError,
    TermageError,
    TermageInvalidArgumentError,
    TermageIoError,
    TermageOutOfMemoryError,
    TermageProtocolError,
    TermageStaleError,
    TermageTimeoutError,
    TermageUnsupportedError,
    TermageWouldBlockError,
)
from .image import Image
from .placement import Padding, Placement
from .surface import Surface


def c_version():
    value = lib.termage_version()
    return ffi.string(value).decode("utf-8") if value != ffi.NULL else ""

def status_string(status):
    value = lib.termage_status_string(status)
    return ffi.string(value).decode("utf-8", "replace") if value != ffi.NULL else ""

__all__ = [
    "Animation",
    "BlockfitGlyphs",
    "CellDither",
    "CellResolution",
    "Config",
    "Context",
    "DropPolicy",
    "Image",
    "LayerCapability",
    "LayerPlane",
    "Padding",
    "PixelFormat",
    "Placement",
    "Protocol",
    "Surface",
    "SurfacePolicyFlag",
    "TermageClosedError",
    "TermageDecodeError",
    "TermageEncodeError",
    "TermageError",
    "TermageInvalidArgumentError",
    "TermageIoError",
    "TermageOutOfMemoryError",
    "TermageProtocolError",
    "TermageStaleError",
    "TermageTimeoutError",
    "TermageUnsupportedError",
    "TermageWouldBlockError",
    "c_version",
    "status_string",
]
