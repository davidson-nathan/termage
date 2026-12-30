#include "platform/cells_windows.h"
#if TERMAGE_OS_WINDOWS
#include "platform/win_internal.h"
#include <stdlib.h>

bool Native_Enabled(const Context *context)
{
    const char *setting;
    DWORD mode;
    HANDLE handle;
    if (!context || context->writeFn || context->writeFd < 0) return false;
    handle = Platform_WinHandle(context->writeFd);
    if (handle == INVALID_HANDLE_VALUE || !GetConsoleMode(handle, &mode)) return false;
    setting = getenv("TERMAGE_WINDOWS_OUTPUT");
    if (setting && strcmp(setting, "native") == 0) return true;
    if (setting && strcmp(setting, "vt") == 0) return false;
    if (setting && strcmp(setting, "auto") != 0) return false;
    /* This file is compiled for Windows. Only console handles use native cells. */
    return true;
}

static WORD Native_Color(const COLORREF *palette, uint32_t rgb)
{
    int r = (int)((rgb >> 16) & 255), g = (int)((rgb >> 8) & 255), b = (int)(rgb & 255);
    unsigned best = 0;
    int bestDistance = 2147483647;
    for (unsigned i = 0; i < 16; ++i)
    {
        int dr = r - GetRValue(palette[i]), dg = g - GetGValue(palette[i]);
        int db = b - GetBValue(palette[i]);
        int distance = 299 * dr * dr + 587 * dg * dg + 114 * db * db;
        if (distance < bestDistance) { bestDistance = distance; best = i; }
    }
    return (WORD)best;
}

