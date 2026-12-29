# Termage for Node.js

Render images, animations, and drawing surfaces in your terminal with Node.js.
The package supports ES modules and CommonJS and includes TypeScript declarations.

## Gallery

Compare Kitty graphics, iTerm2, SIXEL, Halfblock, Dot-cell, and BlockFit on the
same six sample images.

![Six Termage renderer panels, each showing the same six sample images](https://raw.githubusercontent.com/davidson-nathan/termage/main/docs/images/renderer-gallery.png)

See the [gallery guide](https://github.com/davidson-nathan/termage/blob/main/docs/gallery.md)
for instructions on running it from the repository.

## Install

The native backend requires Node.js 18 or newer and a C compiler. Windows x64 is a target pending emulator validation. The Wasm backend also supports browsers.

Install a C compiler, `make`, and Python 3, then run the following command.

```sh
npm install @nathansan/termage
```

The package attempts to build its native addon from source during installation.
`node-gyp` downloads the Node.js headers automatically. To use local headers,
set `npm_config_nodedir` to the root of your Node.js source or headers directory.
If the build fails, the WebAssembly backend remains available.
Set `TERMAGE_SKIP_NATIVE=1` to skip the native build.

## Browsers and WebAssembly

Import `@nathansan/termage` in both Node.js and browser applications. Node.js
selects the native addon. Browser bundlers select and initialize the portable
backend automatically. Browser builds need ESM and top-level `await` support.

```ts
import { Context } from '@nathansan/termage';

const context = new Context({
  write: bytes => terminal.write(bytes), // for example, an xterm.js terminal
  protocolOverride: 1,                 // half-block output
});
try {
  const response = await fetch('/picture.png');
  if (!response.ok) throw new Error(`HTTP ${response.status}`);
  const image = context.loadImage(new Uint8Array(await response.arrayBuffer()));
  try {
    context.draw(image);
    context.flush();
  } finally {
    image.close();
  }
} finally {
  context.close();
}
```

Termage produces terminal escape sequences. Supply a compatible terminal emulator
or another byte sink. The default protocol is half-block. Select another protocol
only if the destination supports it. Browser contexts do not probe a TTY or
accept filesystem paths. The portable API includes image decoding, RGBA input,
drawing, and GIF/WebP and streamed animation playback. Native-only surfaces,
probe APIs, and borrowed frame/source callbacks remain available in the Node addon.
Closing a portable context also closes its images and animations.

Browser bundlers must support the `browser` package export condition. The root
browser entry embeds its WebAssembly, so there is no separate asset to configure.
The browser backend uses WebAssembly internally. Node.js
applications can explicitly select it with `@nathansan/termage/wasm` when needed.
The root also exports `initTermage()` for code that prefers an asynchronous API.

The Wasm files are included in the package. If your deployment serves them from
another location, pass `locateFile` to `initTermage`. You can instead provide
already-loaded WebAssembly bytes with `wasmBinary`.
Serve `.wasm` files with the `application/wasm` content type.

### Build and test the Wasm backend

From the repository root, with Python 3 and Emscripten 7.0.5 activated, run

```sh
python3 bindings/nodejs/wasm/build.py
node --test bindings/nodejs/wasm/test/*.test.mjs
```

The build produces browser/worker and Node ES modules under
`bindings/nodejs/wasm/generated/`. Commit the generated files when changing the
C implementation or bridge. To run the browser smoke test, serve the repository
root over HTTP and open `bindings/nodejs/wasm/test/browser.html`.

## Display an image

Save this example as `display.mjs` and run `node display.mjs` from the directory
containing `picture.png`. The context reads terminal responses from standard
input (fd 0) and writes the image to standard output (fd 1).

```js
import { Context } from '@nathansan/termage';

const context = new Context({ writeFd: 1 });
try {
  await context.detect(0);
  const image = context.loadImage('picture.png');
  try {
    context.draw(image);
    context.flush();
  } finally {
    image.close();
  }
} finally {
  context.close();
}
```

Always await `detect()` before using the same context again. Detection works
with a file descriptor or no writer. It rejects the promise if you supply a
JavaScript `write` callback. Use `finally` to close resources even if rendering fails.

For CommonJS, replace the import with the following line and put the code
that uses `await` inside an async function.

```js
const { Context } = require('@nathansan/termage');
```

## Play an animation

For a finite GIF or animated WebP, `play()` returns the time of the next
update in milliseconds. Wait until that time, then call `tick()` to get the
next deadline. The loop ends when the deadline is zero.

```js
import { setTimeout as sleep } from 'node:timers/promises';
import { Animation, Context } from '@nathansan/termage';

const context = new Context({ writeFd: 1 });
try {
  await context.detect(0);
  const animation = Animation.load(context, 'animated.gif');
  try {
    let due = animation.play(Date.now());
    while (due > 0) {
      await sleep(Math.max(0, Number(due) - Date.now()));
      due = animation.tick(Date.now());
    }
  } finally {
    animation.close();
  }
} finally {
  context.close();
}
```

Timestamps can be non-negative safe integers or `bigint` values.

### Stream frames

Start with `Animation.create()` and configure playback with `setOptions()`.
Choose how to supply frames based on who owns the pixel data.

- `pushFrameCopy()` copies the pixels immediately. You can reuse the buffer
  as soon as the call returns.
- `pushFrameRef()` borrows the buffer until the native release callback runs.
  The addon keeps the buffer alive. Leave its contents unchanged while queued.
- `setSource()` pulls frames from a synchronous `nextFrame()` callback. Return
  a frame descriptor or `null` at the end of the stream. You can also provide
  `seek()`, `close()`, and `cancel()` callbacks.

Use `play()` and `tick()` as above. If you push frames, call `endStream()` after
the last frame. To read decoded pixels, `framePixels()` returns a separate copy.

## TypeScript

The bundled `index.d.ts` uses `Buffer` and `Symbol.dispose`. If you have
`skipLibCheck` disabled, use TypeScript 5.2 or newer, install `@types/node`,
and include `ESNext.Disposable` in your TypeScript libraries.

## Version

`version()` returns the version compiled into the native library. Source
builds may report a development version based on Git metadata.

See the [language quickstarts](https://github.com/davidson-nathan/termage/blob/main/docs/bindings.md#javascript-and-typescript)
for detection and module examples.

## Protocol selection

Use `setProtocolAuto()` and `setProtocolPreferred(protocol)` to change selection between operations. Detect again before drawing. A preference falls back to automatic selection when the available evidence rules it out. A named `TERMAGE_PROTOCOL` takes priority.

After detection, use `context.getProtocol()` to read the selected protocol.
