import createModule from './generated/node/termage.mjs';
import { createTermage } from './core.mjs';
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
} from './core.mjs';
export const initTermage = (options) => createTermage(createModule, options);
export default initTermage;
