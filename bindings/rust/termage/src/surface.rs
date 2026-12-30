//! Embedded render surfaces for independent terminal regions.

use std::marker::PhantomData;
use std::ptr;

use termage_sys as sys;

use crate::animation::PixelFormat;
use crate::context::Context;
use crate::error::{check, Error, Result, Status};
use crate::image::Image;
use crate::placement::{Layer, Placement};

/// Zero-based terminal cell origin and output framing options.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct Origin {
    /// Terminal column.
    pub col: u32,
    /// Terminal row.
    pub row: u32,
    /// Save and restore the cursor within each output packet.
    pub preserve_cursor: bool,
    /// Enable synchronized output after the host has verified DEC mode 2026.
    pub synchronized_output: bool,
}

impl Origin {
    pub(crate) fn to_raw(self) -> sys::termage_origin {
        sys::termage_origin {
            col: self.col,
            row: self.row,
            preserve_cursor: i32::from(self.preserve_cursor),
            synchronized_output: i32::from(self.synchronized_output),
        }
    }
}

/// Origin and reserved image placement for a new surface.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SurfaceOptions {
    /// Position at which each packet starts.
    pub origin: Origin,
    /// The non-overlapping rectangle owned by this surface.
    pub placement: Placement,
}

/// Opt-in cleanup and raster clipping policy. Cell sizes must be verified by the host.
#[derive(Debug, Clone, Copy, Default)]
pub struct SurfacePolicy {
    /// Leave text and raster restoration to the host.
    pub host_managed: bool,
    /// Enable positioned raster tiles when supported.
    pub raster_clip: bool,
    /// Permit experimental iTerm2 tiling.
    pub experimental_iterm2: bool,
    /// Verified uniform cell width in pixels.
    pub cell_width_px: u32,
    /// Verified uniform cell height in pixels.
    pub cell_height_px: u32,
}

impl SurfacePolicy {
    pub(crate) fn to_raw(self) -> sys::termage_surface_options {
        sys::termage_surface_options {
            struct_size: std::mem::size_of::<sys::termage_surface_options>() as u32,
            flags: (if self.host_managed {
                sys::TERMAGE_SURFACE_HOST_MANAGED
            } else {
                0
            }) | (if self.raster_clip {
                sys::TERMAGE_SURFACE_RASTER_CLIP
            } else {
                0
            }) | (if self.experimental_iterm2 {
                sys::TERMAGE_SURFACE_EXPERIMENTAL_ITERM2
            } else {
                0
            }),
            cell_width_px: self.cell_width_px,
            cell_height_px: self.cell_height_px,
        }
    }
}

/// Successful surface submissions and cumulative output writer activity.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SurfaceStats {
    /// Number of successful frame submissions.
    pub frames: u64,
    /// Number of bytes written.
    pub bytes_written: u64,
    /// Cumulative writer time in nanoseconds.
    pub write_ns: u64,
    /// Number of writer packets.
    pub packets: u64,
}

/// Zero-based terminal cell rectangle that occludes a surface.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct Rect {
    /// Terminal column of the rectangle's left edge.
    pub col: u32,
    /// Terminal row of the rectangle's top edge.
    pub row: u32,
    /// Rectangle width in cells.
    pub cols: u32,
    /// Rectangle height in cells.
    pub rows: u32,
}

impl Rect {
    fn to_raw(self) -> sys::termage_rect {
        sys::termage_rect {
            col: self.col,
            row: self.row,
            cols: self.cols,
            rows: self.rows,
        }
    }
}

/// Native layering support reported by the resolved backend.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct LayerCapabilities {
    /// Images can be drawn behind text glyphs.
    pub behind_text: bool,
    /// Images can be drawn behind colored cell backgrounds.
    pub behind_background: bool,
    /// Overlapping images are ordered natively.
    pub image_stacking: bool,
    /// Cell renderers can mask rectangular popups.
    pub cell_occlusion: bool,
    /// Software raster clipping can be explicitly enabled with verified geometry.
    pub raster_occlusion: bool,
}

impl LayerCapabilities {
    /// Whether opaque popups can stay in front of a surface without hiding it.
    pub fn supports_foreground_ui(self) -> bool {
        self.behind_background || self.cell_occlusion
    }

