'use strict';
let native;
try {
  native = require('../build/Release/termage.node');
} catch (cause) {
  throw new Error(
    'Termage native addon is unavailable. Use @nathansan/termage/wasm with await initTermage() for the portable backend.',
    { cause },
  );
}

class TermageError extends Error {
  constructor(message, code = 'ERR_TERMAGE') {
    super(message);
    this.name = new.target.name;
    this.code = code;
  }
}
class TermageInvalidArgumentError extends TermageError {}
class TermageOutOfMemoryError extends TermageError {}
class TermageIoError extends TermageError {}
class TermageTimeoutError extends TermageError {}
class TermageUnsupportedError extends TermageError {}
class TermageDecodeError extends TermageError {}
class TermageEncodeError extends TermageError {}
class TermageProtocolError extends TermageError {}
const SurfacePolicyFlag = Object.freeze({
  HOST_MANAGED: 1,
  RASTER_CLIP: 2,
  EXPERIMENTAL_ITERM2: 4,
});
const LayerCapability = Object.freeze({
  BEHIND_TEXT: 1,
  BEHIND_BACKGROUND: 2,
  IMAGE_STACKING: 4,
  CELL_OCCLUSION: 8,
  RASTER_OCCLUSION: 16,
});
const errors = [
  TermageInvalidArgumentError,
  TermageOutOfMemoryError,
  TermageIoError,
  TermageTimeoutError,
  TermageUnsupportedError,
  TermageDecodeError,
  TermageEncodeError,
  TermageProtocolError,
];
function checked(value) {
  try {
    return value;
  } catch (e) {
    const text = String(e.message)
      .toUpperCase()
      .replace(/[\s-]+/g, '_');
    const C = errors.find((T) =>
      text.includes(
        T.name
          .replace('Termage', '')
          .replace('Error', '')
          .replace(/([a-z])([A-Z])/g, '$1_$2')
          .toUpperCase(),
      ),
    );
    throw new (C || TermageError)(e.message, e.code);
  }
}
function checkedCall(fn, ...args) {
  try {
    return fn(...args);
  } catch (e) {
    const text = String(e.message)
      .toUpperCase()
      .replace(/[\s-]+/g, '_');
    const aliases = {
      IO_ERROR: 'IO',
      WOULD_BLOCK: 'IO',
      INVALID_ARGUMENT: 'INVALID_ARGUMENT',
    };
    const C = errors.find((T) =>
      text.includes(
        aliases[text] ||
          T.name
            .replace('Termage', '')
            .replace('Error', '')
            .replace(/([a-z])([A-Z])/g, '$1_$2')
            .toUpperCase(),
      ),
    );
    throw new (C || TermageError)(e.message, e.code);
  }
}
class Placement {
  constructor(options = {}) {
    Object.assign(this, { cols: 0, rows: 0, preserveAspect: true, ...options });
  }
}
class Context {
  constructor(config = {}) {
    this._handle = checked(native.createContext(config));
    this.closed = false;
  }
  _open() {
    if (this.closed) throw new TermageError('Context is closed');
  }
  loadImage(input) {
    this._open();
    const data =
      Buffer.isBuffer(input) || input instanceof Uint8Array
        ? input
        : require('node:fs').readFileSync(input);
    const wrapped = checked(native.loadImage(this._handle, Buffer.from(data)));
    return new Image(wrapped);
  }
  async detect(fd = 0) {
    this._open();
    return native.detect(this._handle, fd);
  }
  draw(image, placement) {
    this._open();
    checked(
      placement == null
        ? native.draw(this._handle, image._handle)
        : native.draw(this._handle, image._handle, placement),
    );
  }
  getProtocol() {
    this._open();
    return checkedCall(native.getProtocol, this._handle);
  }
  getLayerCapabilities() {
    this._open();
    return checkedCall(native.getLayerCapabilities, this._handle);
  }
  setProtocolAuto() {
    this._open();
    checkedCall(native.setProtocolAuto, this._handle);
  }
  setProtocolPreferred(protocol) {
    this._open();
    checkedCall(native.setProtocolPreferred, this._handle, protocol);
  }
  setOrigin(origin) {
    this._open();
    checked(native.setOrigin(this._handle, origin));
  }
  probeBegin() {
    this._open();
    checked(native.probeBegin(this._handle));
  }
  probeFeed(data) {
    this._open();
    checked(native.probeFeed(this._handle, Buffer.from(data)));
  }
  probeEnd() {
    this._open();
    return checked(native.probeEnd(this._handle));
  }
  probeReadPassthrough(buffer) {
    this._open();
    return checked(native.probeReadPassthrough(this._handle, buffer));
  }
  createSurface(options) {
    this._open();
    return new Surface(native.surfaceCreate(this._handle, options));
  }
  flush() {
    this._open();
    checked(native.flush(this._handle));
  }
  clear() {
    this._open();
    checked(native.clear(this._handle));
  }
  close() {
    if (!this.closed) {
      native.close(this._handle);
      this.closed = true;
    }
  }
  [Symbol.dispose]() {
    this.close();
  }
}
class Image {
  constructor(handle) {
    this._handle = handle;
    this.width = handle.width;
    this.height = handle.height;
    this.closed = false;
  }
  close() {
    if (!this.closed) {
      this.closed = true;
      native.destroyImage(this._handle);
    }
  }
  [Symbol.dispose]() {
    this.close();
  }
}
class Surface {
  constructor(handle) {
    this._handle = handle;
    this.closed = false;
  }
  _open() {
    if (this.closed) throw new TermageError('Surface is closed');
  }
  present(pixels, width, height, stride, format = 2) {
    this._open();
    checked(
      native.surfacePresent(
        this._handle,
        Buffer.from(pixels),
        width,
        height,
        stride,
        format,
      ),
    );
  }
  presentAtGeneration(pixels, width, height, stride, generation, format = 2) {
    this._open();
    checkedCall(
      native.surfacePresent,
      this._handle,
      Buffer.from(pixels),
      width,
      height,
      stride,
      format,
      generation,
    );
  }
  getInfo() {
    this._open();
    return checkedCall(native.surfaceInfo, this._handle);
  }
  ackDamage() {
    this._open();
    checkedCall(native.surfaceAckDamage, this._handle);
  }
  setCellSize(width, height) {
    this._open();
    checkedCall(native.surfaceCellSize, this._handle, width, height);
  }
  draw(image) {
    this._open();
    checked(native.surfaceDraw(this._handle, image._handle));
  }
  configure(options) {
    this._open();
    checked(native.surfaceConfigure(this._handle, options));
  }
  setOcclusions(rects = []) {
    this._open();
    checked(native.surfaceOcclusions(this._handle, rects));
  }
  setLayer(layer) {
    this._open();
    checked(native.surfaceLayer(this._handle, layer));
  }
  clear() {
    this._open();
    checked(native.surfaceClear(this._handle));
  }
  getStats() {
    this._open();
    return checked(native.surfaceStats(this._handle));
  }
  close() {
    if (!this.closed) {
      this.closed = true;
      native.surfaceDestroy(this._handle);
    }
  }
  [Symbol.dispose]() {
    this.close();
  }
}
class Animation {
  constructor(handle, context) {
    this._handle = handle;
    this._context = context;
    this.closed = false;
    const size = checked(native.animationSize(handle));
    this.width = size.width;
    this.height = size.height;
  }
  static create(context) {
    context._open();
    return new Animation(
      checkedCall(native.animationCreate, context._handle),
      context,
    );
  }
  static load(context, input, kind = 'gif') {
    context._open();
    const data =
      Buffer.isBuffer(input) || input instanceof Uint8Array
        ? input
        : require('node:fs').readFileSync(input);
    const loader =
      kind === 'gif'
        ? native.animationLoadGif
        : kind === 'webp'
          ? native.animationLoadWebp
          : null;
    if (!loader)
      throw new TermageInvalidArgumentError(
        'animation kind must be gif or webp',
      );
    return new Animation(
      checkedCall(loader, context._handle, Buffer.from(data)),
      context,
    );
  }
  _open() {
    if (this.closed) throw new TermageError('Animation is closed');
    this._context._open();
  }
  get frameCount() {
    this._open();
    return checkedCall(native.animationFrameCount, this._handle);
  }
  frameDelay(index) {
    this._open();
    return checkedCall(native.animationFrameDelay, this._handle, index);
  }
  framePixels(index) {
    this._open();
    const frame = checkedCall(native.animationFramePixels, this._handle, index);
    return { ...frame, pixels: Buffer.from(frame.pixels) };
  }
  play(nowMs, placement) {
    this._open();
    return checkedCall(native.animationPlay, this._handle, nowMs, placement);
  }
  tick(nowMs) {
    this._open();
    return checkedCall(native.animationTick, this._handle, nowMs);
  }
  stop() {
    this._open();
    checkedCall(native.animationStop, this._handle);
  }
  setLoop(count) {
    this._open();
    checkedCall(native.animationSetLoop, this._handle, count);
  }
  feedFrame(pixels, width, height, stride, delayMs) {
    this._open();
    checkedCall(
      native.animationFeedFrame,
      this._handle,
      Buffer.from(pixels),
      width,
      height,
      stride,
      delayMs,
    );
  }
  pushFrameCopy(
    pixels,
    width,
    height,
    stride = width * 4,
    ptsNs = 0,
    durationNs = 0,
  ) {
    this._open();
    const owned = Buffer.from(pixels);
    if (owned.length < stride * height)
      throw new TermageInvalidArgumentError(
        'pixel buffer is shorter than stride * height',
      );
    checkedCall(
      native.animationPushFrameCopy,
      this._handle,
      owned,
      width,
      height,
      stride,
      ptsNs,
      durationNs,
    );
  }
  pushFrameRef(
    pixels,
    width,
    height,
    stride = width * 4,
    ptsNs = 0,
    durationNs = 0,
  ) {
    this._open();
    if (!Buffer.isBuffer(pixels) && !(pixels instanceof Uint8Array))
      throw new TermageInvalidArgumentError(
        'pixels must be a Buffer or Uint8Array',
      );
    if (pixels.length < stride * height)
      throw new TermageInvalidArgumentError(
        'pixel buffer is shorter than stride * height',
      );
    checkedCall(
      native.animationPushFrameRef,
      this._handle,
      pixels,
      width,
      height,
      stride,
      ptsNs,
      durationNs,
    );
  }
  setSource(source) {
    this._open();
    checkedCall(native.animationSetSource, this._handle, source);
  }
  setOptions(options = {}) {
    this._open();
    checkedCall(native.animationSetOptions, this._handle, options);
  }
  endStream() {
    this._open();
    checkedCall(native.animationEndStream, this._handle);
  }
  close() {
    if (!this.closed) {
      this.closed = true;
      native.animationDestroy(this._handle);
    }
  }
  [Symbol.dispose]() {
    this.close();
  }
}
async function initTermage() {
  return module.exports;
}
module.exports = {
  Context,
  Image,
  Placement,
  TermageError,
  TermageInvalidArgumentError,
  TermageOutOfMemoryError,
  TermageIoError,
  TermageTimeoutError,
  TermageUnsupportedError,
  TermageDecodeError,
  TermageEncodeError,
  TermageProtocolError,
  Surface,
  SurfacePolicyFlag,
  LayerCapability,
  Animation,
  version: native.version,
  initTermage,
};
