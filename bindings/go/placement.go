// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build unix || windows

package termage

// #include "termage_cgo.h"
import "C"

// CellPadding reserves space inside the target rectangle, in terminal cells.
type CellPadding struct {
	Top, Right, Bottom, Left uint32
}

// CellPaddingAll reserves the same number of cells on every side.
func CellPaddingAll(cells uint32) CellPadding { return CellPaddingSymmetric(cells, cells) }

// CellPaddingSymmetric reserves equal space on opposite sides.
func CellPaddingSymmetric(vertical, horizontal uint32) CellPadding {
	return CellPadding{Top: vertical, Right: horizontal, Bottom: vertical, Left: horizontal}
}

func (i CellPadding) native() C.termage_cell_padding {
	return C.termage_cell_padding{top: C.uint32_t(i.Top), right: C.uint32_t(i.Right), bottom: C.uint32_t(i.Bottom), left: C.uint32_t(i.Left)}
}

// LayerPlane selects where an image sits relative to terminal text and cell
// backgrounds.
type LayerPlane uint8

const (
	// LayerAboveText draws the image in front of text and backgrounds. It is
	// the zero value and the default.
	LayerAboveText LayerPlane = iota
	// LayerBehindText draws the image behind text glyphs but above colored
	// cell backgrounds.
	LayerBehindText
	// LayerBehindBackground draws the image behind both text and colored cell
	// backgrounds, so opaque UI panels cover it.
	LayerBehindBackground
)

// Layer expresses stacking intent. Order breaks ties within a plane; higher
// values sit closer to the viewer.
type Layer struct {
	Plane LayerPlane
	Order uint32
}

// AboveText draws in front of text and backgrounds.
func AboveText(order uint32) Layer { return Layer{Plane: LayerAboveText, Order: order} }

// BehindText draws behind text glyphs but above colored backgrounds.
func BehindText(order uint32) Layer { return Layer{Plane: LayerBehindText, Order: order} }

// BehindBackground draws behind text and colored backgrounds.
func BehindBackground(order uint32) Layer {
	return Layer{Plane: LayerBehindBackground, Order: order}
}

func (l Layer) native() C.termage_layer {
	return C.termage_layer{plane: C.termage_layer_plane(l.Plane), order: C.uint32_t(l.Order)}
}

// Rect is a zero-based terminal cell rectangle.
type Rect struct {
	Col, Row, Cols, Rows uint32
}

func (r Rect) native() C.termage_rect {
	return C.termage_rect{col: C.uint32_t(r.Col), row: C.uint32_t(r.Row), cols: C.uint32_t(r.Cols), rows: C.uint32_t(r.Rows)}
}

// LayerCapabilities reports native layering support for the resolved backend.
type LayerCapabilities struct {
	// BehindText reports that images can be drawn behind text glyphs.
	BehindText bool
	// BehindBackground reports that images can be drawn behind colored cell
	// backgrounds, so opaque UI panels cover them.
	BehindBackground bool
	// ImageStacking reports that overlapping images are ordered natively.
	ImageStacking bool
	// CellOcclusion reports that cell renderers can mask rectangular popups.
	CellOcclusion bool
	// RasterOcclusion indicates optional software clipping. Activate it with
	// host-verified cell dimensions on a surface. It does not imply safe erase.
	RasterOcclusion bool
}

// SupportsForegroundUI reports whether opaque popups can stay in front of a
// surface without hiding or pausing it.
func (c LayerCapabilities) SupportsForegroundUI() bool {
	return c.BehindBackground || c.CellOcclusion
}

// Placement controls how an image is fitted into the terminal grid.
// A nil Placement in Draw selects C defaults (natural size, aspect preserved).
type Placement struct {
	Cols           uint32 // 0 = natural size
	Rows           uint32
	PreserveAspect bool   // default true when using DefaultPlacement
	HAlign         int32  // -1 left, 0 center, 1 right
	VAlign         int32  // -1 top, 0 middle, 1 bottom
	Layer          Layer  // stacking plane and order
	OffsetXPx      uint32 // Kitty graphics protocol precise placement
	OffsetYPx      uint32
	Padding        CellPadding // Each padded axis needs an explicit size larger than its padding.
}

// DefaultPlacement returns a placement with preserve-aspect enabled and
// the given column width (rows = 0 = natural).
func DefaultPlacement(cols uint32) Placement {
	return Placement{
		Cols:           cols,
		PreserveAspect: true,
	}
}