    pub(crate) fn from_bits(bits: u32) -> Self {
        Self {
            behind_text: bits & TERMAGE_LAYER_CAP_BEHIND_TEXT != 0,
            behind_background: bits & TERMAGE_LAYER_CAP_BEHIND_BACKGROUND != 0,
            image_stacking: bits & TERMAGE_LAYER_CAP_IMAGE_STACKING != 0,
            cell_occlusion: bits & TERMAGE_LAYER_CAP_CELL_OCCLUSION != 0,
            raster_occlusion: bits & TERMAGE_LAYER_CAP_RASTER_OCCLUSION != 0,
        }
    }
}

const TERMAGE_LAYER_CAP_BEHIND_TEXT: u32 = 1 << 0;
const TERMAGE_LAYER_CAP_BEHIND_BACKGROUND: u32 = 1 << 1;
const TERMAGE_LAYER_CAP_IMAGE_STACKING: u32 = 1 << 2;
const TERMAGE_LAYER_CAP_CELL_OCCLUSION: u32 = 1 << 3;
const TERMAGE_LAYER_CAP_RASTER_OCCLUSION: u32 = 1 << 4;

/// A renderer that owns an independent terminal rectangle.
///
/// The parent [`Context`] is borrowed for this value's lifetime, so it cannot
/// be destroyed or mutated before the surface is dropped. Multiple child
/// handles can share the context borrow. Drop clears the surface and releases
/// its native resources.
pub struct Surface<'ctx> {
    raw: *mut sys::termage_surface,
    _context: PhantomData<&'ctx Context>,
}

impl std::fmt::Debug for Surface<'_> {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Surface").field("raw", &self.raw).finish()
    }
}

impl<'ctx> Surface<'ctx> {
    pub(crate) unsafe fn from_raw(raw: *mut sys::termage_surface) -> Self {
        debug_assert!(!raw.is_null());
        Self {
            raw,
            _context: PhantomData,
        }
    }

    /// Present a packed RGB24, RGBA32, or BGRA32 frame synchronously.
    /// Pixel memory may be reused when this call returns.
    pub fn present(
        &mut self,
        pixels: &[u8],
        width: u32,
        height: u32,
        stride: u32,
        format: PixelFormat,
    ) -> Result<()> {
        self.present_inner(pixels, width, height, stride, format, None)
    }

    /// Present only if the surface still has the supplied generation.
    pub fn present_at_generation(
        &mut self,
        pixels: &[u8],
        width: u32,
        height: u32,
        stride: u32,
        format: PixelFormat,
        generation: u64,
    ) -> Result<()> {
        self.present_inner(pixels, width, height, stride, format, Some(generation))
    }

    fn present_inner(
        &mut self,
        pixels: &[u8],
        width: u32,
        height: u32,
        stride: u32,
        format: PixelFormat,
        generation: Option<u64>,
    ) -> Result<()> {
        let channels = match format {
            PixelFormat::Rgb24 => 3usize,
            PixelFormat::Rgba32 | PixelFormat::Bgra32 => 4usize,
        };
        let row_bytes = (width as usize)
            .checked_mul(channels)
            .ok_or_else(|| Error::from_status(Status::InvalidArgument))?;
        let required = (stride as usize)
            .checked_mul(height as usize)
            .ok_or_else(|| Error::from_status(Status::InvalidArgument))?;
        if width == 0
            || height == 0
            || stride > isize::MAX as u32
            || (stride as usize) < row_bytes
            || pixels.len() < required
        {
            return Err(Error::from_status(Status::InvalidArgument));
        }

        let mut view = sys::termage_frame_view::default();
        view.planes[0] = pixels.as_ptr();
        view.strides[0] = stride as isize;
        view.width = width;
        view.height = height;
        view.plane_count = 1;
        view.format = format as i32;
        // SAFETY: view borrows a validated packed pixel buffer for this
        // synchronous call only.
        check(unsafe {
            match generation {
                Some(value) => sys::termage_surface_present_generation(self.raw, &view, value),
                None => sys::termage_surface_present(self.raw, &view),
            }
        })
    }

    /// Present an RGBA8 frame on the host application's clock.
    pub fn present_rgba(
        &mut self,
        pixels: &[u8],
        width: u32,
        height: u32,
        stride: u32,
    ) -> Result<()> {
        self.present(pixels, width, height, stride, PixelFormat::Rgba32)
    }

