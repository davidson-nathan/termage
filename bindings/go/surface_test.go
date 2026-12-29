// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0

//go:build unix || windows

package termage_test

import (
	"bytes"
	"context"
	"errors"
	"math/rand"
	"regexp"
	"runtime"
	"testing"

	tg "github.com/davidson-nathan/termage/bindings/go"
)

var protocols = []tg.Protocol{tg.ProtocolKittyGraphics, tg.ProtocolSixel, tg.ProtocolITerm2, tg.ProtocolBlockfit, tg.ProtocolHalfblock, tg.ProtocolDotCell}

func init() {
	if runtime.GOOS == "windows" {
		protocols = []tg.Protocol{tg.ProtocolSixel, tg.ProtocolBlockfit, tg.ProtocolHalfblock, tg.ProtocolDotCell}
	}
}

func capture(t *testing.T, p tg.Protocol) (*tg.Context, *bytes.Buffer) {
	t.Helper()
	buf := new(bytes.Buffer)
	ctx, err := tg.NewContext(&tg.Config{ProtocolOverride: p, WriteFunc: func(b []byte) error { _, err := buf.Write(b); return err }})
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		if err := ctx.Close(); err != nil {
			t.Error(err)
		}
	})
	return ctx, buf
}

func checkPacket(t *testing.T, b []byte, anchor string) {
	t.Helper()
	if !bytes.HasPrefix(b, []byte("\x1b[?2026h\x1b7"+anchor)) || !bytes.HasSuffix(b, []byte("\x1b8\x1b[?2026l")) || bytes.Contains(b, []byte("\x1b[2J")) || bytes.Count(b, []byte("\x1b8")) != 1 || bytes.Contains(b, []byte("\n")) {
		t.Fatalf("bad frame %q", b[:min(120, len(b))])
	}
}

func TestEmbeddedSurfaces(t *testing.T) {
	for _, p := range protocols {
		t.Run(p.String(), func(t *testing.T) {
			ctx, buf := capture(t, p)
			opts := tg.SurfaceOptions{Origin: tg.Origin{Col: 5, Row: 3, PreserveCursor: true, SynchronizedOutput: true}, Placement: tg.Placement{Cols: 6, Rows: 3, Layer: tg.BehindBackground(0)}}
			s, err := ctx.NewSurface(opts)
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, s)
			if ctx.Close() != tg.ErrAnimationLive {
				t.Fatal("parent closed early")
			}
			if s.PresentRGBA([]byte{1}, 2, 2, 8) != tg.ErrInvalidArgument {
				t.Fatal("accepted short slice")
			}
			data := bytes.Repeat([]byte{100, 55, 30, 255}, 8*8)
			var total int
			for i := 0; i < 5; i++ {
				buf.Reset()
				for j := 0; j < len(data); j += 4 {
					data[j] = byte(i * 50)
				}
				if err := s.PresentRGBA(data, 8, 8, 32); err != nil {
					t.Fatalf("frame %d: %v", i, err)
				}
				checkPacket(t, buf.Bytes(), "\x1b[4;6H")
				total += buf.Len()
			}
			stats, err := s.Stats()
			if err != nil || stats.Frames != 5 || stats.BytesWritten != uint64(total) {
				t.Fatal(stats, err)
			}
			opts.Row = 9
			if err := s.Configure(opts); err != nil {
				t.Fatal(err)
			}
			img, err := ctx.CreateRGBA(data, 8, 8, 32)
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, img)
			buf.Reset()
			if err := s.Draw(img); err != nil {
				t.Fatal(err)
			}
			checkPacket(t, buf.Bytes(), "\x1b[10;6H")
			if err := s.Close(); err != nil {
				t.Fatal(err)
			}
			if s.Clear() != tg.ErrClosed {
				t.Fatal("closed surface usable")
			}
		})
	}
}

func TestEmbeddedAnimation(t *testing.T) {
	for _, p := range protocols {
		t.Run(p.String(), func(t *testing.T) {
			ctx, buf := capture(t, p)
			o := tg.Origin{Col: 7, Row: 4}
			if err := ctx.SetOrigin(&o); err != nil {
				t.Fatal(err)
			}
			a, err := ctx.CreateAnimation()
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, a)
			pl := tg.Placement{Cols: 6, Rows: 3}
			for i := 0; i < 3; i++ {
				data := bytes.Repeat([]byte{byte(90 * i), 80, 30, 255}, 64)
				if err := a.PushFrameCopy(data, 8, 8, 32, tg.PixelFormatRGBA32, uint64(i)*10000000, 10000000); err != nil {
					t.Fatal(err)
				}
				buf.Reset()
				if i == 0 {
					_, err = a.Play(&pl, 10)
				} else {
					_, err = a.Tick(uint64(i+1) * 10)
				}
				if err != nil {
					t.Fatal(err)
				}
				if !bytes.HasPrefix(buf.Bytes(), []byte("\x1b[5;8H")) || bytes.Contains(buf.Bytes(), []byte("\x1b8")) {
					t.Fatalf("frame %d %q", i, buf.String()[:min(buf.Len(), 80)])
				}
				if ctx.SetOrigin(nil) == nil {
					t.Fatal("changed active session")
				}
			}
			if err := a.Stop(); err != nil {
				t.Fatal(err)
			}
			if err := ctx.SetOrigin(nil); err != nil {
				t.Fatal(err)
			}
		})
	}
}

