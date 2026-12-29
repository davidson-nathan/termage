from dataclasses import dataclass, field

from ._ffi import ffi


@dataclass
class Padding:
    top: int = 0
    right: int = 0
    bottom: int = 0
    left: int = 0

@dataclass
class Placement:
    cols: int = 0
    rows: int = 0
    preserve_aspect: bool = True
    halign: int = 0
    valign: int = 0
    layer_plane: int = 0
    layer_order: int = 0
    offset_x_px: int = 0
    offset_y_px: int = 0
    padding: Padding = field(default_factory=Padding)

    def _native(self):
        p = ffi.new("termage_placement *")
        p.cols, p.rows = self.cols, self.rows
        p.preserve_aspect = int(self.preserve_aspect)
        p.halign, p.valign = self.halign, self.valign
        p.layer.plane, p.layer.order = self.layer_plane, self.layer_order
        p.offset_x_px, p.offset_y_px = self.offset_x_px, self.offset_y_px
        p.padding.top, p.padding.right = self.padding.top, self.padding.right
        p.padding.bottom, p.padding.left = self.padding.bottom, self.padding.left
        return p
