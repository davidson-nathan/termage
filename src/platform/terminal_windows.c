#include "platform/platform.h"
#if TERMAGE_OS_WINDOWS
#include "platform/terminal.h"
#include "platform/win_internal.h"
#include "core/core.h"

bool Platform_IsTty(int fd)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE handle = Platform_WinHandle(fd);
    return handle != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(handle, &info) != 0;
}

bool Platform_Window(int fd, PlatformWindow *window)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE handle = Platform_WinHandle(fd);
    if (!window || handle == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(handle, &info)) return false;
    window->cols = (uint32_t)(info.srWindow.Right - info.srWindow.Left + 1);
    window->rows = (uint32_t)(info.srWindow.Bottom - info.srWindow.Top + 1);
    window->pixelWidth = window->pixelHeight = 0;
    return window->cols && window->rows;
}

bool Platform_QueryCursor(struct Context *context, uint32_t *row, uint32_t *col)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE handle;
    if (!context || context->writeFn || !row || !col) return false;
    handle = Platform_WinHandle(context->writeFd);
    if (handle == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(handle, &info) ||
        info.dwCursorPosition.X < info.srWindow.Left || info.dwCursorPosition.X > info.srWindow.Right ||
        info.dwCursorPosition.Y < info.srWindow.Top || info.dwCursorPosition.Y > info.srWindow.Bottom) return false;
    *row = (uint32_t)(info.dwCursorPosition.Y - info.srWindow.Top + 1);
    *col = (uint32_t)(info.dwCursorPosition.X - info.srWindow.Left + 1);
    return true;
}
#endif
