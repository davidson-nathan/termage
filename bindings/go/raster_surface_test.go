// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build unix || windows

package termage_test

import (
	"bytes"
	"encoding/base64"
	"errors"
	"image/png"
	"regexp"
	"runtime"
	"strconv"
	"testing"

	tg "github.com/davidson-nathan/termage/bindings/go"
)

func TestManagedRasterTransitions(t *testing.T) {
	t.Setenv("TERM", "xterm-256color")
	t.Setenv("TMUX", "")
	t.Setenv("STY", "")
	protocols := []tg.Protocol{tg.ProtocolSixel}
	if runtime.GOOS != "windows" {
		protocols = append(protocols, tg.ProtocolITerm2)
	}
	for _, p := range protocols {
		t.Run(p.String(), func(t *testing.T) {
			ctx, output := capture(t, p)
			opts := tg.SurfaceOptions{Origin: tg.Origin{Col: 2, Row: 1, PreserveCursor: true},
				Placement: tg.Placement{Cols: 4, Rows: 3, HAlign: -1, VAlign: -1}}
			policy := tg.SurfacePolicy{HostManaged: true, RasterClip: true,
				ExperimentalITerm2: p == tg.ProtocolITerm2, CellWidthPx: 4, CellHeightPx: 5}
			if _, err := ctx.NewSurfaceWithPolicy(opts, tg.SurfacePolicy{RasterClip: true}); !errors.Is(err, tg.ErrInvalidArgument) {
				t.Fatalf("missing geometry/policy: %v", err)
			}
			s, err := ctx.NewSurfaceWithPolicy(opts, policy)
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, s)
			caps, err := s.Capabilities()
			if err != nil || !caps.HostManaged || !caps.RasterClip || caps.Experimental != policy.ExperimentalITerm2 {
				t.Fatal(caps, err)
			}
			pixels := bytes.Repeat([]byte{255, 80, 40, 255}, 16*15)
			present := func() {
				t.Helper()
				if err := s.PresentRGBA(pixels, 16, 15, 64); err != nil {
					t.Fatal(err)
				}
			}
			present()
			generation, err := s.Generation()
			if err != nil {
				t.Fatal(err)
			}
			output.Reset()
			if err := s.SetOcclusions(tg.Rect{Col: 3, Row: 2, Cols: 2, Rows: 1}); err != nil || output.Len() != 0 {
				t.Fatal("mask update wrote output", err)
			}
			damage, err := s.Damage()
			if err != nil || damage != (tg.Rect{Col: 3, Row: 2, Cols: 2, Rows: 1}) {
				t.Fatal(damage, err)
			}
			if err := s.AckDamage(); err != nil {
				t.Fatal(err)
			}
			if err := s.PresentAtGeneration(pixels, 16, 15, 64, tg.PixelFormatRGBA32, generation); !errors.Is(err, tg.ErrStale) || output.Len() != 0 {
				t.Fatal("stale frame was accepted", err)
			}
			generation, err = s.Generation()
			if err != nil {
				t.Fatal(err)
			}
			if err := s.PresentAtGeneration(pixels, 16, 15, 64, tg.PixelFormatRGBA32, generation); err != nil {
				t.Fatal(err)
			}
			for i := 0; i < 4; i++ {
				if err := s.SetOcclusions(tg.Rect{Col: uint32(2 + i), Row: 1, Cols: 1, Rows: 2}); err != nil {
					t.Fatal(err)
				}
				present()
			}
			if p == tg.ProtocolITerm2 {
				tiles := regexp.MustCompile(`\x1b\[([0-9]+);([0-9]+)H\x1b\]1337;File=size=[0-9]+;inline=1;width=([0-9]+)px;height=([0-9]+)px;preserveAspectRatio=0:([A-Za-z0-9+/=]+)\x1b\\`)
				matches := tiles.FindAllSubmatch(output.Bytes(), -1)
				if len(matches) == 0 {
					t.Fatal("missing positioned inline tiles")
				}
				for _, tile := range matches {
					w, _ := strconv.Atoi(string(tile[3]))
					h, _ := strconv.Atoi(string(tile[4]))
					data, err := base64.StdEncoding.DecodeString(string(tile[5]))
					if err != nil {
						t.Fatal(err)
					}
					img, err := png.Decode(bytes.NewReader(data))
					if err != nil || img.Bounds().Dx() != w || img.Bounds().Dy() != h {
						t.Fatal("incorrect tile dimensions", err)
					}
				}
			}
			if err := s.ClearOcclusions(); err != nil {
				t.Fatal(err)
			}
			present()
			if err := s.SetOcclusions(tg.Rect{Col: 2, Row: 1, Cols: 4, Rows: 3},
				tg.Rect{Col: 3, Row: 2, Cols: 1, Rows: 1}); err != nil {
				t.Fatal(err)
			}
			output.Reset()
			present()
			if bytes.Contains(output.Bytes(), []byte("\x1bP0;1q")) ||
				bytes.Contains(output.Bytes(), []byte("\x1b]1337;File=")) {
				t.Fatal("fully occluded frame emitted an image")
			}
			if err := s.ClearOcclusions(); err != nil {
				t.Fatal(err)
			}
			output.Reset()
			if err := s.SetCellSize(5, 6); err != nil || output.Len() != 0 {
				t.Fatal("geometry update emitted cleanup", err)
			}
			damage, err = s.Damage()
			if err != nil || damage != (tg.Rect{Col: 2, Row: 1, Cols: 4, Rows: 3}) {
				t.Fatal(damage, err)
			}
			present()
			output.Reset()
			if err := s.Clear(); err != nil || output.Len() != 0 {
				t.Fatal("managed clear emitted cleanup", err)
			}
		})
	}
}

