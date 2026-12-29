# Windows interactive smoke tests

These release checks require a visible native desktop. The records below remain
pending until someone runs each check in the named emulator.

Build the samples using the [Windows build guide](build-install-package.md#windows-x64-target).
Run these commands from the repository root in PowerShell.

```powershell
$env:TERMAGE_PROTOCOL = "blockfit"
.\build\windows\showpng.exe tests/fixtures/png/rgba_gradient.png 30 10
.\build\windows\windows_smoke.exe tests/fixtures/gif/animated.gif gif
.\build\windows\windows_smoke.exe tests/fixtures/webp/animated.webp webp
$env:TERMAGE_PROTOCOL = "halfblock"
.\build\windows\windows_smoke.exe tests/fixtures/gif/animated.gif gif
$env:TERMAGE_PROTOCOL = "dot-cell"
.\build\windows\windows_smoke.exe tests/fixtures/webp/animated.webp webp
Remove-Item Env:TERMAGE_PROTOCOL
```

For Windows Terminal, also set `TERMAGE_PROTOCOL=sixel` and repeat both
animation runs. Repeat BlockFit with the documented grid and glyph settings
and Dot-cell with each resolution and dither setting. Resize the window during
playback and compare the grid reported at the end. Check placement, cursor
restoration, clear-region behavior, color and glyph coverage. Run without an
override to check automatic selection. Use `cmd /c` redirection to compare
binary output with a forced renderer.

In Classic Console Host, verify the visible host in the Windows terminal
settings. Remove inherited `WT_SESSION` for the automatic fallback check,
then force each text renderer. Test an inherited hint with an explicit
BlockFit override. SIXEL display is outside the Classic support target.
Record VT activation failures and font or color limitations.

## Windows Terminal record

| Field | Result |
| --- | --- |
| Windows build, Terminal version, compiler, font, output path | Pending |
| Automatic selection and SIXEL | Pending |
| Halfblock, BlockFit, Dot-cell, color and glyph settings | Pending |
| Resize, placement, clear, scrolling and GIF/WebP playback | Pending |
| Redirected output and repeated context teardown | Pending |

## Classic Console Host record

| Field | Result |
| --- | --- |
| Windows build, compiler, font, output path | Pending |
| VT activation and automatic BlockFit | Pending |
| Halfblock, BlockFit, Dot-cell, color and glyph settings | Pending |
| Resize, placement, clear, scrolling and GIF/WebP playback | Pending |
| Inherited hint override and redirected output | Pending |

## Build checks performed

Linux x86-64 with GCC 14.2 passed 45 CTest tests. The Rust, Go, Python and
Node contract suites passed on Linux. A MinGW GCC 14 cross-build compiled the
Windows static library, DLL, samples, unit tests and amalgamation. DLL export
inspection found all 38 symbols in the frozen ABI baseline. Windows executables
were not validated on a native Windows host.

The Linux release comparison used the vendored JPEG/WebP codecs with SVG off.
Three alternating BlockFit runs, each with 30 frames and five warmups, reported
median CPU times of 15.966 ms for Plan 165 and 16.148 ms for the current build.
Both produced 61,582 bytes per frame. These timings are local measurements and
can vary with host load. macOS comparison remains pending.
