// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0
#include "termage.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(expr))                                                                               \
        {                                                                                          \
            fprintf(stderr, "%d: %s\n", __LINE__, #expr);                                          \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

typedef struct Capture
{
    size_t count;
    size_t bytes;
    int invalid;
} Capture;

static int capture(void *arg, const void *data, size_t size)
{
    Capture *c = arg;
    const char origin[] = "\x1b[3;5H";
    if (size < sizeof origin - 1U || memcmp(data, origin, sizeof origin - 1U) != 0)
        c->invalid = 1;
    c->count++;
    c->bytes += size;
    return 0;
}

int main(void)
{
    for (int protocol = TERMAGE_PROTOCOL_HALFBLOCK; protocol <= TERMAGE_PROTOCOL_DOT_CELL;
         protocol++)
    {
        Capture c = {0};
        termage_config cfg = {.write_fd = -1,
                              .write_fn = capture,
                              .write_user_data = &c,
                              .protocol_override = protocol};
        termage_context *ctx = NULL;
        termage_surface *s = NULL;
        termage_surface_stats stats = {0};
        termage_origin o = {.col = 4, .row = 2};
        termage_placement p = {.cols = 4, .rows = 2};
        termage_frame_view frame = TERMAGE_FRAME_VIEW_INIT;
        uint8_t rgba[4 * 4 * 4];
        memset(rgba, 255, sizeof rgba);
        frame.width = 4;
        frame.height = 4;
        frame.strides[0] = 16;
        frame.plane_count = 1;
        frame.planes[0] = rgba;
        frame.format = TERMAGE_PIXFMT_RGBA32;
        CHECK(termage_context_create(&ctx, &cfg) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_create(ctx, &o, &p, &s) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_present(s, &frame) == TERMAGE_STATUS_OK);
        p.cols = 0;
        CHECK(termage_surface_configure(s, &o, &p) == TERMAGE_STATUS_INVALID_ARGUMENT);
        for (unsigned i = 0; i < 100; i++)
        {
            rgba[0] = (uint8_t)i;
            CHECK(termage_surface_present(s, &frame) == TERMAGE_STATUS_OK);
        }
        CHECK(termage_surface_get_stats(s, &stats) == TERMAGE_STATUS_OK);
        CHECK(stats.frames == 101 && stats.bytes_written == c.bytes && c.count > 0);
        CHECK(termage_surface_clear(s) == TERMAGE_STATUS_OK);
        frame.width = 2;
        frame.format = TERMAGE_PIXFMT_BGRA32;
        CHECK(termage_surface_present(s, &frame) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_destroy(s) == TERMAGE_STATUS_OK);
        termage_context_destroy(ctx);
        CHECK(c.invalid == 0);
    }
    return 0;
}
