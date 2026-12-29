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

Termage requires Node.js 18 or newer on Unix. Windows is not supported.

Install a C compiler, `make`, and Python 3, then run the following command.

```sh
npm install @nathansan/termage
```

The package builds its native addon from source during installation.
`node-gyp` downloads the Node.js headers automatically. To use local headers,
set `npm_config_nodedir` to the root of your Node.js source or headers directory.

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
