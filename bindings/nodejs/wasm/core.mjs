import { buildVersion } from './version.mjs';

class TermageError extends Error {
  constructor(message, code = 1) {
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
class TermageWouldBlockError extends TermageError {}
const errors = [
  null,
  TermageInvalidArgumentError,
  TermageOutOfMemoryError,
  TermageIoError,
  TermageTimeoutError,
  TermageUnsupportedError,
  TermageDecodeError,
  TermageEncodeError,
  TermageProtocolError,
  TermageWouldBlockError,
];
function integer(value, name, min = 0, max = 0x7fffffff) {
  if (!Number.isSafeInteger(value) || value < min || value > max)
    throw new TermageInvalidArgumentError(`Invalid ${name}`);
  return value;
}
function timestamp(value) {
  if (typeof value === 'number')
    integer(value, 'timestamp', 0, Number.MAX_SAFE_INTEGER);
  else if (
    typeof value !== 'bigint' ||
    value < 0n ||
    value > 0xffffffffffffffffn
  )
    throw new TermageInvalidArgumentError('Invalid timestamp');
  return BigInt(value);
}
function bytes(input) {
  if (input instanceof Uint8Array) return input;
  if (input instanceof ArrayBuffer) return new Uint8Array(input);
  throw new TermageInvalidArgumentError('Expected Uint8Array or ArrayBuffer');
}

/** Initialize a portable instance. Pass wasmBinary or locateFile to customize loading. */
export async function createTermage(createTermageModule, options = {}) {
  const writers = new Map();
  let callbackError;
  let callbackFailed = false;
  const m = await createTermageModule({
    ...options,
    onTermageWrite(id, data) {
      try {
        const writer = writers.get(id);
        if (!writer) return -1;
        writer(data);
        return 0;
      } catch (error) {
        callbackError = error;
        callbackFailed = true;
        return -1;
      }
    },
  });
  function check(status) {
    if (status !== 0) {
      if (callbackFailed) {
        const error = callbackError;
        callbackError = undefined;
        callbackFailed = false;
        throw error;
      }
      const Type = errors[status] || TermageError;
      throw new Type(m.UTF8ToString(m._termage_status_string(status)), status);
    }
  }
  function scratch(size, fn) {
    const p = m._malloc(size);
    if (!p)
      throw new TermageOutOfMemoryError('WebAssembly allocation failed', 2);
    try {
      return fn(p);
    } finally {
      m._free(p);
    }
  }
  function input(data, fn) {
    const view = bytes(data);
    return scratch(Math.max(view.length, 1), (p) => {
      m.HEAPU8.set(view, p);
      return fn(p, view.length);
    });
  }
  function words(count, fn) {
    return scratch(count * 4, (p) => {
      m.HEAP32.fill(0, p >> 2, (p >> 2) + count);
      return fn(p);
    });
  }
  function place(options, fn) {
    if (options == null) return fn(0);
    const o = options,
      pad = o.padding || {},
      layer = o.layer || {};
    const fields = [
      integer(o.cols ?? 0, 'cols'),
      integer(o.rows ?? 0, 'rows'),
      o.preserveAspect === false ? 0 : 1,
      integer(o.hAlign ?? 0, 'hAlign', -1, 1),
      integer(o.vAlign ?? 0, 'vAlign', -1, 1),
      integer(o.offsetXPx ?? 0, 'offsetXPx'),
      integer(o.offsetYPx ?? 0, 'offsetYPx'),
      integer(layer.plane ?? 0, 'layer plane', 0, 2),
      integer(layer.order ?? 0, 'layer order'),
      ...['top', 'right', 'bottom', 'left'].map((k) => integer(pad[k] ?? 0, k)),
    ];
    return words(13, (p) => {
      m.HEAP32.set(fields, p >> 2);
      return fn(p);
    });
  }
  function sizeOf(fn, handle) {
    return words(2, (p) => {
      check(fn(handle, p, p + 4));
      return { width: m.HEAPU32[p >> 2], height: m.HEAPU32[(p >> 2) + 1] };
    });
  }
  class Placement {
    constructor(options = {}) {
      Object.assign(this, { cols: 0, rows: 0, preserveAspect: true }, options);
    }
  }
  class Context {
    constructor(config = {}) {
      if (typeof config.write !== 'function')
        throw new TermageInvalidArgumentError('A write callback is required');
      this.protocol = integer(
        config.protocolOverride ?? 1,
        'protocolOverride',
        1,
        6,
      );
      this.closed = false;
      this._children = new Set();
      this._bridge = words(1, (p) => {
        check(
          m._tm_context_create(
            this.protocol,
            integer(config.colorDepthHint ?? 0, 'colorDepthHint'),
            p,
          ),
        );
        return m.HEAPU32[p >> 2];
      });
      this._handle = m._tm_context_value(this._bridge);
      writers.set(this._bridge, (data) => {
        this._writing = true;
        try {
          config.write(data);
        } finally {
          this._writing = false;
        }
      });
    }
    _open() {
      if (this.closed) throw new TermageError('Context is closed');
      if (this._writing) throw new TermageError('Context is busy writing');
    }
    loadImage(data) {
      this._open();
      const h = input(data, (p, n) =>
        words(1, (out) => {
          check(m._termage_image_load(this._handle, p, n, out));
          return m.HEAPU32[out >> 2];
        }),
      );
      return new Image(this, h);
    }
    createImageRGBA(data, width, height, stride = width * 4) {
      this._open();
      integer(width, 'width', 1);
      integer(height, 'height', 1);
      integer(stride, 'stride', width * 4);
      if (bytes(data).length < stride * height)
        throw new TermageInvalidArgumentError('Pixel buffer is too short');
      const h = input(data, (p) =>
        words(1, (out) => {
          check(
            m._termage_image_create_rgba(
              this._handle,
              p,
              width,
              height,
              stride,
              out,
            ),
          );
          return m.HEAPU32[out >> 2];
        }),
      );
      return new Image(this, h);
    }
    async detect() {
      this._open();
      return this.protocol;
    }
    createSurface() {
      this._open();
      throw new TermageUnsupportedError(
        'Surfaces are unavailable in the portable backend',
        5,
      );
    }
    draw(image, placement) {
      this._open();
      if (!(image instanceof Image) || image._context !== this)
        throw new TermageInvalidArgumentError(
          'Image belongs to a different context',
        );
      image._open();
      place(placement, (p) =>
        check(m._tm_draw(this._handle, image._handle, p)),
      );
    }
    setOrigin(origin) {
      this._open();
      if (origin == null) {
        check(m._tm_origin(this._handle, 0));
        return;
      }
      words(4, (p) => {
        m.HEAP32.set(
          [
            integer(origin.col ?? 0, 'col'),
            integer(origin.row ?? 0, 'row'),
            +!!origin.preserveCursor,
            +!!origin.synchronizedOutput,
          ],
          p >> 2,
        );
        check(m._tm_origin(this._handle, p));
      });
    }
    flush() {
      this._open();
      check(m._termage_flush(this._handle));
    }
    clear() {
      this._open();
      check(m._termage_clear_screen(this._handle));
    }
    close() {
      if (this.closed) return;
      this._open();
      for (const child of [...this._children]) child.close();
      m._tm_context_destroy(this._bridge);
      writers.delete(this._bridge);
      this.closed = true;
      callbackError = undefined;
      callbackFailed = false;
    }
  }
  class Image {
    constructor(context, handle) {
      this._context = context;
      this._handle = handle;
      this.closed = false;
      Object.assign(this, sizeOf(m._termage_image_get_size, handle));
      context._children.add(this);
    }
    _open() {
      if (this.closed) throw new TermageError('Image is closed');
      this._context._open();
    }
    close() {
      if (!this.closed) {
        this._context._open();
        m._termage_image_destroy(this._handle);
        this.closed = true;
        this._context._children.delete(this);
      }
    }
  }
  class Surface {
    constructor() {
      throw new TermageUnsupportedError(
        'Surfaces are unavailable in the portable backend',
        5,
      );
    }
  }
  class Animation {
    constructor(context, handle) {
      this._context = context;
      this._handle = handle;
      this.closed = false;
      Object.assign(this, sizeOf(m._termage_animation_get_size, handle));
      context._children.add(this);
    }
    static create(context) {
      context._open();
      return words(1, (p) => {
        check(m._termage_animation_create(context._handle, p));
        return new Animation(context, m.HEAPU32[p >> 2]);
      });
    }
    static load(context, data, kind = 'gif') {
      context._open();
      const load =
        kind === 'gif'
          ? m._termage_animation_load_gif
          : kind === 'webp'
            ? m._termage_animation_load_webp
            : null;
      if (!load)
        throw new TermageInvalidArgumentError(
          'Animation kind must be gif or webp',
        );
      return input(data, (p, n) =>
        words(1, (out) => {
          check(load(context._handle, p, n, out));
          return new Animation(context, m.HEAPU32[out >> 2]);
        }),
      );
    }
    _open() {
      if (this.closed) throw new TermageError('Animation is closed');
      this._context._open();
    }
    get frameCount() {
      this._open();
      return words(1, (p) => {
        check(m._termage_animation_get_frame_count(this._handle, p));
        return m.HEAPU32[p >> 2];
      });
    }
    frameDelay(index) {
      this._open();
      return words(1, (p) => {
        check(
          m._termage_animation_get_frame_delay(
            this._handle,
            integer(index, 'index'),
            p,
          ),
        );
        return m.HEAPU32[p >> 2];
      });
    }
    framePixels(index) {
      this._open();
      return words(2, (p) => {
        check(
          m._termage_animation_get_frame_pixels(
            this._handle,
            integer(index, 'index'),
            p,
            p + 4,
          ),
        );
        const ptr = m.HEAPU32[p >> 2],
          stride = m.HEAPU32[(p >> 2) + 1];
        return {
          width: this.width,
          height: this.height,
          stride,
          pixels: m.HEAPU8.slice(ptr, ptr + stride * this.height),
        };
      });
    }
    play(now, placement) {
      this._open();
      return place(placement, (p) =>
        scratch(8, (due) => {
          check(m._tm_animation_play(this._handle, p, timestamp(now), due));
          return m.HEAPU64[due >> 3];
        }),
      );
    }
    tick(now) {
      this._open();
      return scratch(8, (p) => {
        check(m._termage_animation_tick(this._handle, timestamp(now), p));
        return m.HEAPU64[p >> 3];
      });
    }
    stop() {
      this._open();
      check(m._termage_animation_stop(this._handle));
    }
    setLoop(count) {
      this._open();
      check(
        m._termage_animation_set_loop(
          this._handle,
          integer(count, 'loop count'),
        ),
      );
    }
    feedFrame(data, width, height, stride, delayMs) {
      this._open();
      this._validateFrame(data, width, height, stride);
      input(data, (p) =>
        check(
          m._termage_animation_feed_frame(
            this._handle,
            p,
            width,
            height,
            stride,
            integer(delayMs, 'delayMs'),
          ),
        ),
      );
    }
    _validateFrame(data, width, height, stride) {
      integer(width, 'width', 1);
      integer(height, 'height', 1);
      integer(stride, 'stride', width * 4);
      if (bytes(data).length < stride * height)
        throw new TermageInvalidArgumentError('Pixel buffer is too short');
    }
    pushFrameCopy(
      data,
      width,
      height,
      stride = width * 4,
      pts = 0n,
      duration = 0n,
    ) {
      this._open();
      this._validateFrame(data, width, height, stride);
      input(data, (p) =>
        check(
          m._tm_animation_push(
            this._handle,
            p,
            width,
            height,
            stride,
            timestamp(pts),
            timestamp(duration),
          ),
        ),
      );
    }
    endStream() {
      this._open();
      check(m._termage_animation_end_stream(this._handle));
    }
    close() {
      if (!this.closed) {
        this._context._open();
        m._termage_animation_destroy(this._handle);
        callbackError = undefined;
        callbackFailed = false;
        this.closed = true;
        this._context._children.delete(this);
      }
    }
  }
  return {
    Context,
    Image,
    Surface,
    Placement,
    Animation,
    TermageError,
    TermageInvalidArgumentError,
    TermageOutOfMemoryError,
    TermageIoError,
    TermageTimeoutError,
    TermageUnsupportedError,
    TermageDecodeError,
    TermageEncodeError,
    TermageProtocolError,
    TermageWouldBlockError,
    version: () => buildVersion,
  };
}
export {
  TermageError,
  TermageInvalidArgumentError,
  TermageOutOfMemoryError,
  TermageIoError,
  TermageTimeoutError,
  TermageUnsupportedError,
  TermageDecodeError,
  TermageEncodeError,
  TermageProtocolError,
  TermageWouldBlockError,
};
