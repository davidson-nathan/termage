#if !defined(_POSIX_C_SOURCE) && !defined(_GNU_SOURCE) && \
    !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE)
#define _XOPEN_SOURCE 700
#endif

#include "core.h"
#include "geometry.h"

#include <stdlib.h>

#include "codec/codec.h"
#include "codec/codec_svg.h"

termage_status termage_context_create(termage_context **context,
                                      const termage_config *config)
{
    Context *ctx;
    termage_status status;

    if (context == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *context = NULL;

    if (config != NULL && (config->write_fn != NULL && config->write_fd >= 0))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    ctx = malloc(sizeof *ctx);

    if (ctx == NULL)
    {
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    status = Context_Init(ctx, config);

    if (status != TERMAGE_STATUS_OK)
    {
        free(ctx);
        return status;
    }

    *context = (termage_context *)ctx;

    return TERMAGE_STATUS_OK;
}

void termage_context_destroy(termage_context *context)
{
    Context *ctx = (Context *)context;

    if (ctx == NULL)
    {
        return;
    }

    Context_Deinit(ctx);
    free(ctx);
}

termage_status termage_context_get_protocol(const termage_context *context,
                                            termage_protocol *protocol)
{
    const Context *ctx = (const Context *)context;

    if (ctx == NULL || protocol == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *protocol = ctx->protocol;

    return TERMAGE_STATUS_OK;
}

termage_status termage_context_get_cell_metrics(
    const termage_context *context, termage_cell_metrics *metrics)
{
    const Context *ctx = (const Context *)context;

    if (ctx == NULL || metrics == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *metrics = ctx->metrics;

    return TERMAGE_STATUS_OK;
}

static termage_status Termage_DecodeImage(Context *context,
                                          const uint8_t *data, size_t size,
                                          ImageFormat format, Image **out)
{
    switch (format)
    {
    case ImageFormat_Png:
        return Png_Decode(context, data, size, out);
    case ImageFormat_Qoi:
        return Qoi_Decode(context, data, size, out);
    case ImageFormat_Jpeg:
        return Jpeg_Decode(context, data, size, out);
    case ImageFormat_Webp:
        return Webp_Decode(context, data, size, out);
    case ImageFormat_Gif:
        return Gif_Decode(context, data, size, out);
    case ImageFormat_Svg:
        return Svg_Decode(context, data, size, out);
    default:
        return TERMAGE_STATUS_DECODE;
    }
}

static termage_status Termage_LoadImageBytes(Context *context,
                                             const uint8_t *data, size_t size,
                                             ImageFormat format, Image **out)
{
    Image *decoded = NULL;
    termage_status status;

    if (out == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Termage_DecodeImage(context, data, size, format, &decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        Image_Destroy(decoded);
        return status;
    }

    status = Image_AttachSourceCopy(decoded, data, size, format);

    if (status != TERMAGE_STATUS_OK)
    {
        Image_Destroy(decoded);
        return status;
    }

    *out = decoded;
    return TERMAGE_STATUS_OK;
}

static void Termage_AttachFileSource(Image *image, uint8_t *data, size_t size,
                                     ImageFormat format, char *pathCopy,
                                     const char *path,
                                     const struct stat *fileStat)
{
    char *absolutePath = NULL;

    if (path != NULL)
    {
        absolutePath = realpath(path, NULL);
    }

    Image_AttachSourceOwned(image, data, size, format, pathCopy);
    Image_AttachSourceFileMetadata(image, absolutePath, fileStat);
}

termage_status termage_image_load(termage_context *context, const void *data,
                                  size_t size, termage_image **image)
{
    ImageFormat format;

    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    format = Codec_Sniff((const uint8_t *)data, size);

    if (format == ImageFormat_Unknown)
    {
        /* A sniffing miss is malformed/unknown image input, not an absent
         * optional feature. Keep UNSUPPORTED for recognized formats whose
         * implementation is intentionally unavailable. */
        return TERMAGE_STATUS_DECODE;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data,
                                  size, format, (Image **)image);
}

termage_status termage_image_load_file(termage_context *context,
                                       const char *path,
                                       termage_image **image)
{
    uint8_t *data = NULL;
    size_t size = 0;
    ImageFormat format;
    Image *decoded = NULL;
    char *pathCopy = NULL;
    struct stat fileStat;
    termage_status status;

    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = File_ReadWithMetadata(path, &data, &size, &fileStat);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    format = Codec_Sniff(data, size);

    if (format == ImageFormat_Unknown)
    {
        free(data);
        return TERMAGE_STATUS_DECODE;
    }

    status = Termage_DecodeImage((Context *)context, data, size, format,
                                 &decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        Image_Destroy(decoded);
        free(data);
        return status;
    }

    pathCopy = Image_DuplicatePath(path);

    if (pathCopy == NULL)
    {
        Image_Destroy(decoded);
        free(data);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    Termage_AttachFileSource(decoded, data, size, format, pathCopy, path,
                             &fileStat);
    *image = (termage_image *)decoded;
    return status;
}

termage_status termage_image_load_png(termage_context *context,
                                      const void *data, size_t size,
                                      termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data,
                                  size, ImageFormat_Png, (Image **)image);
}

termage_status termage_image_load_png_file(termage_context *context,
                                           const char *path,
                                           termage_image **image)
{
    uint8_t *data = NULL;
    size_t size = 0;
    Image *decoded = NULL;
    char *pathCopy = NULL;
    struct stat fileStat;
    termage_status status;

    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = File_ReadWithMetadata(path, &data, &size, &fileStat);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    status = Termage_DecodeImage((Context *)context, data, size,
                                 ImageFormat_Png, &decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        Image_Destroy(decoded);
        free(data);
        return status;
    }

    pathCopy = Image_DuplicatePath(path);

    if (pathCopy == NULL)
    {
        Image_Destroy(decoded);
        free(data);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    Termage_AttachFileSource(decoded, data, size, ImageFormat_Png, pathCopy,
                             path, &fileStat);
    *image = (termage_image *)decoded;
    return status;
}

termage_status termage_image_load_jpeg(termage_context *context,
                                       const void *data, size_t size,
                                       termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data,
                                  size, ImageFormat_Jpeg, (Image **)image);
}

termage_status termage_image_load_webp(termage_context *context,
                                       const void *data, size_t size,
                                       termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data,
                                  size, ImageFormat_Webp, (Image **)image);
}

termage_status termage_image_load_gif(termage_context *context,
                                      const void *data, size_t size,
                                      termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data,
                                  size, ImageFormat_Gif, (Image **)image);
}

termage_status termage_image_create_rgba(termage_context *context,
                                         const uint8_t *rgba,
                                         uint32_t width, uint32_t height,
                                         uint32_t stride,
                                         termage_image **image)
{
    (void)context;
    return Image_CreateRgba((Image **)image, rgba, width, height, stride);
}

termage_status termage_image_get_size(const termage_image *image,
                                      uint32_t *width, uint32_t *height)
{
    const Image *img = (const Image *)image;

    if (img == NULL || width == NULL || height == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *width = img->width;
    *height = img->height;

    return TERMAGE_STATUS_OK;
}

void termage_image_destroy(termage_image *image)
{
    Image_Destroy((Image *)image);
}

termage_status termage_set_origin(termage_context *context, const termage_origin *origin)
{
    Context *ctx = (Context *)context;
    if (ctx == NULL || ctx->rendererSessionActive || ctx->emitBuffer.count != 0U ||
        ctx->writerWrappedPending.count != 0U ||
        (origin != NULL && (origin->col > INT32_MAX || origin->row > INT32_MAX)))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }
    ctx->embedded = origin != NULL;
    ctx->origin = origin != NULL ? *origin : (termage_origin){0};
    return TERMAGE_STATUS_OK;
}

termage_status termage_draw(termage_context *context,
                            const termage_image *image,
                            const termage_placement *placement)
{
    Context *ctx = (Context *)context;
    const Image *img = (const Image *)image;
    const BackendVTable *backend;
    termage_placement defaultPlacement;
    termage_status status;

    if (ctx == NULL || img == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (placement == NULL)
    {
        memset(&defaultPlacement, 0, sizeof defaultPlacement);
        defaultPlacement.preserve_aspect = 1;
        placement = &defaultPlacement;
    }

    status = Context_ResolveBackend(ctx);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    backend = ctx->backend;

    if (backend == NULL || backend->Draw == NULL)
    {
        return TERMAGE_STATUS_UNSUPPORTED;
    }

    if (!(placement->padding.top || placement->padding.right || placement->padding.bottom
          || placement->padding.left))
        return backend->Draw(ctx, img, placement);

    /* Preserve buffered output if placement or encoding fails. */
    size_t start = ctx->emitBuffer.count;
    status = backend->Draw(ctx, img, placement);
    if (status != TERMAGE_STATUS_OK && ctx->emitBuffer.count >= start)
        ctx->emitBuffer.count = start;
    return status;
}

termage_status termage_clear_screen(termage_context *context)
{
    Context *ctx = (Context *)context;
    termage_status status;

    if (ctx == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Context_ResolveBackend(ctx);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    if (ctx->backend == NULL || ctx->backend->ClearScreen == NULL)
    {
        return TERMAGE_STATUS_UNSUPPORTED;
    }

    return ctx->backend->ClearScreen(ctx);
}

termage_status termage_clear_region(termage_context *context, uint32_t col,
                                    uint32_t row, uint32_t cols,
                                    uint32_t rows)
{
    Context *ctx = (Context *)context;
    termage_status status;

    if (ctx == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Context_ResolveBackend(ctx);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    if (ctx->backend == NULL || ctx->backend->ClearRegion == NULL)
    {
        return TERMAGE_STATUS_UNSUPPORTED;
    }

    return ctx->backend->ClearRegion(ctx, col, row, cols, rows);
}

termage_status termage_flush(termage_context *context)
{
    return Context_Flush((Context *)context);
}

termage_status termage_animation_create(termage_context *context,
                                        termage_animation **animation)
{
    return Animation_Create((Context *)context, (Animation **)animation);
}

void termage_animation_destroy(termage_animation *animation)
{
    Animation_Destroy((Animation *)animation);
}

termage_status termage_animation_feed_frame(termage_animation *animation,
                                            const uint8_t *rgba,
                                            uint32_t width, uint32_t height,
                                            uint32_t stride, uint32_t delay_ms)
{
    return Animation_FeedFrame((Animation *)animation, rgba, width, height,
                               stride, delay_ms);
}

termage_status termage_animation_push_frame_copy(
    termage_animation *animation, const termage_frame_view *view,
    uint64_t pts_ns, uint64_t duration_ns)
{
    return Animation_PushFrameCopy((Animation *)animation, view, pts_ns,
                                   duration_ns);
}

termage_status termage_animation_push_frame_ref(termage_animation *animation,
                                                termage_frame_ref *owned_ref)
{
    return Animation_PushFrameRef((Animation *)animation, owned_ref);
}

termage_status termage_animation_set_source(
    termage_animation *animation, const termage_frame_source_ops *ops,
    void *userdata)
{
    return Animation_SetSource((Animation *)animation, ops, userdata);
}

termage_status termage_animation_end_stream(termage_animation *animation)
{
    return Animation_EndStream((Animation *)animation);
}

termage_status termage_animation_set_options(
    termage_animation *animation, const termage_animation_options *options)
{
    return Animation_SetOptions((Animation *)animation, options);
}

termage_status termage_animation_set_loop(termage_animation *animation,
                                          uint32_t loop_count)
{
    return Animation_SetLoop((Animation *)animation, loop_count);
}

termage_status termage_animation_load_gif(termage_context *context,
                                          const void *data, size_t size,
                                          termage_animation **animation)
{
    Animation *decoded = NULL;
    termage_status status;

    if (animation == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Gif_DecodeAnimation((Context *)context, (const uint8_t *)data,
                                 size, &decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    status = Animation_AttachSourceCopy(decoded, (const uint8_t *)data, size,
                                        ImageFormat_Gif);

    if (status != TERMAGE_STATUS_OK)
    {
        Animation_Destroy(decoded);
        return status;
    }

    *animation = (termage_animation *)decoded;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_load_webp(termage_context *context,
                                           const void *data, size_t size,
                                           termage_animation **animation)
{
    return Webp_DecodeAnimation((Context *)context, (const uint8_t *)data, size,
                                (Animation **)animation);
}

termage_status termage_animation_get_frame_count(
    const termage_animation *animation, uint32_t *count)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || count == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *count = anim->frameCount;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_size(const termage_animation *animation,
                                          uint32_t *width, uint32_t *height)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || width == NULL || height == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *width = anim->width;
    *height = anim->height;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_frame_delay(
    const termage_animation *animation, uint32_t index, uint32_t *delay_ms)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || delay_ms == NULL || index >= anim->frameCount)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *delay_ms = anim->frames[index].delayMs;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_frame_pixels(
    const termage_animation *animation, uint32_t index, const uint8_t **rgba,
    uint32_t *stride)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || rgba == NULL || stride == NULL ||
        index >= anim->frameCount)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *rgba = anim->frames[index].pixels;
    *stride = anim->width * 4U;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_play(termage_animation *animation,
                                      const termage_placement *placement,
                                      uint64_t now_ms, uint64_t *next_due_ms)
{
    return Animation_Play((Animation *)animation, placement, now_ms,
                          next_due_ms);
}

termage_status termage_animation_tick(termage_animation *animation,
                                      uint64_t now_ms, uint64_t *next_due_ms)
{
    return Animation_Tick((Animation *)animation, now_ms, next_due_ms);
}

termage_status termage_animation_stop(termage_animation *animation)
{
    return Animation_Stop((Animation *)animation);
}

/* A surface shares the parent's sink and Kitty ID sequence, never its
 * encoder scratch, previous cell grid, cursor or animation state. */
struct termage_surface
{
    Context *ctx;
    termage_placement placement;
    termage_animation *stream;
    uint32_t width, height;
    uint64_t step, frames;
    bool visible;
};

termage_status termage_surface_protect(termage_surface *s, uint32_t col, uint32_t row,
                                        uint32_t cols, uint32_t rows)
{
    Context *ctx;
    if (s == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    ctx = s->ctx;
    if (ctx->protocol != TERMAGE_PROTOCOL_BLOCKFIT && ctx->protocol != TERMAGE_PROTOCOL_HALFBLOCK &&
        ctx->protocol != TERMAGE_PROTOCOL_DOT_CELL)
        return TERMAGE_STATUS_UNSUPPORTED;
    ctx->popupCol = col;
    ctx->popupRow = row;
    ctx->popupCols = cols;
    ctx->popupRows = rows;
    ctx->halfblockPreviousValid = false;
    ctx->blockfitPreviousValid = false;
    return TERMAGE_STATUS_OK;
}

static termage_status Surface_Erase(termage_surface *s)
{
    Context *ctx = s->ctx;
    uint32_t first = ctx->origin.col + 1U;
    uint32_t end = first + s->placement.cols;
    if (ctx->popupCols == 0U || ctx->popupRows == 0U)
        return termage_clear_region((termage_context *)ctx, first, ctx->origin.row + 1U,
                                    s->placement.cols, s->placement.rows);
    for (uint32_t i = 0U; i < s->placement.rows; ++i)
    {
        uint32_t row = ctx->origin.row + i + 1U;
        uint32_t col = first;
        while (col < end)
        {
            uint32_t start = col;
            while (col < end && !Context_Protected(ctx, col, row))
                col++;
            if (col > start)
            {
                termage_status status = termage_clear_region((termage_context *)ctx, start, row,
                                                             col - start, 1U);
                if (status != TERMAGE_STATUS_OK)
                    return status;
            }
            while (col < end && Context_Protected(ctx, col, row))
                col++;
        }
    }
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_clear(termage_surface *s)
{
    termage_status status = TERMAGE_STATUS_OK;
    if (s == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (s->stream != NULL)
    {
        status = termage_animation_stop(s->stream);
        termage_animation_destroy(s->stream);
        s->stream = NULL;
        s->step = 0U;
    }
    /* Kitty stop deletes only this renderer's IDs. Never erase text behind it. */
    if (s->visible && s->ctx->protocol != TERMAGE_PROTOCOL_KITTY_GRAPHICS)
    {
        termage_status clear = Surface_Erase(s);
        if (clear == TERMAGE_STATUS_OK)
            clear = Writer_FlushSession(s->ctx);
        if (status == TERMAGE_STATUS_OK)
            status = clear;
    }
    if (status == TERMAGE_STATUS_OK)
        s->visible = false;
    return status;
}

termage_status termage_surface_configure(termage_surface *s, const termage_origin *o,
                                         const termage_placement *p)
{
    termage_status status;
    if (s == NULL || o == NULL || p == NULL || p->cols == 0U || p->rows == 0U
        || (uint64_t)o->col + p->cols > INT32_MAX || (uint64_t)o->row + p->rows > INT32_MAX
        || (uint64_t)p->cols * p->rows > TERMAGE_MAX_IMAGE_PIXELS || p->halign < -1 || p->halign > 1
        || p->valign < -1 || p->valign > 1)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    termage_placement checked = *p;
    termage_origin checkedOrigin = *o;
    status = Place_Inner(&checked, &checkedOrigin);
    if (status != TERMAGE_STATUS_OK)
        return status;
    status = termage_surface_clear(s);
    if (status != TERMAGE_STATUS_OK)
        return status;
    s->placement = *p;
    return termage_set_origin((termage_context *)s->ctx, o);
}

termage_status termage_surface_create(termage_context *parent, const termage_origin *o,
                                      const termage_placement *p, termage_surface **out)
{
    Context *src = (Context *)parent;
    termage_context *child = NULL;
    termage_surface *s;
    Context *ctx;
    termage_config cfg = {0};
    termage_status status;
    if (out == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    *out = NULL;
    if (src == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    status = Context_ResolveBackend(src);
    if (status != TERMAGE_STATUS_OK)
        return status;
    cfg.write_fd = src->writeFd;
    cfg.write_fn = src->writeFn;
    cfg.write_user_data = src->writeUserData;
    cfg.protocol_override = (int)src->protocol;
    cfg.color_depth_hint = src->colorDepthHint;
    cfg.background_rgba = src->backgroundRgba;
    cfg.sixel_dither = src->sixelDither;
    cfg.cell_resolution = src->cellResolution;
    cfg.cell_dither = src->cellDither;
    cfg.blockfit_grid = src->blockfitGrid;
    cfg.blockfit_glyphs = src->blockfitGlyphs;
    status = termage_context_create(&child, &cfg);
    if (status != TERMAGE_STATUS_OK)
        return status;
    ctx = (Context *)child;
    ctx->idOwner = src;
    ctx->metrics = src->metrics;
    ctx->metricsExact = src->metricsExact;
    ctx->windowPixelWidth = src->windowPixelWidth;
    ctx->windowPixelHeight = src->windowPixelHeight;
    ctx->windowGridCols = src->windowGridCols;
    ctx->windowGridRows = src->windowGridRows;
    ctx->windowGeometryExact = src->windowGeometryExact;
    ctx->tmuxWrap = src->tmuxWrap;
    ctx->capabilities = src->capabilities;
    /* A caller-paced surface replaces complete roots, even on terminals
     * that can independently play finite animations. */
    ctx->capabilities.kittyGraphicsAnimation = false;
    s = calloc(1U, sizeof *s);
    if (s == NULL)
    {
        termage_context_destroy(child);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    s->ctx = ctx;
    status = termage_surface_configure(s, o, p);
    if (status != TERMAGE_STATUS_OK)
    {
        (void)termage_surface_destroy(s);
        return status;
    }
    *out = s;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_present(termage_surface *s, const termage_frame_view *view)
{
    termage_frame_ref ref = TERMAGE_FRAME_REF_INIT;
    termage_status status;
    size_t span;
    if (s == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    /* A malformed size change must not tear down the displayed picture. */
    status = Animation_ValidateView(view, &span);
    if (status != TERMAGE_STATUS_OK)
        return status;
    if (s->stream != NULL && (view->width != s->width || view->height != s->height))
    {
        status = termage_surface_clear(s);
        if (status != TERMAGE_STATUS_OK)
            return status;
    }
    if (s->stream == NULL)
    {
        status = termage_animation_create((termage_context *)s->ctx, &s->stream);
        if (status != TERMAGE_STATUS_OK)
            return status;
        s->width = view->width;
        s->height = view->height;
    }
    /* One logical millisecond per submission. No wall clock, sleeps, or
     * pending frame after return. Reuse the prepared streaming backends. */
    ref.view = *view;
    ref.view.pts_ns = s->step * 1000000ULL;
    ref.view.duration_ns = 1000000ULL;
    status = termage_animation_push_frame_ref(s->stream, &ref);
    if (status != TERMAGE_STATUS_OK)
        return status;
    s->visible = true;
    status = s->step == 0U ? termage_animation_play(s->stream, &s->placement, 0U, NULL)
                           : termage_animation_tick(s->stream, s->step, NULL);
    if (status != TERMAGE_STATUS_OK || ((Animation *)s->stream)->streamQueueCount != 0U
        || ((Animation *)s->stream)->streamCurrent != NULL)
    {
        (void)termage_surface_clear(s);
        return status == TERMAGE_STATUS_OK ? TERMAGE_STATUS_IO : status;
    }
    s->step++;
    s->frames++;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_draw(termage_surface *s, const termage_image *image)
{
    const Image *img = (const Image *)image;
    termage_frame_view view = TERMAGE_FRAME_VIEW_INIT;
    if (img == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    view.planes[0] = img->pixels;
    view.width = img->width;
    view.height = img->height;
    view.strides[0] = (ptrdiff_t)img->stride;
    view.plane_count = 1U;
    view.format = TERMAGE_PIXFMT_RGBA32;
    return termage_surface_present(s, &view);
}

termage_status termage_surface_get_stats(const termage_surface *s, termage_surface_stats *out)
{
    if (s == NULL || out == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    out->frames = s->frames;
    out->bytes_written = s->ctx->writerBytesWritten;
    out->write_ns = s->ctx->writerWriteDurationNs;
    out->packets = s->ctx->writerPacketCount;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_destroy(termage_surface *s)
{
    termage_status status;
    if (s == NULL)
        return TERMAGE_STATUS_OK;
    status = termage_surface_clear(s);
    termage_context_destroy((termage_context *)s->ctx);
    free(s);
    return status;
}
