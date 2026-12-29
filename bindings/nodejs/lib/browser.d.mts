import type {
  Termage,
  Context as ContextType,
  Image as ImageType,
  Animation as AnimationType,
  Placement as PlacementType,
  PlacementOptions,
  Config,
  Origin,
  Protocol,
  Bytes,
  Timestamp,
  ModuleOptions,
} from '../wasm/index.mjs';
export type { PlacementOptions, Config, Origin, Protocol, Bytes, Timestamp };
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
} from '../wasm/index.mjs';
export type Context = ContextType;
export type Image = ImageType;
export type Animation = AnimationType;
export type Placement = PlacementType;
export const Context: Termage['Context'];
export const Image: new (...args: never[]) => Image;
export const Placement: Termage['Placement'];
export const Animation: Termage['Animation'];
/** Surfaces require the native Node.js backend. */
export const Surface: new (...args: never[]) => never;
export function version(): string;
export type BrowserTermage = Termage & {
  Image: typeof Image;
  Surface: typeof Surface;
  initTermage: typeof initTermage;
};
export function initTermage(options?: ModuleOptions): Promise<BrowserTermage>;
declare const termage: BrowserTermage;
export default termage;
