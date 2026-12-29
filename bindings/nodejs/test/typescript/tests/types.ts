import termage, * as namespace from '@nathansan/termage';
import type {
  AnimationFrame,
  AnimationOptions,
  AnimationSource,
  AnimationSourceFrame,
  Config,
  Layer,
  Origin,
  PlacementOptions,
  Rect,
  SurfaceOptions,
  SurfaceStats,
  Timestamp,
} from '@nathansan/termage';

const config: Config = {
  writeFd: 1,
  write: (data) => void data,
  probeTimeoutMs: 10,
  protocolOverride: 1,
  colorDepthHint: 24,
  backgroundRgba: 0,
  sixelDither: 0,
  cellResolution: 0,
  cellDither: 0,
  blockfitGrid: 0,
  blockfitGlyphs: 0,
};
const origin: Origin = {
  col: 1,
  row: 2,
  preserveCursor: true,
  synchronizedOutput: true,
};
const placementOptions: PlacementOptions = {
  cols: 40,
  rows: 20,
  offsetXPx: 1,
  offsetYPx: 2,
  preserveAspect: true,
  hAlign: 1,
  vAlign: 1,
};
const surfaceOptions: SurfaceOptions = { ...origin, ...placementOptions };
const rect: Rect = { col: 0, row: 0, cols: 1, rows: 1 };
const layer: Layer = { plane: 1, order: 2 };
const stats: SurfaceStats = {
  frames: 1,
  bytesWritten: 2,
  packets: 3,
  writeNs: 4,
};
const timestamp: Timestamp = 1n;
const frame: AnimationFrame = {
  pixels: Buffer.alloc(4),
  width: 1,
  height: 1,
  stride: 4,
};
const sourceFrame: AnimationSourceFrame = {
  pixels: new Uint8Array(4),
  width: 1,
  height: 1,
  stride: 4,
  ptsNs: timestamp,
  durationNs: timestamp,
};
const source: AnimationSource = {
  nextFrame: () => sourceFrame,
  seek: () => true,
  close: () => {},
  cancel: () => {},
};
const options: AnimationOptions = {
  queueDepth: 1,
  workingSetBytes: 4,
  preparedQueueDepth: 1,
  dropPolicy: 1,
  maxLatenessNs: timestamp,
};
void [config, surfaceOptions, rect, layer, stats, frame, source, options];

const context = new termage.Context(config);
const namespaceContext = new namespace.Context(config);
const selectedProtocol: number = context.getProtocol();
void selectedProtocol;
context.setProtocolAuto();
context.setProtocolPreferred(2);
// @ts-expect-error Protocol values are numeric.
context.setProtocolPreferred('sixel');
const placement = new termage.Placement(placementOptions);
declare const image: namespace.Image;
declare const surface: termage.Surface;
declare const animation: namespace.Animation;
void [context, namespaceContext, placement, image, surface, animation];

const baseError: termage.TermageError = new termage.TermageError('error');
const invalidArgument: namespace.TermageInvalidArgumentError =
  new namespace.TermageInvalidArgumentError('invalid');
const outOfMemory: namespace.TermageOutOfMemoryError =
  new namespace.TermageOutOfMemoryError('memory');
const io: namespace.TermageIoError = new namespace.TermageIoError('io');
const timeout: namespace.TermageTimeoutError =
  new namespace.TermageTimeoutError('timeout');
const unsupported: namespace.TermageUnsupportedError =
  new namespace.TermageUnsupportedError('unsupported');
const decode: namespace.TermageDecodeError = new namespace.TermageDecodeError(
  'decode',
);
const encode: namespace.TermageEncodeError = new namespace.TermageEncodeError(
  'encode',
);
const protocol: namespace.TermageProtocolError =
  new namespace.TermageProtocolError('protocol');
const version: string = termage.version();
void [
  baseError,
  invalidArgument,
  outOfMemory,
  io,
  timeout,
  unsupported,
  decode,
  encode,
  protocol,
  version,
];

// @ts-expect-error Protocol configuration uses numeric values.
const invalidProtocol: Config = { protocolOverride: 'halfblock' };
// @ts-expect-error Drop policy accepts only 0, 1, or 2.
const invalidDropPolicy: AnimationOptions = { dropPolicy: 3 };
async function detectType(context: termage.Context): Promise<void> {
  // @ts-expect-error detect() resolves to the detected numeric protocol.
  const detected: string = await context.detect();
  void detected;
}
// @ts-expect-error Config does not accept unknown keys.
const unknownConfig: Config = { unknownOption: true };
void [invalidProtocol, invalidDropPolicy, detectType, unknownConfig];
