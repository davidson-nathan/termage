import test from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import { readFileSync } from 'node:fs';
import { dirname, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  Context,
  TermageInvalidArgumentError,
  version,
} from '../lib/index.mjs';
const require = createRequire(import.meta.url);
const cjs = require('../lib/index.js');
const fixtureRoot = resolve(
  dirname(fileURLToPath(import.meta.url)),
  '../../../tests/fixtures/png',
);

test('loads the package through CommonJS and ESM', () => {
  assert.equal(typeof Context, 'function');
  assert.equal(typeof cjs.Context, 'function');
  assert.equal(typeof version(), 'string');
  assert.equal(cjs.version(), version());
});

test('keeps close idempotent', () => {
  const context = new Context();
  context.close();
  context.close();
  assert.throws(() => context.loadImage(Buffer.alloc(0)), /closed/);
});

test('allows Context.close to be retried after closing its Surface', () => {
  const context = new Context({ protocolOverride: 1, write: () => {} });
  const surface = context.createSurface({ cols: 1, rows: 1 });
  assert.throws(() => context.close(), /open surfaces/);
  assert.equal(context.closed, false);
  surface.close();
  context.close();
  assert.equal(context.closed, true);
});

test('accepts every termage_config option and captures emitted bytes', () => {
  const chunks = [];
  const context = new Context({
    write: (chunk) => chunks.push(Buffer.from(chunk)),
    writeFd: -1,
    probeTimeoutMs: 75,
    protocolOverride: 1,
    colorDepthHint: 24,
    backgroundRgba: 0x12345678,
    sixelDither: 1,
    cellResolution: 0,
    cellDither: 0,
    blockfitGrid: 4,
    blockfitGlyphs: 2,
  });
  const image = context.loadImage(
    readFileSync(resolve(fixtureRoot, 'rgba_gradient.png')),
  );
  context.draw(image);
  context.flush();
  assert.ok(chunks.length > 0);
  assert.ok(chunks.every(Buffer.isBuffer));
  assert.ok(Buffer.concat(chunks).length > 0);
  image.close();
  context.close();
});

test('treats omitted, undefined, and null draw placement as absent', () => {
  const chunks = [];
  const context = new Context({
    write: (chunk) => chunks.push(Buffer.from(chunk)),
    writeFd: -1,
    protocolOverride: 1,
  });
  const image = context.loadImage(
    readFileSync(resolve(fixtureRoot, 'rgba_gradient.png')),
  );
  context.draw(image);
  context.draw(image, undefined);
  context.draw(image, null);
  context.flush();
  assert.ok(chunks.length > 0);
  assert.ok(chunks.every(Buffer.isBuffer));
  image.close();
  context.close();
});

test('rejects blockfit glyph values outside the native enum range', () => {
  for (const blockfitGlyphs of [-1, 4])
    assert.throws(
      () => new Context({ blockfitGlyphs }),
      /blockfitGlyphs is out of range/,
    );
});

test('rejects cell resolution values outside the native enum range', () => {
  for (const cellResolution of [-1, 5])
    assert.throws(
      () => new Context({ cellResolution }),
      /cellResolution is out of range/,
    );
});

test('rejects cell dither values outside the native enum range', () => {
  for (const cellDither of [-1, 3])
    assert.throws(
      () => new Context({ cellDither }),
      /cellDither is out of range/,
    );
});

test('rejects non-finite, fractional, and out-of-range numeric context enum options', () => {
  const invalidValues = [
    0.5,
    Number.NaN,
    Number.POSITIVE_INFINITY,
    Number.NEGATIVE_INFINITY,
    2 ** 31,
    -(2 ** 31) - 1,
  ];
  for (const name of ['cellResolution', 'cellDither', 'blockfitGlyphs'])
    for (const value of invalidValues)
      assert.throws(
        () => new Context({ [name]: value }),
        /configuration fields must be integers/,
      );
});

test('accepts the enum boundary values for context options', () => {
  for (const options of [
    { cellResolution: 4, cellDither: 2, blockfitGlyphs: 3 },
    { cellResolution: 0, cellDither: 0, blockfitGlyphs: 0 },
  ]) {
    const context = new Context(options);
    context.close();
  }
});

test('contains exceptions thrown by the write callback', () => {
  const context = new Context({
    protocolOverride: 1,
    write: () => {
      throw new Error('callback failure');
    },
  });
  const image = context.loadImage(
    readFileSync(resolve(fixtureRoot, 'rgba_gradient.png')),
  );
  context.draw(image);
  assert.throws(() => context.flush(), {
    code: 'ERR_TERMAGE',
    message: /io error/i,
  });
  image.close();
  context.close();
});

test('finalizes unreachable contexts after forced garbage collection', async () => {
  const createUnreachableContext = () => new Context();
  for (let i = 0; i < 32; i++) createUnreachableContext();
  globalThis.gc();
  await new Promise((resolve) => setImmediate(resolve));
});

test(
  'changes protocol selection',
  { skip: process.platform === 'win32' },
  async () => {
    const saved = {
      KITTY_WINDOW_ID: process.env.KITTY_WINDOW_ID,
      TERMAGE_PROTOCOL: process.env.TERMAGE_PROTOCOL,
      STY: process.env.STY,
    };
    process.env.KITTY_WINDOW_ID = '1';
    process.env.TERMAGE_PROTOCOL = 'auto';
    delete process.env.STY;
    const context = new Context({ writeFd: -1, protocolOverride: 1 });
    try {
      await context.detect(-1);
      assert.equal(context.getProtocol(), 1);
      assert.throws(
        () => context.setProtocolPreferred(0),
        TermageInvalidArgumentError,
      );
      context.setProtocolAuto();
      await context.detect(-1);
      assert.equal(context.getProtocol(), 4);
      context.setProtocolPreferred(2);
      await context.detect(-1);
      assert.equal(context.getProtocol(), 4);
    } finally {
      context.close();
      for (const [key, value] of Object.entries(saved)) {
        if (value === undefined) delete process.env[key];
        else process.env[key] = value;
      }
    }
  },
);