    /// Render a decoded image synchronously without transferring ownership.
    pub fn draw(&mut self, image: &Image) -> Result<()> {
        check(unsafe { sys::termage_surface_draw(self.raw, image.raw) })
    }

    /// Clear the owned rectangle while keeping the surface reusable.
    pub fn clear(&mut self) -> Result<()> {
        check(unsafe { sys::termage_surface_clear(self.raw) })
    }

    /// Apply a new origin and placement, clearing the previous rectangle.
    pub fn configure(&mut self, options: SurfaceOptions) -> Result<()> {
        let origin = options.origin.to_raw();
        let placement = options.placement.to_raw();
        check(unsafe { sys::termage_surface_configure(self.raw, &origin, &placement) })
    }

    /// Replace the screen rectangles that sit in front of this surface.
    ///
    /// Cell renderers skip these cells on the next submission. Kitty accepts a
    /// non-empty set as a no-op behind colored backgrounds on a direct
    /// connection. Sixel requires an explicit raster policy, and iTerm2
    /// additionally requires experimental opt-in. An empty slice clears masks.
    pub fn set_occlusions(&mut self, rects: &[Rect]) -> Result<()> {
        let converted: Vec<sys::termage_rect> = rects.iter().map(|rect| rect.to_raw()).collect();
        let (ptr, count) = if converted.is_empty() {
            (ptr::null(), 0)
        } else {
            (converted.as_ptr(), converted.len())
        };
        // SAFETY: `converted` outlives this call and holds valid C rects.
        check(unsafe { sys::termage_surface_set_occlusions(self.raw, ptr, count) })
    }

    /// Clear every occlusion rectangle; the next submission repaints exposed
    /// cells.
    pub fn clear_occlusions(&mut self) -> Result<()> {
        check(unsafe { sys::termage_surface_set_occlusions(self.raw, ptr::null(), 0) })
    }

    /// Change the stacking layer for subsequent submissions without clearing
    /// the surface.
    pub fn set_layer(&mut self, layer: Layer) -> Result<()> {
        check(unsafe { sys::termage_surface_set_layer(self.raw, layer.to_raw()) })
    }

    /// Return the effective surface policy capability bits.
    pub fn caps(&self) -> Result<u32> {
        let mut value = 0;
        check(unsafe { sys::termage_surface_get_caps(self.raw, &mut value) })?;
        Ok(value)
    }

    /// Return the conservative host damage rectangle.
    pub fn damage(&self) -> Result<Rect> {
        let mut r = sys::termage_rect::default();
        check(unsafe { sys::termage_surface_get_damage(self.raw, &mut r) })?;
        Ok(Rect {
            col: r.col,
            row: r.row,
            cols: r.cols,
            rows: r.rows,
        })
    }

    /// Acknowledge host damage after repainting.
    pub fn ack_damage(&mut self) -> Result<()> {
        check(unsafe { sys::termage_surface_ack_damage(self.raw) })
    }

    /// Update host-verified uniform cell geometry.
    pub fn set_cell_size(&mut self, width: u32, height: u32) -> Result<()> {
        check(unsafe { sys::termage_surface_set_cell_size(self.raw, width, height) })
    }

    /// Read the current surface generation.
    pub fn generation(&self) -> Result<u64> {
        let mut value = 0;
        check(unsafe { sys::termage_surface_get_generation(self.raw, &mut value) })?;
        Ok(value)
    }

    /// Return submission and writer totals since surface creation.
    pub fn stats(&self) -> Result<SurfaceStats> {
        let mut raw = sys::termage_surface_stats::default();
        check(unsafe { sys::termage_surface_get_stats(self.raw, &mut raw) })?;
        Ok(SurfaceStats {
            frames: raw.frames,
            bytes_written: raw.bytes_written,
            write_ns: raw.write_ns,
            packets: raw.packets,
        })
    }

    /// Borrow the raw C handle for advanced interoperation.
    pub fn as_raw(&self) -> *mut sys::termage_surface {
        self.raw
    }
}

impl Drop for Surface<'_> {
    fn drop(&mut self) {
        if !self.raw.is_null() {
            // SAFETY: the lifetime marker keeps the parent context alive.
            let _ = unsafe { sys::termage_surface_destroy(self.raw) };
            self.raw = ptr::null_mut();
        }
    }
}
