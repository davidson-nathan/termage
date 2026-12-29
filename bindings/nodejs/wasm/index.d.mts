export type Bytes = Uint8Array | ArrayBuffer;
export type Timestamp = number | bigint;
export type Protocol = 1 | 2 | 3 | 4 | 5 | 6;
export type PlacementOptions = {
  cols?: number;
  rows?: number;
  preserveAspect?: boolean;
  hAlign?: -1 | 0 | 1;
  vAlign?: -1 | 0 | 1;
  offsetXPx?: number;
  offsetYPx?: number;
  layer?: { plane?: 0 | 1 | 2; order?: number };
  padding?: { top?: number; right?: number; bottom?: number; left?: number };
};
export type Origin = {
  col?: number;
  row?: number;
  preserveCursor?: boolean;
  synchronizedOutput?: boolean;
};
export type Config = {
  write: (data: Uint8Array) => void;
  /** Defaults to half-block (1). Select the protocol supported by your terminal. */
  protocolOverride?: Protocol;
  colorDepthHint?: 0 | 16 | 256 | 24;
};
export class TermageError extends Error {
  code: number;
}
export class TermageInvalidArgumentError extends TermageError {}
export class TermageOutOfMemoryError extends TermageError {}
export class TermageIoError extends TermageError {}
export class TermageTimeoutError extends TermageError {}
export class TermageUnsupportedError extends TermageError {}
export class TermageDecodeError extends TermageError {}
export class TermageEncodeError extends TermageError {}
export class TermageProtocolError extends TermageError {}
export class TermageWouldBlockError extends TermageError {}
export interface Placement extends PlacementOptions {}
export interface Image {
  readonly width: number;
  readonly height: number;
  readonly closed: boolean;
  close(): void;
}
export interface Context {
  readonly closed: boolean;
  loadImage(data: Bytes): Image;
  createImageRGBA(
    data: Bytes,
    width: number,
    height: number,
    stride?: number,
  ): Image;
  /** Returns the explicitly selected protocol. Browser terminals are not probed. */
  detect(): Promise<Protocol>;
  draw(image: Image, placement?: PlacementOptions): void;
  setOrigin(origin?: Origin | null): void;
  /** Surfaces require the native Node.js backend and are unsupported here. */
  createSurface(options?: unknown): never;
  flush(): void;
  clear(): void;
  close(): void;
}
export interface Animation {
  readonly width: number;
  readonly height: number;
  readonly frameCount: number;
  readonly closed: boolean;
  frameDelay(index: number): number;
  framePixels(index: number): {
    pixels: Uint8Array;
    width: number;
    height: number;
    stride: number;
  };
  play(nowMs: Timestamp, placement?: PlacementOptions): bigint;
  tick(nowMs: Timestamp): bigint;
  stop(): void;
  setLoop(count: number): void;
  feedFrame(
    data: Bytes,
    width: number,
    height: number,
    stride: number,
    delayMs: number,
  ): void;
  pushFrameCopy(
    data: Bytes,
    width: number,
    height: number,
    stride?: number,
    ptsNs?: Timestamp,
    durationNs?: Timestamp,
  ): void;
  endStream(): void;
  close(): void;
}
export interface Termage {
  Context: new (config: Config) => Context;
  Placement: new (options?: PlacementOptions) => Placement;
  Animation: {
    create(context: Context): Animation;
    load(context: Context, data: Bytes, kind?: 'gif' | 'webp'): Animation;
  };
  TermageError: typeof TermageError;
  TermageInvalidArgumentError: typeof TermageInvalidArgumentError;
  TermageOutOfMemoryError: typeof TermageOutOfMemoryError;
  TermageIoError: typeof TermageIoError;
  TermageTimeoutError: typeof TermageTimeoutError;
  TermageUnsupportedError: typeof TermageUnsupportedError;
  TermageDecodeError: typeof TermageDecodeError;
  TermageEncodeError: typeof TermageEncodeError;
  TermageProtocolError: typeof TermageProtocolError;
  TermageWouldBlockError: typeof TermageWouldBlockError;
  version(): string;
}
export type ModuleOptions = {
  wasmBinary?: Uint8Array | ArrayBuffer;
  locateFile?: (path: string, prefix: string) => string;
};
export function initTermage(options?: ModuleOptions): Promise<Termage>;
export default initTermage;
