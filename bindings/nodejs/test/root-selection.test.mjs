import test from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import termage, { Context, initTermage } from '@nathansan/termage';

const require = createRequire(import.meta.url);
test('package root selects the native backend in Node', async () => {
  const cjs = require('@nathansan/termage');
  assert.equal(Context, cjs.Context);
  assert.equal(termage, cjs);
  assert.equal(await initTermage(), cjs);
});
