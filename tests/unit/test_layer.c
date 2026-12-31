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

static int capture(void *arg, const void *data, size_t size)
{
    (void)arg;
    (void)data;
    (void)size;
    return 0;
}

static int open_context(termage_protocol protocol, termage_context **out)
{
    termage_config cfg = {.write_fd = -1,
                          .write_fn = capture,
                          .write_user_data = NULL,
                          .protocol_override = (int)protocol};
    return termage_context_create(out, &cfg) == TERMAGE_STATUS_OK;
}

static int TestCaps(void)
{
    static const termage_protocol cell_protocols[] = {
        TERMAGE_PROTOCOL_BLOCKFIT,
        TERMAGE_PROTOCOL_HALFBLOCK,
        TERMAGE_PROTOCOL_DOT_CELL,
    };
    uint32_t caps = 0U;
    termage_context *ctx = NULL;

    CHECK(termage_context_get_layer_caps(NULL, &caps) == TERMAGE_STATUS_INVALID_ARGUMENT);

#ifndef _WIN32
    CHECK(open_context(TERMAGE_PROTOCOL_KITTY_GRAPHICS, &ctx));
    CHECK(termage_context_get_layer_caps(ctx, &caps) == TERMAGE_STATUS_OK);
    CHECK((caps & TERMAGE_LAYER_CAP_BEHIND_TEXT) != 0U);
    CHECK((caps & TERMAGE_LAYER_CAP_BEHIND_BACKGROUND) != 0U);
    CHECK((caps & TERMAGE_LAYER_CAP_IMAGE_STACKING) != 0U);
    CHECK((caps & TERMAGE_LAYER_CAP_CELL_OCCLUSION) == 0U);
    termage_context_destroy(ctx);
#endif

    for (size_t i = 0U; i < sizeof cell_protocols / sizeof cell_protocols[0]; ++i)
    {
        CHECK(open_context(cell_protocols[i], &ctx));
        CHECK(termage_context_get_layer_caps(ctx, &caps) == TERMAGE_STATUS_OK);
        CHECK((caps & TERMAGE_LAYER_CAP_CELL_OCCLUSION) != 0U);
        CHECK((caps & TERMAGE_LAYER_CAP_BEHIND_TEXT) == 0U);
        termage_context_destroy(ctx);
    }

    CHECK(open_context(TERMAGE_PROTOCOL_SIXEL, &ctx));
    CHECK(termage_context_get_layer_caps(ctx, &caps) == TERMAGE_STATUS_OK);
    CHECK(caps == TERMAGE_LAYER_CAP_RASTER_OCCLUSION);
    termage_context_destroy(ctx);

    return 0;
}

static int TestLayerValidation(void)
{
    termage_origin origin = {.col = 0, .row = 0};
    termage_placement placement = {.cols = 4, .rows = 2};
    termage_surface *surface = NULL;
    termage_context *ctx = NULL;
    /* An out-of-range plane must be rejected by the layer setter. */
    termage_layer bad = {(termage_layer_plane)7, 0U};

    CHECK(open_context(TERMAGE_PROTOCOL_HALFBLOCK, &ctx));
    CHECK(termage_surface_create(ctx, &origin, &placement, &surface) == TERMAGE_STATUS_OK);
    CHECK(termage_surface_set_layer(NULL, bad) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_surface_set_layer(surface, bad) == TERMAGE_STATUS_INVALID_ARGUMENT);
    CHECK(termage_surface_set_layer(surface, (termage_layer){TERMAGE_LAYER_BEHIND_TEXT, 4U})
          == TERMAGE_STATUS_OK);
    CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    termage_context_destroy(ctx);
    return 0;
}

static int TestCellOcclusions(void)
{
    static const termage_protocol cell_protocols[] = {
        TERMAGE_PROTOCOL_BLOCKFIT,
        TERMAGE_PROTOCOL_HALFBLOCK,
        TERMAGE_PROTOCOL_DOT_CELL,
    };
    termage_origin origin = {.col = 4, .row = 2};
    termage_rect popup = {.col = 4, .row = 2, .cols = 2, .rows = 1};
    termage_rect overflow = {.col = 0xFFFFFFFFU, .row = 0, .cols = 2, .rows = 1};
    termage_surface *surface = NULL;
    termage_context *ctx = NULL;

    for (size_t i = 0U; i < sizeof cell_protocols / sizeof cell_protocols[0]; ++i)
    {
        termage_placement placement = {.cols = 6, .rows = 3};

        CHECK(open_context(cell_protocols[i], &ctx));
        CHECK(termage_surface_create(ctx, &origin, &placement, &surface) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, NULL, 0U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &overflow, 1U)
              == TERMAGE_STATUS_INVALID_ARGUMENT);
        CHECK(termage_surface_set_occlusions(surface, &popup, (size_t)300)
              == TERMAGE_STATUS_INVALID_ARGUMENT);
        CHECK(termage_surface_set_occlusions(NULL, &popup, 1U) == TERMAGE_STATUS_INVALID_ARGUMENT);
        CHECK(termage_surface_set_occlusions(surface, NULL, 0U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
        termage_context_destroy(ctx);
    }

    return 0;
}

static int TestKittyOcclusions(void)
{
    termage_origin origin = {.col = 4, .row = 2};
    termage_rect popup = {.col = 4, .row = 2, .cols = 2, .rows = 1};
    termage_surface *surface = NULL;
    termage_context *ctx = NULL;

    CHECK(open_context(TERMAGE_PROTOCOL_KITTY_GRAPHICS, &ctx));

    {
        termage_placement placement = {
            .cols = 6, .rows = 3, .layer = {TERMAGE_LAYER_ABOVE_TEXT, 0U}};
        CHECK(termage_surface_create(ctx, &origin, &placement, &surface) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_UNSUPPORTED);
        CHECK(termage_surface_set_occlusions(surface, NULL, 0U) == TERMAGE_STATUS_OK);
        CHECK(
            termage_surface_set_layer(surface, (termage_layer){TERMAGE_LAYER_BEHIND_BACKGROUND, 0U})
            == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    }

    {
        termage_placement placement = {
            .cols = 6, .rows = 3, .layer = {TERMAGE_LAYER_BEHIND_BACKGROUND, 0U}};
        CHECK(termage_surface_create(ctx, &origin, &placement, &surface) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    }

    termage_context_destroy(ctx);

    CHECK(open_context(TERMAGE_PROTOCOL_ITERM2, &ctx));
    {
        termage_placement placement = {.cols = 6, .rows = 3};
        CHECK(termage_surface_create(ctx, &origin, &placement, &surface) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_set_occlusions(surface, &popup, 1U) == TERMAGE_STATUS_UNSUPPORTED);
        CHECK(termage_surface_set_occlusions(surface, NULL, 0U) == TERMAGE_STATUS_OK);
        CHECK(termage_surface_destroy(surface) == TERMAGE_STATUS_OK);
    }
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
    CHECK(TestCaps() == 0);
    CHECK(TestLayerValidation() == 0);
    CHECK(TestCellOcclusions() == 0);
#ifndef _WIN32
    CHECK(TestKittyOcclusions() == 0);
#else
    if (0) CHECK(TestKittyOcclusions() == 0);
#endif
    return 0;
}
