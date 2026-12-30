#ifndef TERMAGE_CELLS_WINDOWS_H
#define TERMAGE_CELLS_WINDOWS_H
#include "platform/platform.h"
#include "core.h"
#if TERMAGE_OS_WINDOWS
#include <windows.h>

typedef struct NativeCells
{
    HANDLE handle;
    CHAR_INFO *cells;
    unsigned char *used;
    COLORREF palette[16];
    int x, y, cols, rows;
    int cursorX, cursorY;
    SMALL_RECT viewport;
} NativeCells;

bool Native_Enabled(const Context *context);
termage_status Native_Begin(NativeCells *frame, Context *context, uint32_t col,
                            uint32_t row, uint32_t cols, uint32_t rows);
void Native_Put(NativeCells *frame, uint32_t col, uint32_t row, uint32_t glyph,
                uint32_t fg, uint32_t bg);
termage_status Native_Clear(Context *context, uint32_t col, uint32_t row, uint32_t cols, uint32_t rows, bool screen);
termage_status Native_End(NativeCells *frame, bool advance);
#endif

/* Return whether the native console handled the request. */
static inline bool Native_TryClear(Context *context, uint32_t col, uint32_t row,
                                   uint32_t cols, uint32_t rows, bool screen,
                                   termage_status *status)
{
#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        *status = Native_Clear(context, col, row, cols, rows, screen);
        return true;
    }
#else
    (void)context;
    (void)col;
    (void)row;
    (void)cols;
    (void)rows;
    (void)screen;
    (void)status;
#endif
    return false;
}
#endif
