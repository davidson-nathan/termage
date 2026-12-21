const { Animation, Context } = require('../../bindings/nodejs/lib');

const file = process.argv[2];
const cols = Number(process.argv[3]) || 20;

async function main() {
  const context = new Context({ writeFd: 1 });
  try {
    await context.detect(0);
    const image = context.loadImage(file);
    try {
      context.draw(image, { cols });
      context.flush();
    } finally {
      image.close();
    }
    if (/\.(gif|webp)$/i.test(file)) {
      const animation = Animation.load(context, file, /\.webp$/i.test(file) ? 'webp' : 'gif');
      try {
        let due = animation.play(BigInt(Date.now()));
        while (due !== 0) {
          due = animation.tick(due);
        }
      } finally {
        animation.close();
      }
    }
  } finally {
    context.close();
  }
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
