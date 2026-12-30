class TermageError(Exception):
    def __init__(self, message="Termage operation failed", status=None):
        super().__init__(message)
        self.status = status


class TermageInvalidArgumentError(TermageError): pass
class TermageOutOfMemoryError(TermageError): pass
class TermageIoError(TermageError): pass
class TermageTimeoutError(TermageError): pass
class TermageUnsupportedError(TermageError): pass
class TermageDecodeError(TermageError): pass
class TermageEncodeError(TermageError): pass
class TermageProtocolError(TermageError): pass
class TermageWouldBlockError(TermageError): pass
class TermageStaleError(TermageError): pass
class TermageClosedError(TermageError): pass

_ERRORS = {
    1: TermageInvalidArgumentError, 2: TermageOutOfMemoryError,
    3: TermageIoError, 4: TermageTimeoutError, 5: TermageUnsupportedError,
    6: TermageDecodeError, 7: TermageEncodeError, 8: TermageProtocolError,
    9: TermageWouldBlockError, 10: TermageStaleError,
}

def check(status, lib):
    status = int(status)
    if status:
        text = lib.termage_status_string(status)
        raise _ERRORS.get(status, TermageError)(
            ffi.string(text).decode("utf-8", "replace") if text != ffi.NULL else "Termage error",
            status,
        )

from ._ffi import ffi
