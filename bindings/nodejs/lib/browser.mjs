import createEmbeddedModule from '../wasm/generated/embedded.mjs';
import { createTermage } from '../wasm/core.mjs';

const initPortable = (options) => createTermage(createEmbeddedModule, options);

// ESM imports wait for the browser backend to finish loading.
const api = await initPortable();
export const {
  Context,
  Image,
  Placement,
  Surface,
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
  version,
} = api;
export function initTermage(options) {
  return options === undefined
    ? Promise.resolve(termage)
    : initPortable(options).then((api) => Object.assign(api, { initTermage }));
}
const termage = Object.assign(api, { initTermage });
export default termage;
