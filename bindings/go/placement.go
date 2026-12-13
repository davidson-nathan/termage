// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build unix

package termage

// #include "termage_cgo.h"
import "C"

// Insets reserves space inside the target rectangle, in terminal cells.
type Insets struct {
	Top, Right, Bottom, Left uint32
}

// All reserves the same number of cells on every side.
func All(cells uint32) Insets { return Symmetric(cells, cells) }

// Symmetric reserves equal space on opposite sides.
func Symmetric(vertical, horizontal uint32) Insets {
	return Insets{Top: vertical, Right: horizontal, Bottom: vertical, Left: horizontal}
}

func (i Insets) native() C.termage_insets {
	return C.termage_insets{top: C.uint32_t(i.Top), right: C.uint32_t(i.Right), bottom: C.uint32_t(i.Bottom), left: C.uint32_t(i.Left)}
}

// Placement controls how an image is fitted into the terminal grid.
// A nil Placement in Draw selects C defaults (natural size, aspect preserved).
type Placement struct {
	Cols           uint32 // 0 = natural size
	Rows           uint32
	PreserveAspect bool   // default true when using DefaultPlacement
	HAlign         int32  // -1 left, 0 center, 1 right
	VAlign         int32  // -1 top, 0 middle, 1 bottom
	ZIndex         int32  // Kitty graphics protocol only; 0 = text layer
	OffsetXPx      uint32 // Kitty graphics protocol precise placement
	OffsetYPx      uint32
	Padding        Insets // Each padded axis needs an explicit size larger than its padding.
}

// DefaultPlacement returns a placement with preserve-aspect enabled and
// the given column width (rows = 0 = natural).
func DefaultPlacement(cols uint32) Placement {
	return Placement{
		Cols:           cols,
		PreserveAspect: true,
	}
}
