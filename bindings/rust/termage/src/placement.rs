//! Image placement geometry.

use termage_sys as sys;
pub use termage_sys::termage_cell_padding as CellPadding;

/// Stacking plane relative to terminal text and cell backgrounds.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum LayerPlane {
    /// In front of text and backgrounds (the default).
    #[default]
    AboveText,
    /// Behind text glyphs but above colored cell backgrounds.
    BehindText,
    /// Behind both text and colored cell backgrounds.
    BehindBackground,
}

impl LayerPlane {
    fn to_raw(self) -> sys::termage_layer_plane {
        match self {
            LayerPlane::AboveText => sys::termage_layer_plane::TERMAGE_LAYER_ABOVE_TEXT,
            LayerPlane::BehindText => sys::termage_layer_plane::TERMAGE_LAYER_BEHIND_TEXT,
            LayerPlane::BehindBackground => {
                sys::termage_layer_plane::TERMAGE_LAYER_BEHIND_BACKGROUND
            }
        }
    }
}

/// Stacking intent. `order` breaks ties within a plane; higher values sit
/// closer to the viewer.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Layer {
    /// Stacking plane relative to terminal text and backgrounds.
    pub plane: LayerPlane,
    /// Relative order within `plane`.
    pub order: u32,
}

impl Layer {
    /// Draw in front of text and backgrounds.
    pub fn above_text(order: u32) -> Self {
        Self {
            plane: LayerPlane::AboveText,
            order,
        }
    }

    /// Draw behind text glyphs but above colored backgrounds.
    pub fn behind_text(order: u32) -> Self {
        Self {
            plane: LayerPlane::BehindText,
            order,
        }
    }

    /// Draw behind both text and colored backgrounds.
    pub fn behind_background(order: u32) -> Self {
        Self {
            plane: LayerPlane::BehindBackground,
            order,
        }
    }

    pub(crate) fn to_raw(self) -> sys::termage_layer {
        sys::termage_layer {
            plane: self.plane.to_raw(),
            order: self.order,
        }
    }
}

/// Where and how to draw an image in the terminal grid.
///
/// Defaults match the C ABI null-placement defaults: natural size, aspect
/// preserved, centered.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Placement {
    /// Target width in cells (`0` = natural).
    pub cols: u32,
    /// Target height in cells (`0` = natural).
    pub rows: u32,
    /// Preserve aspect ratio (default `true`).
    pub preserve_aspect: bool,
    /// Horizontal align: `-1` left, `0` center, `1` right.
    pub halign: i32,
    /// Vertical align: `-1` top, `0` middle, `1` bottom.
    pub valign: i32,
    /// Stacking plane and order relative to other images and terminal text.
    pub layer: Layer,
    /// Kitty graphics protocol precise X offset in pixels.
    pub offset_x_px: u32,
    /// Kitty graphics protocol precise Y offset in pixels.
    pub offset_y_px: u32,
    /// Interior spacing in cells. Each padded axis requires an explicit size.
    pub padding: CellPadding,
}

impl Default for Placement {
    fn default() -> Self {
        Self {
            cols: 0,
            rows: 0,
            preserve_aspect: true,
            halign: 0,
            valign: 0,
            layer: Layer::default(),
            offset_x_px: 0,
            offset_y_px: 0,
            padding: CellPadding::default(),
        }
    }
}

impl Placement {
    /// Start a builder (same defaults as [`Placement::default`]).
    ///
    /// # Examples
    ///
    /// ```
    /// use termage::Placement;
    ///
    /// let p = Placement::builder().cols(40).preserve_aspect(true).build();
    /// assert_eq!(p.cols, 40);
    /// assert!(p.preserve_aspect);
    /// ```
    pub fn builder() -> PlacementBuilder {
        PlacementBuilder {
            placement: Placement::default(),
        }
    }

    pub(crate) fn to_raw(self) -> sys::termage_placement {
        sys::termage_placement {
            cols: self.cols,
            rows: self.rows,
            preserve_aspect: if self.preserve_aspect { 1 } else { 0 },
            halign: self.halign,
            valign: self.valign,
            layer: self.layer.to_raw(),
            offset_x_px: self.offset_x_px,
            offset_y_px: self.offset_y_px,
            padding: self.padding,
        }
    }
}

/// Builder for [`Placement`].
#[derive(Debug, Clone)]
pub struct PlacementBuilder {
    placement: Placement,
}

impl PlacementBuilder {
    /// Set target column width (`0` = natural).
    pub fn cols(mut self, cols: u32) -> Self {
        self.placement.cols = cols;
        self
    }

    /// Set target row height (`0` = natural).
    pub fn rows(mut self, rows: u32) -> Self {
        self.placement.rows = rows;
        self
    }

    /// Preserve aspect ratio when fitting to cols/rows.
    pub fn preserve_aspect(mut self, preserve: bool) -> Self {
        self.placement.preserve_aspect = preserve;
        self
    }

    /// Horizontal alignment (`-1` left, `0` center, `1` right).
    pub fn halign(mut self, halign: i32) -> Self {
        self.placement.halign = halign;
        self
    }

    /// Vertical alignment (`-1` top, `0` middle, `1` bottom).
    pub fn valign(mut self, valign: i32) -> Self {
        self.placement.valign = valign;
        self
    }

    /// Set the stacking layer relative to text and other images.
    pub fn layer(mut self, layer: Layer) -> Self {
        self.placement.layer = layer;
        self
    }

    /// Kitty graphics protocol pixel offset X.
    pub fn offset_x_px(mut self, offset_x_px: u32) -> Self {
        self.placement.offset_x_px = offset_x_px;
        self
    }

    /// Kitty graphics protocol pixel offset Y.
    pub fn offset_y_px(mut self, offset_y_px: u32) -> Self {
        self.placement.offset_y_px = offset_y_px;
        self
    }

    /// Reserve space inside the target rectangle.
    pub fn padding(mut self, padding: CellPadding) -> Self {
        self.placement.padding = padding;
        self
    }

    /// Finish the builder.
    pub fn build(self) -> Placement {
        self.placement
    }
}
