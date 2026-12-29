import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { Context } from '../lib/index.mjs';

const root = path.resolve(
  path.dirname(fileURLToPath(import.meta.url)),
  '../../../',
);
const fixtures = path.join(root, 'tests/fixtures/png');
const sizes = {
  rgba_gradient: [4, 4],
  rgb_gradient: [8, 6],
  gray: [3, 2],
  palette1: [4, 4],
  palette4_trns: [4, 2],
  gray16: [2, 2],
  adam7_rgba: [5, 5],
};

test('loads image fixtures from Uint8Array, Buffer, and path', () => {
  const context = new Context({ write: () => {} });
  for (const [name, dimensions] of Object.entries(sizes)) {
    const file = path.join(fixtures, `${name}.png`);
    const data = fs.readFileSync(file);
    for (const image of [
      context.loadImage(data),
      context.loadImage(new Uint8Array(data)),
      context.loadImage(file),
    ]) {
      assert.deepEqual([image.width, image.height], dimensions);
      image.close();
    }
  }
  context.close();
});

test('detect runs asynchronously and rejects same-context calls while busy', async () => {
  const context = new Context({ writeFd: 1 });
  const image = context.loadImage(path.join(fixtures, 'rgba_gradient.png'));
  const surface = context.createSurface({ cols: 4, rows: 4 });
  const pending = context.detect(1);
  assert.throws(() => context.draw(image), /busy/i);
  assert.throws(() => surface.present(Buffer.alloc(64), 4, 4, 16, 2), /busy/i);
  assert.throws(() => surface.draw(image), /busy/i);
  assert.throws(() => surface.configure({ cols: 4, rows: 4 }), /busy/i);
  assert.throws(() => surface.setOcclusions([]), /busy/i);
  assert.throws(() => surface.setLayer({ plane: 0 }), /busy/i);
  assert.throws(() => surface.getStats(), /busy/i);
  assert.throws(() => surface.clear(), /busy/i);
  assert.equal(await pending, 0);
  surface.close();
  image.close();
  context.close();
});

test('async detection rejects JavaScript writers before dispatching worker work', async () => {
  const context = new Context({ write: () => {} });
  await assert.rejects(context.detect(0), /JavaScript write callback/);
  context.close();
});

test('probe methods, origin, draw, and surface operations are available', () => {
  const probe = new Context({ write: () => {} });
  probe.probeBegin();
  const kittyReply = fs.readFileSync(
    path.join(root, 'tests/fuzz/corpora/resp/kitty_ok_st.bin'),
  );
  probe.probeFeed(kittyReply);
  assert.equal(probe.probeEnd(), process.platform === 'win32' ? 5 : 4);
  const passthrough = Buffer.alloc(256);
  assert.equal(typeof probe.probeReadPassthrough(passthrough), 'number');
  probe.close();
  const context = new Context({ write: () => {}, protocolOverride: 1 });
  context.setOrigin({ col: 1, row: 2, preserveCursor: true });
  const image = context.loadImage(path.join(fixtures, 'rgba_gradient.png'));
  context.draw(image, { cols: 4, rows: 2, preserveAspect: true });
  const surface = context.createSurface({
    col: 0,
    row: 0,
    cols: 8,
    rows: 4,
    preserveAspect: true,
  });
  assert.throws(() => surface.present(Buffer.alloc(1), 4, 4, 16, 2), /shorter/);
  assert.throws(
    () => surface.present(Buffer.alloc(64), 4, 4, 15, 2),
    /shorter/,
  );
  assert.throws(
    () => surface.present(Buffer.alloc(64), 4, 4, 16, 4),
    /format/i,
  );
  surface.present(Buffer.alloc(4 * 4 * 4, 255), 4, 4, 16, 2);
  surface.draw(image);
  surface.configure({ col: 1, row: 1, cols: 6, rows: 3 });
  surface.setOcclusions([{ col: 2, row: 2, cols: 1, rows: 1 }]);
  surface.setLayer({ plane: 0, order: 1 });
  surface.clear();
  assert.equal(typeof surface.getStats().frames, 'number');
  surface.close();
  surface.close();
  image.close();
  context.close();
});

test('surface defaults its origin and rejects mismatched native handle types', () => {
  const context = new Context({ protocolOverride: 1, write: () => {} });
  const surface = context.createSurface({ cols: 2, rows: 2 });
  const image = context.loadImage(path.join(fixtures, 'rgba_gradient.png'));
  assert.throws(() => context.draw(surface), /invalid Image/);
  assert.throws(
    () => surface.draw(context._handle),
    /invalid Surface or Image/,
  );
  assert.throws(
    () => surface.configure({ col: 'invalid' }),
    /invalid placement/,
  );
  surface.draw(image);
  surface.close();
  image.close();
  context.close();
});
