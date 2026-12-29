// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build (unix || windows)

package termage

/*
#include "termage_cgo.h"
static termage_status present_pixels(termage_surface *s, const uint8_t *pixels,
    uint32_t width, uint32_t height, uint32_t stride, termage_pixel_format format) {
    termage_frame_view v = TERMAGE_FRAME_VIEW_INIT;
    v.planes[0] = pixels;
    v.strides[0] = (ptrdiff_t)stride;
    v.width = width;
    v.height = height;
    v.format = format;
    v.plane_count = 1;
    return termage_surface_present(s, &v);
}
*/
import "C"

import (
	"context"
	"math"
	"runtime"
	"time"
	"unsafe"
)

// Origin positions each output packet at a zero-based terminal cell.
// Leave both flags false when the compositor owns cursor and sync markers.
type Origin struct {
	Col, Row                           uint32
	PreserveCursor, SynchronizedOutput bool
}

func (o Origin) native() C.termage_origin {
	v := C.termage_origin{col: C.uint32_t(o.Col), row: C.uint32_t(o.Row)}
	if o.PreserveCursor {
		v.preserve_cursor = 1
	}
	if o.SynchronizedOutput {
		v.synchronized_output = 1
	}
	return v
}

// SetOrigin anchors static draws and timed animations. Flush before changing
// origin and stop any active animation first. Nil restores standalone output.
func (ctx *Context) SetOrigin(o *Origin) error {
	if err := ctx.live(); err != nil {
		return err
	}
	defer runtime.KeepAlive(ctx)
	if o == nil {
		return statusError(C.termage_set_origin(ctx.ptr, nil))
	}
	v := o.native()
	return statusError(C.termage_set_origin(ctx.ptr, &v))
}

// SurfaceOptions reserves a non-overlapping rectangle. Cols and Rows must be positive.
type SurfaceOptions struct {
	Origin
	Placement
}

func (o SurfaceOptions) native() (C.termage_origin, C.termage_placement) {
	p := C.termage_placement{cols: C.uint32_t(o.Cols), rows: C.uint32_t(o.Rows), halign: C.int32_t(o.HAlign), valign: C.int32_t(o.VAlign), layer: o.Layer.native(), offset_x_px: C.uint32_t(o.OffsetXPx), offset_y_px: C.uint32_t(o.OffsetYPx), padding: o.Padding.native()}
	if o.PreserveAspect {
		p.preserve_aspect = 1
	}
	return o.Origin.native(), p
}

// Surface owns an independent renderer. Serialize calls sharing a Context.
// Close all surfaces before closing their parent.
type Surface struct {
	ctx *Context
	ptr *C.termage_surface
}

// NewSurface shares the resolved protocol, geometry and output sink of ctx.
func (ctx *Context) NewSurface(options SurfaceOptions) (*Surface, error) {
	if err := ctx.live(); err != nil {
		return nil, err
	}
	o, p := options.native()
	var ptr *C.termage_surface
	if err := statusError(C.termage_surface_create(ctx.ptr, &o, &p, &ptr)); err != nil {
		return nil, err
	}
	ctx.activeChildren.Add(1)
	s := &Surface{ctx: ctx, ptr: ptr}
	runtime.SetFinalizer(s, func(s *Surface) { _ = s.Close() })
	return s, nil
}

// Configure clears the old rectangle and applies the new options to future frames.
func (s *Surface) Configure(options SurfaceOptions) error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	o, p := options.native()
	return statusError(C.termage_surface_configure(s.ptr, &o, &p))
}

// Present submits a packed frame synchronously. The caller can reuse pixels on return.
func (s *Surface) Present(pixels []byte, width, height, stride uint32, format PixelFormat) error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	if err := validateFramePixels(pixels, width, height, stride, format); err != nil {
		return err
	}
	defer runtime.KeepAlive(s)
	return statusError(C.present_pixels(s.ptr, (*C.uint8_t)(unsafe.Pointer(&pixels[0])), C.uint32_t(width), C.uint32_t(height), C.uint32_t(stride), C.termage_pixel_format(format)))
}

// PresentRGBA presents an RGBA8 frame on the application's clock.
func (s *Surface) PresentRGBA(pixels []byte, width, height, stride uint32) error {
	return s.Present(pixels, width, height, stride, PixelFormatRGBA32)
}

// Draw presents a decoded image synchronously without transferring ownership.
func (s *Surface) Draw(img *Image) error {
	if s == nil || s.ptr == nil || img == nil || img.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	defer runtime.KeepAlive(img)
	return statusError(C.termage_surface_draw(s.ptr, img.ptr))
}

// Clear stops the renderer and clears its output. The surface remains reusable.
func (s *Surface) Clear() error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	return statusError(C.termage_surface_clear(s.ptr))
}

// SurfaceStats counts successful submissions and cumulative writer activity.
type SurfaceStats struct {
	Frames, BytesWritten, Packets uint64
	WriteTime                     time.Duration
}