func TestManagedOutputFailureReportsDamage(t *testing.T) {
	fail := false
	ctx, err := tg.NewContext(&tg.Config{ProtocolOverride: tg.ProtocolSixel, WriteFunc: func([]byte) error {
		if fail {
			return errors.New("simulated partial write")
		}
		return nil
	}})
	if err != nil {
		t.Fatal(err)
	}
	defer closeChecked(t, ctx)
	s, err := ctx.NewSurfaceWithPolicy(tg.SurfaceOptions{
		Origin: tg.Origin{Col: 2, Row: 1}, Placement: tg.Placement{Cols: 4, Rows: 3},
	}, tg.SurfacePolicy{HostManaged: true, RasterClip: true, CellWidthPx: 4, CellHeightPx: 5})
	if err != nil {
		t.Fatal(err)
	}
	defer closeChecked(t, s)
	pixels := bytes.Repeat([]byte{100, 20, 50, 255}, 16)
	if err := s.PresentRGBA(pixels, 4, 4, 16); err != nil {
		t.Fatal(err)
	}
	fail = true
	if err := s.PresentRGBA(pixels, 4, 4, 16); err == nil {
		t.Fatal("expected writer failure")
	}
	damage, err := s.Damage()
	if err != nil || damage != (tg.Rect{Col: 2, Row: 1, Cols: 4, Rows: 3}) {
		t.Fatal(damage, err)
	}
	fail = false
	if err := s.PresentRGBA(pixels, 4, 4, 16); err != nil {
		t.Fatal(err)
	}
}

func TestKittyLayerChangeRecreatesPlacement(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("Kitty unavailable")
	}
	ctx, output := capture(t, tg.ProtocolKittyGraphics)
	s, err := ctx.NewSurfaceWithPolicy(tg.SurfaceOptions{
		Origin: tg.Origin{Col: 2, Row: 1}, Placement: tg.Placement{Cols: 4, Rows: 3, Layer: tg.AboveText(0)},
	}, tg.SurfacePolicy{HostManaged: true})
	if err != nil {
		t.Fatal(err)
	}
	defer closeChecked(t, s)
	pixels := bytes.Repeat([]byte{100, 20, 50, 255}, 16)
	if err := s.PresentRGBA(pixels, 4, 4, 16); err != nil {
		t.Fatal(err)
	}
	output.Reset()
	if err := s.SetLayer(tg.BehindBackground(0)); err != nil || output.Len() != 0 {
		t.Fatal(err)
	}
	if err := s.PresentRGBA(pixels, 4, 4, 16); err != nil {
		t.Fatal(err)
	}
	if !bytes.Contains(output.Bytes(), []byte("z=-2147483647")) {
		t.Fatalf("missing background placement: %q", output.Bytes()[:min(150, output.Len())])
	}
}

func TestMultiplexerDisablesRasterClip(t *testing.T) {
	t.Setenv("TMUX", "/tmp/example,1,0")
	ctx, _ := capture(t, tg.ProtocolSixel)
	caps, err := ctx.LayerCapabilities()
	if err != nil || caps.RasterOcclusion {
		t.Fatal(caps, err)
	}
	_, err = ctx.NewSurfaceWithPolicy(tg.SurfaceOptions{
		Placement: tg.Placement{Cols: 4, Rows: 3},
	}, tg.SurfacePolicy{HostManaged: true, RasterClip: true, CellWidthPx: 4, CellHeightPx: 5})
	if !errors.Is(err, tg.ErrUnsupported) {
		t.Fatal(err)
	}
}
