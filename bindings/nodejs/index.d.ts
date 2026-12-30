/// <reference types="node" />

export type Config = {
  writeFd?: number;
  write?: (data: Buffer) => void;
  probeTimeoutMs?: number;
  protocolOverride?: number;
  colorDepthHint?: number;
  backgroundRgba?: number;
  sixelDither?: number;
  cellResolution?: number;
  cellDither?: number;
  blockfitGrid?: number;
  blockfitGlyphs?: number;
};
export type Origin = {
  col?: number;
  row?: number;
  preserveCursor?: boolean;
  synchronizedOutput?: boolean;
};
export type PlacementOptions = {
  cols?: number;
  rows?: number;
  offsetXPx?: number;
  offsetYPx?: number;
  preserveAspect?: boolean;
  hAlign?: number;
  vAlign?: number;
};
export const SurfacePolicyFlag: Readonly<{
  HOST_MANAGED: 1;
  RASTER_CLIP: 2;
  EXPERIMENTAL_ITERM2: 4;
}>;
export const LayerCapability: Readonly<{
  BEHIND_TEXT: 1;
  BEHIND_BACKGROUND: 2;
  IMAGE_STACKING: 4;
  CELL_OCCLUSION: 8;
  RASTER_OCCLUSION: 16;
}>;
export type SurfacePolicy = {
  flags: number;
  cellWidthPx?: number;
  cellHeightPx?: number;
};
export type SurfaceOptions = Origin &
  PlacementOptions & { policy?: SurfacePolicy };
export type Rect = {
  col?: number;
  row?: number;
  cols?: number;
  rows?: number;
};
export type Layer = {
  plane?: number;
  order?: number;
};
export type SurfaceStats = {
  frames: number;
  bytesWritten: number;
  packets: number;
  writeNs: number;
};
export class TermageError extends Error {
  code: string;
}
export class TermageInvalidArgumentError extends TermageError {}
export class TermageOutOfMemoryError extends TermageError {}
export class TermageIoError extends TermageError {}
export class TermageTimeoutError extends TermageError {}
export class TermageUnsupportedError extends TermageError {}
export class TermageDecodeError extends TermageError {}
export class TermageEncodeError extends TermageError {}
export class TermageProtocolError extends TermageError {}
export class Placement {
  constructor(options?: Partial<Placement>);
  cols: number;
  rows: number;
  preserveAspect: boolean;
}
export class Image {
  width: number;
  height: number;
  closed: boolean;
  close(): void;
  [Symbol.dispose](): void;
}
export class Surface {
  closed: boolean;
  present(
    pixels: Buffer | Uint8Array,
    width: number,
    height: number,
    stride: number,
    format?: number,
  ): void;
  presentAtGeneration(
    pixels: Buffer | Uint8Array,
    width: number,
    height: number,
    stride: number,
    generation: bigint,
    format?: number,
  ): void;
  getInfo(): { caps: number; generation: bigint; damage: Rect };
  ackDamage(): void;
  setCellSize(width: number, height: number): void;
  draw(image: Image): void;
  configure(options: SurfaceOptions): void;
  setOcclusions(rects?: Rect[]): void;
  setLayer(layer: Layer): void;
  clear(): void;
  getStats(): SurfaceStats;
  close(): void;
  [Symbol.dispose](): void;
}
export class Context {
  constructor(config?: Config);
  closed: boolean;
  loadImage(input: string | Buffer | Uint8Array): Image;
  detect(fd?: number): Promise<number>;
  draw(image: Image, placement?: Placement | PlacementOptions): void;
  getProtocol(): number;
  getLayerCapabilities(): number;
  setProtocolAuto(): void;
  setProtocolPreferred(protocol: number): void;
  setOrigin(origin?: Origin): void;
  probeBegin(): void;
  probeFeed(data: Buffer | Uint8Array): void;
  probeEnd(): number;
  probeReadPassthrough(buffer: Buffer): number;
  createSurface(options: SurfaceOptions): Surface;
  flush(): void;
  clear(): void;
  close(): void;
  [Symbol.dispose](): void;
}
export type Timestamp = number | bigint;
export type AnimationFrame = {
  pixels: Buffer;
  width: number;
  height: number;
  stride: number;
};
export type AnimationOptions = {
  queueDepth?: number;
  workingSetBytes?: number;
  preparedQueueDepth?: number;
  dropPolicy?: 0 | 1 | 2;
  maxLatenessNs?: Timestamp;
};
export type AnimationSourceFrame = {
  pixels: Buffer | Uint8Array;
  width: number;
  height: number;
  stride: number;
  ptsNs?: Timestamp;
  durationNs?: Timestamp;
};
export type AnimationSource = {
  nextFrame(): AnimationSourceFrame | null | undefined;
  seek?(ptsNs: Timestamp): boolean;
  close?(): void;
  cancel?(): void;
};
export class Animation {
  readonly width: number;
  readonly height: number;
  readonly frameCount: number;
  closed: boolean;
  static create(context: Context): Animation;
  static load(
    context: Context,
    input: string | Buffer | Uint8Array,
    kind?: 'gif' | 'webp',
  ): Animation;
  frameDelay(index: number): number;
  framePixels(index: number): AnimationFrame;
  play(nowMs: Timestamp, placement?: Placement): Timestamp;
  tick(nowMs: Timestamp): Timestamp;
  stop(): void;
  setLoop(count: number): void;
  feedFrame(
    pixels: Buffer | Uint8Array,
    width: number,
    height: number,
    stride: number,
    delayMs: number,
  ): void;
  pushFrameCopy(
    pixels: Buffer | Uint8Array,
    width: number,
    height: number,
    stride?: number,
    ptsNs?: Timestamp,
    durationNs?: Timestamp,
  ): void;
  pushFrameRef(
    pixels: Buffer | Uint8Array,
    width: number,
    height: number,
    stride?: number,
    ptsNs?: Timestamp,
    durationNs?: Timestamp,
  ): void;
  setSource(source: AnimationSource): void;
  setOptions(options?: AnimationOptions): void;
  endStream(): void;
  close(): void;
  [Symbol.dispose](): void;
}
export function version(): string;
export function initTermage(): Promise<typeof termage>;

declare const termage: {
  Context: typeof Context;
  Image: typeof Image;
  Placement: typeof Placement;
  TermageError: typeof TermageError;
  TermageInvalidArgumentError: typeof TermageInvalidArgumentError;
  TermageOutOfMemoryError: typeof TermageOutOfMemoryError;
  TermageIoError: typeof TermageIoError;
  TermageTimeoutError: typeof TermageTimeoutError;
  TermageUnsupportedError: typeof TermageUnsupportedError;
  TermageDecodeError: typeof TermageDecodeError;
  TermageEncodeError: typeof TermageEncodeError;
  TermageProtocolError: typeof TermageProtocolError;
  Surface: typeof Surface;
  Animation: typeof Animation;
  version: typeof version;
  initTermage: typeof initTermage;
};
export default termage;
