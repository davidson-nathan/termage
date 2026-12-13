//! Embedded render surfaces for independent terminal regions.

use std::marker::PhantomData;
use std::ptr;

use termage_sys as sys;

use crate::animation::PixelFormat;
use crate::context::Context;
use crate::error::{check, Error, Result, Status};
use crate::image::Image;
use crate::placement::Placement;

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
        check(unsafe { sys::termage_surface_present(self.raw, &view) })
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

    /// Protect a popup rectangle on cell protocols. Zero dimensions release it.
    pub fn protect(&mut self, col: u32, row: u32, cols: u32, rows: u32) -> Result<()> {
        check(unsafe { sys::termage_surface_protect(self.raw, col, row, cols, rows) })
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
