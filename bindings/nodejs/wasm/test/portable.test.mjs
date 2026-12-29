import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { initTermage, TermageError } from '@nathansan/termage/wasm';

const fixture = (name) =>
  readFile(new URL(`../../../../tests/fixtures/${name}`, import.meta.url));
const t = await initTermage();

test('decodes supported formats and renders through a portable byte sink', async () => {
  for (const file of [
    'png/rgba_gradient.png',
    'jpeg/one_by_one.jpg',
    'gif/basic.gif',
    'webp/animated.webp',
  ]) {
    const chunks = [];
    const context = new t.Context({ write: (data) => chunks.push(data) });
    const image = context.loadImage(await fixture(file));
    assert.ok(image.width > 0 && image.height > 0, file);
    context.draw(image, { cols: 2, rows: 2 });
    context.flush();
    assert.ok(chunks.length && chunks.some((b) => b.includes(27)), file);
    context.close();
    assert.equal(image.closed, true);
    assert.throws(() => context.flush(), TermageError);
  }
});

test('decodes animated GIF and WebP and copies frame pixels', async () => {
  for (const [kind, file] of [
    ['gif', 'gif/animated.gif'],
    ['webp', 'webp/animated.webp'],
  ]) {
    const context = new t.Context({ write: () => {} });
    const animation = t.Animation.load(context, await fixture(file), kind);
    assert.ok(animation.frameCount > 1);
    const frame = animation.framePixels(0);
    const original = frame.pixels.slice();
    frame.pixels.fill(0);
    assert.deepEqual(animation.framePixels(0).pixels, original);
    const due = animation.play(0);
    assert.equal(typeof due, 'bigint');
    animation.tick(due);
    context.close();
    assert.equal(animation.closed, true);
  }
});

test('copies streaming frames and validates arguments and ownership', () => {
  const a = new t.Context({ write: () => {} });
  const b = new t.Context({ write: () => {} });
  const pixels = new Uint8Array(16).fill(255);
  const image = a.createImageRGBA(pixels, 2, 2);
  assert.throws(() => b.draw(image), t.TermageInvalidArgumentError);
  assert.throws(
    () => a.createImageRGBA(new Uint8Array(1), 2, 2),
    t.TermageInvalidArgumentError,
  );
  const anim = t.Animation.create(a);
  anim.pushFrameCopy(pixels, 2, 2, 8, 0n, 100000000n);
  pixels.fill(0);
  anim.endStream();
  assert.throws(() => anim.tick(-1), t.TermageInvalidArgumentError);
  a.close();
  b.close();
});

test('propagates writer errors and rejects reentrant access', () => {
  const failure = new Error('sink failed');
  let context;
  context = new t.Context({
    write: () => {
      assert.throws(() => context.close(), /busy/);
      throw failure;
    },
  });
  const image = context.createImageRGBA(new Uint8Array([255, 0, 0, 255]), 1, 1);
  context.draw(image);
  assert.throws(
    () => context.flush(),
    (error) => error === failure,
  );
  context.close();
});

test('rejects corrupt input and provides version and explicit protocol', async () => {
  const context = new t.Context({ write: () => {}, protocolOverride: 1 });
  assert.equal(await context.detect(), 1);
  assert.equal(typeof t.version(), 'string');
  assert.throws(
    () => context.loadImage(new Uint8Array([1, 2, 3])),
    TermageError,
  );
  context.close();
});

test('initializes from supplied WebAssembly bytes', async () => {
  const wasmBinary = await readFile(
    new URL('../generated/node/termage.wasm', import.meta.url),
  );
  const instance = await initTermage({
    wasmBinary,
    locateFile: () => '/missing/termage.wasm',
  });
  assert.equal(instance.version(), t.version());
  await assert.rejects(initTermage({ wasmBinary: new Uint8Array([0]) }));
});
