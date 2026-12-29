import termage, {
  Context,
  Animation,
  initTermage,
  type Image,
} from '@nathansan/termage';
const context = new Context({
  write: (bytes) => {
    const data: Uint8Array = bytes;
    void data;
  },
});
const image: Image = context.loadImage(new Uint8Array());
context.draw(image);
const animation = Animation.create(context);
animation.tick(animation.play(0));
const api = await initTermage();
api.Context === termage.Context;
context.close();