// Stats returns totals accumulated since creation up to this call. Stats are
// unavailable after Close, which may itself write additional cleanup output.
func (s *Surface) Stats() (SurfaceStats, error) {
	if s == nil || s.ptr == nil {
		return SurfaceStats{}, ErrClosed
	}
	defer runtime.KeepAlive(s)
	var v C.termage_surface_stats
	err := statusError(C.termage_surface_get_stats(s.ptr, &v))
	return SurfaceStats{uint64(v.frames), uint64(v.bytes_written), uint64(v.packets), time.Duration(v.write_ns)}, err
}

// Close clears and releases the surface. Repeated calls are harmless.
func (s *Surface) Close() error {
	if s == nil || s.ptr == nil {
		return nil
	}
	runtime.SetFinalizer(s, nil)
	err := statusError(C.termage_surface_destroy(s.ptr))
	s.ptr = nil
	s.ctx.activeChildren.Add(-1)
	s.ctx = nil
	return err
}

// SetOcclusions replaces the zero-based absolute screen rectangles that sit in
// front of this surface, such as menus and toasts. Cell backends skip these
// cells on the next submission. Kitty accepts a non-empty set as a no-op only
// while the surface layer is BehindBackground; otherwise it returns
// ErrUnsupported, as do Sixel and iTerm2.
func (s *Surface) SetOcclusions(rects ...Rect) error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	var ptr *C.termage_rect
	var count C.size_t
	if len(rects) > 0 {
		converted := make([]C.termage_rect, len(rects))
		for i, r := range rects {
			converted[i] = r.native()
		}
		ptr = &converted[0]
		count = C.size_t(len(converted))
		defer runtime.KeepAlive(converted)
	}
	return statusError(C.termage_surface_set_occlusions(s.ptr, ptr, count))
}

// ClearOcclusions releases every active occlusion rectangle. The next
// submission repaints the exposed cells.
func (s *Surface) ClearOcclusions() error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	return statusError(C.termage_surface_set_occlusions(s.ptr, nil, 0))
}

// SetLayer changes the stacking layer for subsequent submissions without
// clearing or reconfiguring the surface.
func (s *Surface) SetLayer(layer Layer) error {
	if s == nil || s.ptr == nil {
		return ErrClosed
	}
	defer runtime.KeepAlive(s)
	return statusError(C.termage_surface_set_layer(s.ptr, layer.native()))
}

// PlaybackOptions controls finite animations. Zero values play once at source
// speed. Loops counts complete passes, with -1 meaning repeat until canceled.
// MinDelay limits the fastest frame interval. Zero uses one millisecond.
type PlaybackOptions struct {
	Loops    int
	Speed    float64
	MinDelay time.Duration
	DropLate bool
}

// Play plays decoded frames on the surface and returns after the last frame's
// delay or cancellation. It leaves the last picture visible. The animation
// remains owned by the caller. Do not mutate it during playback.
func (s *Surface) Play(ctx context.Context, a *Animation, opts PlaybackOptions) error {
	if s == nil || s.ptr == nil || a == nil {
		return ErrClosed
	}
	if ctx == nil || opts.Loops < -1 || opts.MinDelay < 0 || opts.Speed < 0 || math.IsNaN(opts.Speed) || math.IsInf(opts.Speed, 0) {
		return ErrInvalidArgument
	}
	if opts.Speed == 0 {
		opts.Speed = 1
	}
	if opts.Loops == 0 {
		opts.Loops = 1
	}
	if opts.MinDelay == 0 {
		opts.MinDelay = time.Millisecond
	}
	defer runtime.KeepAlive(a)
	n, err := a.FrameCount()
	if err != nil {
		return err
	}
	if n == 0 {
		return ErrInvalidArgument
	}
	w, h, err := a.Size()
	if err != nil {
		return err
	}
	deadline := time.Now()
	for pass := 0; opts.Loops < 0 || pass < opts.Loops; pass++ {
		for i := uint32(0); i < n; i++ {
			if err := ctx.Err(); err != nil {
				return err
			}
			ms, err := a.FrameDelay(i)
			if err != nil {
				return err
			}
			ns := float64(ms) * float64(time.Millisecond) / opts.Speed
			if ns >= float64(math.MaxInt64) {
				return ErrInvalidArgument
			}
			delay := max(opts.MinDelay, time.Duration(ns))
			deadline = deadline.Add(delay)
			if opts.DropLate && i+1 < n && time.Until(deadline) <= 0 {
				continue
			}
			pixels, stride, err := a.FramePixels(i)
			if err != nil {
				return err
			}
			if err := s.PresentRGBA(pixels, w, h, stride); err != nil {
				return err
			}
			if wait := time.Until(deadline); wait > 0 {
				timer := time.NewTimer(wait)
				select {
				case <-ctx.Done():
					timer.Stop()
					return ctx.Err()
				case <-timer.C:
				}
			}
		}
	}
	return nil
}