func TestSurfacePlaybackAndProtection(t *testing.T) {
	for _, p := range []tg.Protocol{tg.ProtocolBlockfit, tg.ProtocolHalfblock, tg.ProtocolDotCell} {
		t.Run(p.String(), func(t *testing.T) {
			ctx, b := capture(t, p)
			s, err := ctx.NewSurface(tg.SurfaceOptions{Origin: tg.Origin{Col: 2, Row: 4}, Placement: tg.Placement{Cols: 3, Rows: 2}})
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, s)
			a, err := ctx.CreateAnimation()
			if err != nil {
				t.Fatal(err)
			}
			defer closeChecked(t, a)
			pixels := bytes.Repeat([]byte{255, 0, 0, 255}, 16)
			if err := a.FeedFrame(pixels, 4, 4, 16, 5); err != nil {
				t.Fatal(err)
			}
			if err := s.SetOcclusions(tg.Rect{Col: 2, Row: 4, Cols: 3, Rows: 2}); err != nil {
				t.Fatal(err)
			}
			if err := s.PresentRGBA(pixels, 4, 4, 16); err != nil {
				t.Fatal(err)
			}
			if bytes.Contains(b.Bytes(), []byte("38;")) {
				t.Fatalf("popup overwritten %q", b.String())
			}
			if err := s.ClearOcclusions(); err != nil {
				t.Fatal(err)
			}
			if err := s.Play(context.Background(), a, tg.PlaybackOptions{Loops: 2, Speed: 2}); err != nil {
				t.Fatal(err)
			}
			if !bytes.Contains(b.Bytes(), []byte("38;")) {
				t.Fatalf("missing repaint %q", b.String())
			}
			stats, err := s.Stats()
			if err != nil || stats.Frames != 3 {
				t.Fatal(stats, err)
			}
			canceled, cancel := context.WithCancel(context.Background())
			cancel()
			if s.Play(canceled, a, tg.PlaybackOptions{Loops: -1}) != context.Canceled {
				t.Fatal("cancellation ignored")
			}
		})
	}
}

func TestKittyIndependentSurfaces(t *testing.T) {
	if runtime.GOOS == "windows" {
		_, err := tg.NewContext(&tg.Config{ProtocolOverride: tg.ProtocolKittyGraphics, WriteFD: -1})
		if !errors.Is(err, tg.ErrUnsupported) {
			t.Fatal("expected unsupported", err)
		}
		return
	}
	ctx, b := capture(t, tg.ProtocolKittyGraphics)
	pixels := make([]byte, 128*128*4)
	_, _ = rand.New(rand.NewSource(1)).Read(pixels)
	ids := map[string]bool{}
	findID := regexp.MustCompile(",i=([0-9]+)")
	for _, row := range []uint32{0, 10} {
		s, err := ctx.NewSurface(tg.SurfaceOptions{Origin: tg.Origin{Row: row}, Placement: tg.Placement{Cols: 16, Rows: 8, Layer: tg.BehindBackground(0)}})
		if err != nil {
			t.Fatal(err)
		}
		defer closeChecked(t, s)
		for i := 0; i < 2; i++ {
			b.Reset()
			if err := s.PresentRGBA(pixels, 128, 128, 512); err != nil {
				t.Fatal(err)
			}
			out := b.String()
			id := findID.FindString(out)
			if id == "" || ids[id] || !bytes.Contains(b.Bytes(), []byte(",C=1")) || !bytes.Contains(b.Bytes(), []byte(",z=-2147483647")) || !bytes.Contains(b.Bytes(), []byte("\x1b_Gm=0,")) {
				t.Fatalf("unexpected kitty frame %q", out[:min(140, len(out))])
			}
			ids[id] = true
		}
	}
}

func TestSurfaceWriteFailure(t *testing.T) {
	fail := true
	protocol := tg.ProtocolITerm2
	if runtime.GOOS == "windows" {
		protocol = tg.ProtocolHalfblock
	}
	ctx, err := tg.NewContext(&tg.Config{ProtocolOverride: protocol, WriteFunc: func([]byte) error {
		if fail {
			return tg.ErrIO
		}
		return nil
	}})
	if err != nil {
		t.Fatal(err)
	}
	defer closeChecked(t, ctx)
	s, err := ctx.NewSurface(tg.SurfaceOptions{Placement: tg.Placement{Cols: 4, Rows: 2}})
	if err != nil {
		t.Fatal(err)
	}
	defer closeChecked(t, s)
	pix := []byte{255, 255, 255, 255}
	if err := s.PresentRGBA(pix, 1, 1, 4); !errors.Is(err, tg.ErrIO) {
		t.Fatal("missing write error", err)
	}
	fail = false
	if err := s.PresentRGBA(pix, 1, 1, 4); err != nil {
		t.Fatal(err)
	}
}