termage_status Native_Begin(NativeCells *f, Context *ctx, uint32_t col,
                            uint32_t row, uint32_t cols, uint32_t rows)
{
    CONSOLE_SCREEN_BUFFER_INFOEX info;
    size_t count;
    termage_status flushed = Context_Flush(ctx);
    if (flushed != TERMAGE_STATUS_OK) return flushed;
    memset(f, 0, sizeof *f);
    if (!col || !row || col > 32767 || row > 32767 || !cols || !rows || cols > 32767 || rows > 32767 ||
        !Termage_SizeMul(cols, rows, &count) || count > TERMAGE_MAX_IMAGE_PIXELS)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    f->handle = Platform_WinHandle(ctx->writeFd);
    memset(&info, 0, sizeof info);
    info.cbSize = sizeof info;
    if (!GetConsoleScreenBufferInfoEx(f->handle, &info)) return TERMAGE_STATUS_IO;
    memcpy(f->palette, info.ColorTable, sizeof f->palette);
    f->viewport = info.srWindow;
    f->cursorX = info.dwCursorPosition.X;
    f->cursorY = info.dwCursorPosition.Y;
    if (ctx->embedded)
    {
        f->x = (int)info.srWindow.Left + (int)col - 1;
        f->y = (int)info.srWindow.Top + (int)row - 1;
    }
    else
    {
        f->x = f->cursorX + (int)col - 1;
        f->y = f->cursorY + (int)row - 1;
    }
    f->cols = (int)cols;
    f->rows = (int)rows;
    f->cells = calloc(count, sizeof *f->cells);
    f->used = calloc(count, 1);
    if (!f->cells || !f->used)
    {
        free(f->cells); free(f->used);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    return TERMAGE_STATUS_OK;
}

void Native_Put(NativeCells *f, uint32_t col, uint32_t row, uint32_t glyph,
                uint32_t fg, uint32_t bg)
{
    size_t index = (size_t)row * (size_t)f->cols + col;
    if (col >= (uint32_t)f->cols || row >= (uint32_t)f->rows) return;
    f->cells[index].Char.UnicodeChar = (WCHAR)glyph;
    f->cells[index].Attributes = Native_Color(f->palette, fg)
                               | (WORD)(Native_Color(f->palette, bg) << 4);
    f->used[index] = 1;
}

termage_status Native_Clear(Context *ctx, uint32_t col, uint32_t row, uint32_t cols,
                            uint32_t rows, bool screen)
{
    CONSOLE_SCREEN_BUFFER_INFO info;
    HANDLE h = Platform_WinHandle(ctx->writeFd);
    termage_status status = Context_Flush(ctx);
    if (status != TERMAGE_STATUS_OK) return status;
    if (!GetConsoleScreenBufferInfo(h, &info)) return TERMAGE_STATUS_IO;
    if (screen)
    {
        col = row = 1;
        cols = (uint32_t)(info.srWindow.Right - info.srWindow.Left + 1);
        rows = (uint32_t)(info.srWindow.Bottom - info.srWindow.Top + 1);
    }
    if (!col || !row) return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (!cols || !rows) return TERMAGE_STATUS_OK;
    if (col > (uint32_t)(info.srWindow.Right - info.srWindow.Left + 1)) return TERMAGE_STATUS_OK;
    for (uint32_t i = 0; i < rows && (uint64_t)row + i <=
         (uint32_t)(info.srWindow.Bottom - info.srWindow.Top + 1); ++i)
    {
        COORD pos;
        DWORD n, length = cols;
        pos.X = (SHORT)((int)info.srWindow.Left + (int)col - 1);
        pos.Y = (SHORT)((int)info.srWindow.Top + (int)row + (int)i - 1);
        if (length > (DWORD)(info.srWindow.Right - pos.X + 1))
            length = (DWORD)(info.srWindow.Right - pos.X + 1);
        if (!FillConsoleOutputCharacterW(h, L' ', length, pos, &n) || n != length ||
            !FillConsoleOutputAttribute(h, info.wAttributes, length, pos, &n) || n != length)
            return TERMAGE_STATUS_IO;
    }
    if (screen)
    {
        COORD home = {info.srWindow.Left, info.srWindow.Top};
        if (!SetConsoleCursorPosition(h, home)) return TERMAGE_STATUS_IO;
    }
    return TERMAGE_STATUS_OK;
}

termage_status Native_End(NativeCells *f, bool advance)
{
    termage_status status = TERMAGE_STATUS_OK;
    for (int row = 0; row < f->rows; ++row)
    {
        int y = f->y + row;
        if (y < f->viewport.Top || y > f->viewport.Bottom) continue;
        for (int col = 0; col < f->cols; )
        {
            int start, end, x;
            SMALL_RECT dest;
            COORD size, origin;
            while (col < f->cols && (!f->used[(size_t)row * (size_t)f->cols + (size_t)col]
                   || f->x + col < f->viewport.Left || f->x + col > f->viewport.Right)) ++col;
            start = col;
            while (col < f->cols && f->used[(size_t)row * (size_t)f->cols + (size_t)col]
                   && f->x + col <= f->viewport.Right) ++col;
            end = col;
            if (end == start) continue;
            x = f->x + start;
            dest.Left = (SHORT)x; dest.Right = (SHORT)(f->x + end - 1);
            dest.Top = dest.Bottom = (SHORT)y;
            size.X = (SHORT)f->cols; size.Y = (SHORT)f->rows;
            origin.X = (SHORT)start; origin.Y = (SHORT)row;
            if (!WriteConsoleOutputW(f->handle, f->cells, size, origin, &dest))
                status = TERMAGE_STATUS_IO;
        }
    }
    if (advance && status == TERMAGE_STATUS_OK)
    {
        COORD pos;
        pos.X = (SHORT)f->cursorX;
        pos.Y = (SHORT)(f->y + f->rows < f->viewport.Bottom ? f->y + f->rows : f->viewport.Bottom);
        if (!SetConsoleCursorPosition(f->handle, pos)) status = TERMAGE_STATUS_IO;
    }
    free(f->cells); free(f->used);
    return status;
}
#endif
