import assert from 'node:assert/strict';
import test from 'node:test';
import { Context, Animation } from '../lib/index.mjs';

test('binding contract', () => {
  const context = new Context({ protocolOverride: 1, write: () => {} });
  let animation;
  try {
    const passthrough = Buffer.alloc(0);
    assert.equal(context.probeReadPassthrough(passthrough), 0);
    animation = Animation.create(context);
    const frame0 = Buffer.from([
      255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255,
    ]);
    const frame1 = Buffer.from([
      0, 255, 255, 255, 255, 0, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255,
    ]);
    animation.feedFrame(frame0, 2, 2, 8, 40);
    animation.feedFrame(frame1, 2, 2, 8, 0);
    animation.setLoop(2);
    assert.equal(animation.frameCount, 2);
    const firstFrame = animation.framePixels(0);
    assert.deepEqual(
      { width: firstFrame.width, height: firstFrame.height },
      { width: 2, height: 2 },
    );
    assert.equal(animation.frameDelay(0), 40);
    assert.equal(animation.frameDelay(1), 100);
    assert.deepEqual(animation.framePixels(1).pixels, frame1);
    animation.stop();
    context.setProtocolPreferred(2);
    context.setProtocolAuto();
    assert.equal(context.getProtocol(), 0);
  } finally {
    animation?.close();
    context.close();
  }
});
