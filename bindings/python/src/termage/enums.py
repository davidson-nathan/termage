from enum import IntEnum, IntFlag


class Protocol(IntEnum):
    NONE=0; HALFBLOCK=1; SIXEL=2; ITERM2=3; KITTY_GRAPHICS=4; BLOCKFIT=5; DOT_CELL=6
class CellResolution(IntEnum):
    AUTO=0; LOW=1; MEDIUM=2; HIGH=3; EXTRA=4
class CellDither(IntEnum):
    INHERIT=0; OFF=1; FS=2
class BlockfitGlyphs(IntEnum):
    INHERIT=0; MINIMAL=1; STANDARD=2; FULL=3
class LayerPlane(IntEnum):
    ABOVE_TEXT=0; BEHIND_TEXT=1; BEHIND_BACKGROUND=2
class LayerCapability(IntFlag):
    NONE=0; BEHIND_TEXT=1; BEHIND_BACKGROUND=2; IMAGE_STACKING=4; CELL_OCCLUSION=8; RASTER_OCCLUSION=16
class SurfacePolicyFlag(IntFlag):
    NONE=0; HOST_MANAGED=1; RASTER_CLIP=2; EXPERIMENTAL_ITERM2=4
class PixelFormat(IntEnum):
    RGB24=1; RGBA32=2; BGRA32=3; YUV420P=4; NV12=5
class DropPolicy(IntEnum):
    OLDEST=0; UNTIL_DUE=1; BACKPRESSURE=2
