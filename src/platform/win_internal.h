#ifndef TERMAGE_WIN_INTERNAL_H
#define TERMAGE_WIN_INTERNAL_H
#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <io.h>
#include <stdint.h>
#ifdef _MSC_VER
#include <stdlib.h>
static inline void __cdecl Platform_IgnoreInvalidParameter(const wchar_t *a, const wchar_t *b,
    const wchar_t *c, unsigned int d, uintptr_t e)
{
    (void)a; (void)b; (void)c; (void)d; (void)e;
}
#endif
/* Borrow a CRT descriptor without allowing an invalid descriptor to abort the host. */
static inline HANDLE Platform_WinHandle(int fd)
{
    intptr_t handle;
    if (fd < 0) return INVALID_HANDLE_VALUE;
#ifdef _MSC_VER
    _invalid_parameter_handler previous =
        _set_thread_local_invalid_parameter_handler(Platform_IgnoreInvalidParameter);
#endif
    handle = _get_osfhandle(fd);
#ifdef _MSC_VER
    _set_thread_local_invalid_parameter_handler(previous);
#endif
    return handle == -1 || handle == -2 ? INVALID_HANDLE_VALUE : (HANDLE)handle;
}
#endif
#endif
