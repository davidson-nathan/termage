'use strict';
const { spawnSync } = require('node:child_process');
if (process.env.TERMAGE_SKIP_NATIVE === '1') {
  console.log('Termage native addon skipped. Use @nathansan/termage/wasm.');
} else {
  const nodeGyp =
    process.env.TERMAGE_NODE_GYP || process.env.npm_config_node_gyp;
  const result = nodeGyp
    ? spawnSync(process.execPath, [nodeGyp, 'rebuild'], { stdio: 'inherit' })
    : spawnSync(
        process.platform === 'win32' ? 'node-gyp.cmd' : 'node-gyp',
        ['rebuild'],
        {
          stdio: 'inherit',
          shell: process.platform === 'win32',
        },
      );
  if (result.error || result.status !== 0) {
    console.warn(
      'Termage native addon could not be built. The WebAssembly backend remains available at @nathansan/termage/wasm.',
    );
  }
}
