from ._ffi import ffi, lib
from .context import Context, Config
from .image import Image
from .placement import Placement, Padding
from .surface import Surface
from .animation import Animation
from .enums import (Protocol, CellResolution, CellDither, BlockfitGlyphs,
                    LayerPlane, LayerCapability, PixelFormat, DropPolicy)
from .errors import (TermageError, TermageInvalidArgumentError, TermageOutOfMemoryError,
                     TermageIoError, TermageTimeoutError, TermageUnsupportedError,
                     TermageDecodeError, TermageEncodeError, TermageProtocolError,
                     TermageWouldBlockError, TermageClosedError)

def c_version():
    value = lib.termage_version()
    return ffi.string(value).decode("utf-8") if value != ffi.NULL else ""

def status_string(status):
    value = lib.termage_status_string(status)
    return ffi.string(value).decode("utf-8", "replace") if value != ffi.NULL else ""

__all__ = ["Context","Config","Image","Placement","Padding","Surface","Animation",
           "Protocol","CellResolution","CellDither","BlockfitGlyphs","LayerPlane",
           "LayerCapability","PixelFormat","DropPolicy","TermageError","c_version",
           "status_string"]
