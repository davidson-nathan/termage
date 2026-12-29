'use strict';
const { spawnSync } = require('node:child_process');
if (process.platform === 'win32' || process.env.TERMAGE_SKIP_NATIVE === '1') {
  console.log('Termage native addon skipped. Use @nathansan/termage/wasm.');
} else {
  const result = spawnSync('node-gyp', ['rebuild'], { stdio: 'inherit' });
  if (result.error || result.status !== 0) {
    console.warn(
      'Termage native addon could not be built. The WebAssembly backend remains available at @nathansan/termage/wasm.',
    );
  }
}
