# Termage for Node.js

`@nathansan/termage` renders images, animations, and surfaces in the terminal
through a Node-API 8 native addon. The CommonJS and ES module entry points
expose the same API. The bundled
`index.d.ts` provides TypeScript declarations.

The package supports Unix. Its manifest excludes Windows (`win32`).

## Install

```sh
npm install @nathansan/termage
```

The package ships no prebuilt binaries. Installation runs `node-gyp rebuild`,
which compiles the addon and the bundled Termage amalgamation, so the machine
needs:

- Node.js 18 or newer
- a C compiler
- `make`
- Python 3
- Node headers: node-gyp downloads them from nodejs.org, or you can point it at
  a local copy with `npm_config_nodedir`

## Display an image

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

The CommonJS entry point exports the same values:

```js
const { Context } = require('@nathansan/termage');
```

`detect()` returns a Promise. Await it before making another call on the same
context. Detection requires a file-descriptor sink or no writer. Contexts
with a JavaScript `write` callback reject asynchronous detection. Close images
and contexts when finished.

## TypeScript

The declarations in `index.d.ts` cover the classes, options, and exported
values. When `skipLibCheck` is off, use TypeScript 5.2 or newer and install
`@types/node`. The declarations reference `Buffer` and `[Symbol.dispose]`, which
requires the `ESNext.Disposable` library.

## Version

`version()` returns the version compiled into the native library. Source
builds may report a development version based on Git metadata.

## Animation

Load a finite GIF or WebP and schedule ticks using the returned deadline.
Timestamps accept non-negative safe integer numbers or `bigint` values.

```js
const { Animation, Context } = require('@nathansan/termage');
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const context = new Context({ writeFd: 1 });

async function play() {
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
}

play().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
```

Streaming animations use `Animation.create()`, `pushFrameCopy()` or
`pushFrameRef()`, `setSource()`, `setOptions()`, `play()`/`tick()`, and
`endStream()`. `pushFrameCopy()` copies pixel data before returning.
`pushFrameRef()` borrows the supplied buffer until Termage invokes its native
release callback, so the addon retains the buffer and callers must not mutate
it while it is queued. `setSource()` accepts a synchronous `nextFrame()`
callback that returns a frame descriptor or `null` at end of stream, with
optional `seek()`, `close()`, and `cancel()` callbacks. `framePixels()` returns
an independent copy of decoded pixels.

See the [language quickstarts](../../docs/bindings.md#javascript-and-typescript)
for detection and module examples.
