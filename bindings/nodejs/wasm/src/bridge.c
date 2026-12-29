#include "termage.h"
#include <emscripten.h>
#include <stdlib.h>
#include <string.h>

/* The host callback receives a copy, so it may retain the bytes after returning. */
EM_JS(int, host_write, (uintptr_t id, const void *data, size_t size), {
    return Module['onTermageWrite'](id, HEAPU8.slice(data, data + size));
});

typedef struct tm_context {
    termage_context *value;
} tm_context;

static int bridge_write(void *user, const void *data, size_t size)
{
    return host_write((uintptr_t)user, data, size);
}

termage_status tm_context_create(int protocol, int color_depth, tm_context **out)
{
    tm_context *ctx;
    termage_config config;
    termage_status status;
    if (!out) return TERMAGE_STATUS_INVALID_ARGUMENT;
    *out = NULL;
    ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return TERMAGE_STATUS_OUT_OF_MEMORY;
    memset(&config, 0, sizeof(config));
    config.write_fd = -1;
    config.write_fn = bridge_write;
    config.write_user_data = ctx;
    config.protocol_override = protocol;
    config.color_depth_hint = color_depth;
    status = termage_context_create(&ctx->value, &config);
    if (status != TERMAGE_STATUS_OK) { free(ctx); return status; }
    *out = ctx;
    return TERMAGE_STATUS_OK;
}

termage_context *tm_context_value(tm_context *ctx) { return ctx->value; }
void tm_context_destroy(tm_context *ctx)
{
    if (!ctx) return;
    termage_context_destroy(ctx->value);
    free(ctx);
}

/* Placement fields are passed as a fixed-width array from JavaScript. */
static const termage_placement *placement(const int32_t *p, termage_placement *out)
{
    if (!p) return NULL;
    memset(out, 0, sizeof(*out));
    out->cols = (uint32_t)p[0]; out->rows = (uint32_t)p[1];
    out->preserve_aspect = p[2]; out->halign = p[3]; out->valign = p[4];
    out->offset_x_px = (uint32_t)p[5]; out->offset_y_px = (uint32_t)p[6];
    out->layer.plane = (termage_layer_plane)p[7]; out->layer.order = (uint32_t)p[8];
    out->padding.top = (uint32_t)p[9]; out->padding.right = (uint32_t)p[10];
    out->padding.bottom = (uint32_t)p[11]; out->padding.left = (uint32_t)p[12];
    return out;
}

termage_status tm_draw(termage_context *ctx, const termage_image *image, const int32_t *p)
{
    termage_placement value;
    return termage_draw(ctx, image, placement(p, &value));
}

termage_status tm_origin(termage_context *ctx, const int32_t *p)
{
    termage_origin origin;
    if (!p) return termage_set_origin(ctx, NULL);
    origin.col = (uint32_t)p[0]; origin.row = (uint32_t)p[1];
    origin.preserve_cursor = p[2]; origin.synchronized_output = p[3];
    return termage_set_origin(ctx, &origin);
}

termage_status tm_animation_play(termage_animation *anim, const int32_t *p,
                                 uint64_t now, uint64_t *due)
{
    termage_placement value;
    return termage_animation_play(anim, placement(p, &value), now, due);
}

termage_status tm_animation_push(termage_animation *anim, const uint8_t *pixels,
                                 uint32_t width, uint32_t height, uint32_t stride,
                                 uint64_t pts, uint64_t duration)
{
    termage_frame_view view;
    memset(&view, 0, sizeof(view));
    view.struct_size = sizeof(view); view.version = TERMAGE_FRAME_VIEW_VERSION;
    view.planes[0] = pixels; view.strides[0] = stride;
    view.width = width; view.height = height; view.plane_count = 1;
    view.format = TERMAGE_PIXFMT_RGBA32;
    view.pts_ns = pts; view.duration_ns = duration;
    return termage_animation_push_frame_copy(anim, &view, pts, duration);
}
