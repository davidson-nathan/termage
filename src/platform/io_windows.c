#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/io.h"
#include "platform/terminal.h"
#include "platform/win_internal.h"
#include <limits.h>
#include <stdbool.h>

/* Serialize mode changes made by this library. Restore only bits we enabled. */
static SRWLOCK s_platformConsoleLock = SRWLOCK_INIT;

bool Platform_ConsoleReady(int fd)
{
    HANDLE handle = Platform_WinHandle(fd);
    DWORD mode, current;
    DWORD bits = ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    bool ready = false;
    AcquireSRWLockExclusive(&s_platformConsoleLock);
    if (handle != INVALID_HANDLE_VALUE && GetConsoleMode(handle, &mode) &&
        SetConsoleMode(handle, mode | bits))
    {
        ready = true;
        if (GetConsoleMode(handle, &current)) (void)SetConsoleMode(handle, current & ~(bits & ~mode));
    }
    ReleaseSRWLockExclusive(&s_platformConsoleLock);
    return ready;
}

termage_status Platform_Write(int fd, const uint8_t *data, size_t size, size_t *written)
{
    HANDLE handle = Platform_WinHandle(fd);
    size_t offset = 0;
    DWORD mode;
    termage_status status = TERMAGE_STATUS_OK;
    if (written == NULL) return TERMAGE_STATUS_INVALID_ARGUMENT;
    *written = 0;
    if (handle == INVALID_HANDLE_VALUE || (size && !data)) return TERMAGE_STATUS_IO;
    if (GetConsoleMode(handle, &mode))
    {
        DWORD original, current;
        DWORD required = ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        AcquireSRWLockExclusive(&s_platformConsoleLock);
        if (!GetConsoleMode(handle, &original) ||
            !SetConsoleMode(handle, original | required))
        {
            ReleaseSRWLockExclusive(&s_platformConsoleLock);
            return TERMAGE_STATUS_UNSUPPORTED;
        }
        while (offset < size)
        {
            wchar_t wide[4096];
            size_t bytes = size - offset > 4096 ? 4096 : size - offset;
            int count;
            DWORD n;
            /* Keep UTF-8 sequences intact at chunk boundaries. */
            if (offset + bytes < size)
                while (bytes && (data[offset + bytes] & 0xc0u) == 0x80u) --bytes;
            if (!bytes) { status = TERMAGE_STATUS_IO; break; }
            count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                        (const char *)data + offset, (int)bytes, wide, 4096);
            if (!count || !WriteConsoleW(handle, wide, (DWORD)count, &n, NULL) || !n)
            { status = TERMAGE_STATUS_IO; break; }
            if (n == (DWORD)count) offset += bytes;
            else
            {
                int consumed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide,
                                                  (int)n, NULL, 0, NULL, NULL);
                if (consumed <= 0) { status = TERMAGE_STATUS_IO; break; }
                offset += (size_t)consumed;
            }
        }
        if (GetConsoleMode(handle, &current))
            (void)SetConsoleMode(handle, current & ~(required & ~original));
        ReleaseSRWLockExclusive(&s_platformConsoleLock);
    }
    else
    {
        /* WriteFile bypasses CRT text translation for pipes and files. */
        while (offset < size)
        {
            DWORD n;
            DWORD chunk = size - offset > 0x7fffffffu ? 0x7fffffffu : (DWORD)(size - offset);
            if (!WriteFile(handle, data + offset, chunk, &n, NULL) || !n)
            { status = TERMAGE_STATUS_IO; break; }
            offset += n;
        }
    }
    *written = offset;
    return status;
}
#endif
