// Copyright 2026 Davidson Nathan
// SPDX-License-Identifier: Apache-2.0
#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif
#include "termage.h"
#include <stdio.h>
#include <stdlib.h>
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

static char packet[1024 * 1024];
static size_t used;

static int capture(void *unused, const void *data, size_t size)
{
    (void)unused;
    if (size >= sizeof packet - used)
        return -1;
    memcpy(packet + used, data, size);
    used += size;
    packet[used] = '\0';
    return 0;
}

static void reset(void)
{
    used = 0;
    packet[0] = '\0';
}

static int test_raster(termage_protocol protocol)
{
    termage_config cfg = {.write_fd = -1, .write_fn = capture, .protocol_override = (int)protocol};
    termage_surface_options opts = TERMAGE_SURFACE_OPTIONS_INIT;
    termage_origin origin = {.col = 2, .row = 1, .preserve_cursor = 1};
    termage_placement placement = {.cols = 4, .rows = 3, .halign = -1, .valign = -1};
    termage_rect mask = {.col = 3, .row = 2, .cols = 2, .rows = 1}, damage;
    termage_context *ctx = NULL;
    termage_surface *surface = NULL;
    termage_frame_view frame = TERMAGE_FRAME_VIEW_INIT;
    uint8_t pixels[16 * 15 * 4];
    uint32_t caps = 0;
    memset(pixels, 127, sizeof pixels);
    for (size_t i = 3; i < sizeof pixels; i += 4)
        pixels[i] = 255;
    frame.planes[0] = pixels;
    frame.strides[0] = 16 * 4;
    frame.width = 16;
    frame.height = 15;
    frame.plane_count = 1;
    frame.format = TERMAGE_PIXFMT_RGBA32;
    opts.flags = TERMAGE_SURFACE_HOST_MANAGED | TERMAGE_SURFACE_RASTER_CLIP;
    if (protocol == TERMAGE_PROTOCOL_ITERM2)
        opts.flags |= TERMAGE_SURFACE_EXPERIMENTAL_ITERM2;
    opts.cell_width_px = 4;
    opts.cell_height_px = 5;
    CHECK(termage_context_create(&ctx, &cfg) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_create_ex(ctx, &origin, &placement, &opts, &surface)
          == TERMAGE_STATUS_OK);
    CHECK(termage_surface_get_caps(surface, &caps) == TERMAGE_STATUS_OK);
    CHECK((caps & TERMAGE_SURFACE_CAP_RASTER_CLIP) != 0);
    CHECK((caps & TERMAGE_SURFACE_CAP_HOST_MANAGED) != 0);
    CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
    reset();
    CHECK(termage_surface_set_occlusions(surface, &mask, 1) == TERMAGE_STATUS_OK);
    CHECK(used == 0);
    CHECK(termage_surface_get_damage(surface, &damage) == TERMAGE_STATUS_OK);
    CHECK(damage.col == 3 && damage.row == 2 && damage.cols == 2 && damage.rows == 1);
    CHECK(termage_surface_ack_damage(surface) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
    CHECK(strstr(packet, protocol == TERMAGE_PROTOCOL_SIXEL ? "\033P0;1q" : "\033]1337;File=")
          != NULL);
    /* Every tile is anchored outside the mask. Inspect declared dimensions
     * for Sixel and verify all rectangles are disjoint from the menu. */
    if (protocol == TERMAGE_PROTOCOL_SIXEL)
    {
        const char *p = packet;
        unsigned row = 0, col = 0, tiles = 0, area = 0;
        while (*p)
        {
            unsigned r, c, w, h;
            if (sscanf(p, "\033[%u;%uH", &r, &c) == 2 && strchr(p, 'H') != NULL)
            {
                row = r;
                col = c;
                p = strchr(p, 'H') + 1;
            }
            else if (strncmp(p, "\033P0;1q", 6) == 0)
            {
                const char *end = strstr(p, "\033\\");
                CHECK(end != NULL);
                CHECK(sscanf(p + 6, "\" 1 ; 1 ; %u ; %u", &w, &h) == 2);
                CHECK(row > 0 && col > 0);
                unsigned x = (col - 1) * 4, y = (row - 1) * 5;
                CHECK(x + w <= 6 * 4 && y + h <= 4 * 5);
                CHECK(x + w <= 3 * 4 || x >= 5 * 4 || y + h <= 2 * 5 || y >= 3 * 5);
                area += w * h;
                ++tiles;
                p = end + 2;
            }
            else
                ++p;
        }
        CHECK(tiles == 4 && area == 16 * 15 - 8 * 5);
    }
    mask.col = 2;
    mask.row = 1;
    mask.cols = 1;
    mask.rows = 2;
    reset();
    CHECK(termage_surface_set_occlusions(surface, &mask, 1) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_set_occlusions(surface, NULL, 0) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
    reset();
    CHECK(termage_surface_set_cell_size(surface, 5, 6) == TERMAGE_STATUS_OK);
    CHECK(used == 0);
    CHECK(termage_surface_get_damage(surface, &damage) == TERMAGE_STATUS_OK);
    CHECK(damage.col == 2 && damage.row == 1 && damage.cols == 4 && damage.rows == 3);
    CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    termage_context_destroy(ctx);
    return 0;
}

static int test_managed(termage_protocol protocol)
{
    termage_config cfg = {.write_fd = -1, .write_fn = capture, .protocol_override = (int)protocol};
    termage_surface_options opts = TERMAGE_SURFACE_OPTIONS_INIT;
    termage_origin origin = {.col = 2, .row = 1};
    termage_placement placement = {
        .cols = 4, .rows = 3, .layer = {TERMAGE_LAYER_BEHIND_BACKGROUND, 0}};
    termage_rect mask = {3, 2, 2, 1}, damage;
    termage_context *ctx = NULL;
    termage_surface *surface = NULL;
    termage_frame_view frame = TERMAGE_FRAME_VIEW_INIT;
    uint8_t pixels[64];
    memset(pixels, 255, sizeof pixels);
    frame.planes[0] = pixels;
    frame.strides[0] = 16;
    frame.width = 4;
    frame.height = 4;
    frame.plane_count = 1;
    frame.format = TERMAGE_PIXFMT_RGBA32;
    opts.flags = TERMAGE_SURFACE_HOST_MANAGED;
    CHECK(termage_context_create(&ctx, &cfg) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_create_ex(ctx, &origin, &placement, &opts, &surface)
          == TERMAGE_STATUS_OK);
    CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
    if (protocol == TERMAGE_PROTOCOL_KITTY_GRAPHICS)
    {
        uint64_t generation;
        CHECK(termage_surface_get_generation(surface, &generation) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &mask, 1) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_layer(surface, (termage_layer){TERMAGE_LAYER_ABOVE_TEXT, 7})
              == TERMAGE_STATUS_OK);
        reset();
        CHECK(termage_surface_present_generation(surface, &frame, generation) == TERMAGE_STATUS_STALE);
        CHECK(used == 0);
        CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
        CHECK(strstr(packet, "a=d,d=I") != NULL || strstr(packet, "a=d,d=i") != NULL);
        CHECK(strstr(packet, "z=7") != NULL);
    }
    else
    {
        CHECK(termage_surface_set_occlusions(surface, &mask, 1) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, NULL, 0) == TERMAGE_STATUS_OK);
        reset();
        CHECK(termage_surface_present(surface, &frame) == TERMAGE_STATUS_OK);
        CHECK(used > 0);
    }
    reset();
    CHECK(termage_surface_clear(surface) == TERMAGE_STATUS_OK);
    if (protocol == TERMAGE_PROTOCOL_KITTY_GRAPHICS)
        CHECK(strstr(packet, "a=d,d=I") != NULL || strstr(packet, "a=d,d=i") != NULL);
    else
        CHECK(used == 0);
    CHECK(termage_surface_get_damage(surface, &damage) == TERMAGE_STATUS_OK);
    CHECK(damage.cols == 4 && damage.rows == 3);
    CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    termage_context_destroy(ctx);
    return 0;
}

/* These tests exercise direct graphics independently of the invoking shell. */
static int DirectGraphicsEnvironment(void)
{
#ifdef _WIN32
    return _putenv_s("TERM", "xterm-256color") == 0 && _putenv_s("TMUX", "") == 0
           && _putenv_s("STY", "") == 0;
#else
    return setenv("TERM", "xterm-256color", 1) == 0 && setenv("TMUX", "", 1) == 0
           && setenv("STY", "", 1) == 0;
#endif
}

int main(void)
{
    CHECK(DirectGraphicsEnvironment());
    CHECK(test_raster(TERMAGE_PROTOCOL_SIXEL) == 0);
#ifndef _WIN32
    CHECK(test_raster(TERMAGE_PROTOCOL_ITERM2) == 0);
    CHECK(test_managed(TERMAGE_PROTOCOL_KITTY_GRAPHICS) == 0);
#endif
    CHECK(test_managed(TERMAGE_PROTOCOL_HALFBLOCK) == 0);
    CHECK(test_managed(TERMAGE_PROTOCOL_BLOCKFIT) == 0);
    CHECK(test_managed(TERMAGE_PROTOCOL_DOT_CELL) == 0);
    return 0;
}
