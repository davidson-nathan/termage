import {
  initTermage,
  type PlacementOptions,
  type Context,
} from '@nathansan/termage/wasm';
const api = await initTermage({ locateFile: (path) => `/assets/${path}` });
const context: Context = new api.Context({
  write: (bytes) => {
    const data: Uint8Array = bytes;
    void data;
  },
});
const placement: PlacementOptions = { cols: 4, preserveAspect: true };
const image = context.loadImage(new Uint8Array());
context.draw(image, placement);
const animation = api.Animation.create(context);
const due: bigint = animation.play(0n);
animation.tick(due);
context.close();
