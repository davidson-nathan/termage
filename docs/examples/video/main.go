// Command video displays a local video using ffmpeg for decoding and Termage
// for terminal rendering. Run in an interactive terminal.
package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"os/signal"
	"syscall"
	"time"

	termage "github.com/davidson-nathan/termage/bindings/go"
)

func play(ctx context.Context, path string) (err error) {
	const width, height, fps = 320, 180, 15
	renderer, err := termage.NewContext(&termage.Config{WriteFD: int(os.Stdout.Fd())})
	if err != nil {
		return err
	}
	defer func() { err = errors.Join(err, renderer.Close()) }()
	if _, err = renderer.Detect(int(os.Stdout.Fd())); err != nil {
		return err
	}
	surface, err := renderer.NewSurface(termage.SurfaceOptions{
		Origin:    termage.Origin{Col: 0, Row: 0, PreserveCursor: true},
		Placement: termage.Placement{Cols: 40, Rows: 12, PreserveAspect: true},
	})
	if err != nil {
		return err
	}
	defer func() { err = errors.Join(err, surface.Close()) }()

	// Cancel the decoder on any early return, then reap it.
	decodeCtx, cancel := context.WithCancel(ctx)
	defer cancel()
	filter := "fps=15,scale=320:180:force_original_aspect_ratio=decrease,pad=320:180:(ow-iw)/2:(oh-ih)/2"
	cmd := exec.CommandContext(decodeCtx, "ffmpeg", "-v", "error", "-nostdin",
		"-i", path, "-map", "0:v:0", "-an", "-vf", filter,
		"-pix_fmt", "rgba", "-f", "rawvideo", "pipe:1")
	cmd.Stderr = os.Stderr
	pipe, err := cmd.StdoutPipe()
	if err != nil {
		return err
	}
	if err = cmd.Start(); err != nil {
		return err
	}
	waited := false
	defer func() {
		if !waited {
			cancel()
			_ = cmd.Wait()
		}
	}()

	frame := make([]byte, width*height*4)
	var start time.Time
	var index int64
	for {
		_, err = io.ReadFull(pipe, frame)
		if err == io.EOF {
			break
		}
		if err != nil {
			return fmt.Errorf("read frame: %w", err)
		}
		if index == 0 {
			start = time.Now()
		}
		due := start.Add(time.Duration(index) * time.Second / fps)
		if delay := time.Until(due); delay > 0 {
			timer := time.NewTimer(delay)
			select {
			case <-ctx.Done():
				timer.Stop()
				return ctx.Err()
			case <-timer.C:
			}
		}
		if err := ctx.Err(); err != nil {
			return err
		}
		if err = surface.PresentRGBA(frame, width, height, width*4); err != nil {
			return err
		}
		index++
	}
	err = cmd.Wait()
	waited = true
	return err
}

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "usage: video <file>")
		os.Exit(2)
	}
	ctx, cancel := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	err := play(ctx, os.Args[1])
	cancel()
	if err != nil && err != context.Canceled {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
