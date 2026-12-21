# Termage for Node.js

`@nathansan/termage` renders images, animations, and surfaces in the terminal
through a Node-API 8 native addon. One API serves JavaScript and TypeScript:
the CommonJS and ES module entry points export the same classes, option
objects, and numeric enum values, and the bundled `index.d.ts` declares the
TypeScript surface.

Termage supports Unix only. Windows is not supported: the package manifest
excludes `win32`, so npm rejects the install instead of attempting the source
build.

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

## Use

```js
import { Context } from '@nathansan/termage';

const context = new Context({ write: (bytes) => process.stdout.write(bytes) });
const image = context.loadImage('picture.png');
context.draw(image);
context.flush();
image.close();
context.close();
```

The CommonJS entry point exports the same values:

```js
const { Context } = require('@nathansan/termage');
```

Contexts serialize calls, and `detect()` returns a Promise. Always close images
and contexts when their resources are no longer needed.

## TypeScript

`index.d.ts` describes the whole API: the 15 named exports, the `Config`,
`Origin`, `PlacementOptions`, `SurfaceOptions`, `Rect`, `Layer`,
`SurfaceStats`, `AnimationOptions`, `AnimationSource`, and frame types, and the
default export object.

When `skipLibCheck` is off, TypeScript consumers need TypeScript 5.2 or newer
and `@types/node`. The declarations reference `Buffer` and declare
`[Symbol.dispose]`, which requires the `ESNext.Disposable` library.

## Version

`version()` returns the release version for published builds. A build from an
unreleased source checkout reports `0.0.0-dev`.

## Animation

Finite GIF and WebP animations can be loaded and advanced with host-clock
timestamps. Timestamps accept safe integer `number` values or non-negative
`bigint` values when the clock exceeds JavaScript's exact integer range:

```js
const { Animation, Context } = require('@nathansan/termage');
const context = new Context({ protocolOverride: 1, write: (bytes) => process.stdout.write(bytes) });
const animation = Animation.load(context, 'animated.gif');
let due = animation.play(BigInt(Date.now()));
while (due !== 0) {
  due = animation.tick(due);
}
animation.close();
context.close();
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
