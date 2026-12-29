import test from 'node:test';
import assert from 'node:assert/strict';
import { Animation, Context, Placement, TermageError } from '../lib/index.mjs';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, resolve } from 'node:path';

test('placement preserves natural-size defaults', () => {
  const placement = new Placement();
  assert.deepEqual(
    {
      cols: placement.cols,
      rows: placement.rows,
      preserveAspect: placement.preserveAspect,
    },
    { cols: 0, rows: 0, preserveAspect: true },
  );
});

const streamingProtocol = process.platform === 'win32' ? 1 : 4;
const root = resolve(dirname(fileURLToPath(import.meta.url)), '../../..');
for (const [kind, file] of [
  ['gif', 'gif/animated.gif'],
  ['webp', 'webp/animated.webp'],
]) {
  test(`loads and copies ${kind} animation frames`, () => {
    const context = new Context({
      protocolOverride: streamingProtocol,
      write: () => {},
    });
    const animation = Animation.load(
      context,
      readFileSync(resolve(root, 'tests/fixtures', file)),
      kind,
    );
    assert.ok(animation.frameCount > 1);
    assert.ok(animation.width > 0 && animation.height > 0);
    assert.ok(animation.frameDelay(0) >= 0);
    const frame = animation.framePixels(0);
    assert.equal(frame.pixels.length, frame.stride * frame.height);
    const original = Buffer.from(frame.pixels);
    frame.pixels.fill(0);
    assert.deepEqual(animation.framePixels(0).pixels, original);
    const due = animation.play(0n);
    assert.ok(typeof due === 'number' || typeof due === 'bigint');
    animation.tick(due);
    animation.close();
    animation.close();
    context.close();
  });
}

test('validates uint64 timestamps and keeps copied streaming pixels', () => {
  const context = new Context({
    protocolOverride: streamingProtocol,
    write: () => {},
  });
  const animation = Animation.create(context);
  const source = Buffer.alloc(16, 0x7f);
  animation.setOptions({ queueDepth: 2, dropPolicy: 0 });
  animation.pushFrameCopy(source, 2, 2, 8, 9007199254740992n, 10n);
  source.fill(0);
  assert.throws(
    () => animation.tick(Number.MAX_SAFE_INTEGER + 1),
    TermageError,
  );
  assert.throws(() => animation.tick(-1), TermageError);
  animation.endStream();
  animation.close();
  context.close();
});

test('setOptions accepts omitted optional fields and rejects invalid maxLatenessNs', () => {
  const context = new Context({
    protocolOverride: streamingProtocol,
    write: () => {},
  });
  const animation = Animation.create(context);
  animation.setOptions({ queueDepth: 2 });
  animation.setOptions({ maxLatenessNs: 5n });
  for (const maxLatenessNs of [-1, 1.5, 'late'])
    assert.throws(
      () => animation.setOptions({ maxLatenessNs }),
      /maxLatenessNs must be uint64/,
    );
  animation.close();
  context.close();
});

test('animation entry points reject operations while context detection is active', async () => {
  const context = new Context({ writeFd: 1 });
  const animation = Animation.create(context);
  const pending = context.detect(1);
  assert.throws(() => animation.frameCount, /busy/i);
  assert.throws(() => animation.frameDelay(0), /busy/i);
  assert.throws(() => animation.framePixels(0), /busy/i);
  assert.throws(() => animation.play(0), /busy/i);
  assert.throws(() => animation.tick(0), /busy/i);
  assert.throws(() => animation.stop(), /busy/i);
  assert.throws(() => animation.setLoop(1), /busy/i);
  assert.throws(
    () => animation.feedFrame(Buffer.alloc(16), 2, 2, 8, 1),
    /busy/i,
  );
  assert.throws(
    () => animation.pushFrameRef(Buffer.alloc(16), 2, 2, 8),
    /busy/i,
  );
  assert.throws(() => animation.setOptions({ queueDepth: 2 }), /busy/i);
  assert.throws(
    () => animation.pushFrameCopy(Buffer.alloc(16), 2, 2, 8),
    /busy/i,
  );
  assert.throws(() => animation.setSource({ nextFrame: () => null }), /busy/i);
  assert.throws(() => animation.endStream(), /busy/i);
  await pending;
  animation.close();
  context.close();
});

test('retains borrowed buffers and closes frame sources', () => {
  const context = new Context({
    protocolOverride: streamingProtocol,
    write: () => {},
  });
  const animation = Animation.create(context);
  const source = Buffer.alloc(16, 0x35);
  animation.pushFrameRef(source, 2, 2, 8, 1n, 2n);
  source.fill(0);
  animation.endStream();
  let closed = false;
  let reads = 0;
  const generated = Animation.create(context);
  generated.setSource({
    nextFrame: () => {
      reads++;
      return reads === 1
        ? {
            pixels: Buffer.alloc(16, 0x55),
            width: 2,
            height: 2,
            stride: 8,
            ptsNs: undefined,
            durationNs: undefined,
          }
        : null;
    },
    close: () => {
      closed = true;
    },
  });
  generated.play(0);
  assert.ok(reads >= 1);
  assert.equal(closed, true);
  animation.close();
  generated.close();
  context.close();
});

test('explicit animation close invokes a frame source close callback once', () => {
  const context = new Context({
    protocolOverride: streamingProtocol,
    write: () => {},
  });
  const animation = Animation.create(context);
  let closes = 0;
  animation.setSource({
    nextFrame: () => null,
    close: () => {
      closes++;
    },
  });
  animation.close();
  animation.close();
  assert.equal(closes, 1);
  context.close();
});

test('frame sources accept omitted PTS on consecutive frames', () => {
  const context = new Context({
    protocolOverride: streamingProtocol,
    write: () => {},
  });
  const animation = Animation.create(context);
  let reads = 0;
  animation.setSource({
    nextFrame: () =>
      reads++ < 2
        ? { pixels: Buffer.alloc(16), width: 2, height: 2, stride: 8 }
        : null,
  });
  animation.play(0);
  assert.ok(reads >= 2);
  animation.close();
  context.close();
});
