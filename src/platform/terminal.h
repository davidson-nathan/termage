#ifndef TERMAGE_PLATFORM_TERMINAL_H
#define TERMAGE_PLATFORM_TERMINAL_H
#include <stdbool.h>
#include <stdint.h>

struct Context;
typedef struct PlatformWindow
{
    uint32_t cols, rows, pixelWidth, pixelHeight;
} PlatformWindow;

/* All descriptors are borrowed. Grid and pixel validity are independent. */
bool Platform_IsTty(int fd);
bool Platform_ConsoleReady(int fd);
bool Platform_Window(int fd, PlatformWindow *window);
bool Platform_QueryCursor(struct Context *context, uint32_t *row, uint32_t *col);
#endif
