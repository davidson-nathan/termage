#include "core.h"
#include "geometry.h"

#include <stdlib.h>

#include "codec/codec.h"
#include "codec/codec_svg.h"

termage_status termage_context_create(termage_context **context, const termage_config *config)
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

termage_status termage_context_get_cell_metrics(const termage_context *context,
                                                termage_cell_metrics *metrics)
{
    const Context *ctx = (const Context *)context;

    if (ctx == NULL || metrics == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *metrics = ctx->metrics;

    return TERMAGE_STATUS_OK;
}

termage_status termage_context_get_layer_caps(const termage_context *context, uint32_t *caps)
{
    const Context *ctx = (const Context *)context;
    uint32_t value = 0U;

    if (ctx == NULL || caps == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (ctx->backend != NULL)
    {
        switch (ctx->protocol)
        {
        case TERMAGE_PROTOCOL_KITTY_GRAPHICS:
            if (Context_HasDirectGraphics(ctx))
            {
                value = TERMAGE_LAYER_CAP_BEHIND_TEXT | TERMAGE_LAYER_CAP_IMAGE_STACKING
                        | TERMAGE_LAYER_CAP_BEHIND_BACKGROUND;
            }
            break;
        case TERMAGE_PROTOCOL_BLOCKFIT:
        case TERMAGE_PROTOCOL_HALFBLOCK:
        case TERMAGE_PROTOCOL_DOT_CELL:
            value = TERMAGE_LAYER_CAP_CELL_OCCLUSION;
            break;
        case TERMAGE_PROTOCOL_SIXEL:
            if (Context_HasDirectGraphics(ctx))
                value = TERMAGE_LAYER_CAP_RASTER_OCCLUSION;
            break;
        default:
            value = TERMAGE_LAYER_CAP_NONE;
            break;
        }
    }

    *caps = value;

    return TERMAGE_STATUS_OK;
}

static termage_status Termage_DecodeImage(Context *context, const uint8_t *data, size_t size,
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

static termage_status Termage_LoadImageBytes(Context *context, const uint8_t *data, size_t size,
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

static void Termage_AttachFileSource(Image *image, uint8_t *data, size_t size, ImageFormat format,
                                     char *pathCopy, const char *path, const PlatformFileStamp *fileStat)
{
    char *absolutePath = NULL;

    if (path != NULL)
    {
        absolutePath = Platform_CanonicalPath(path);
    }

    Image_AttachSourceOwned(image, data, size, format, pathCopy);
    Image_AttachSourceFileMetadata(image, absolutePath, fileStat);
}

termage_status termage_image_load(termage_context *context, const void *data, size_t size,
                                  termage_image **image)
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

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data, size, format,
                                  (Image **)image);
}

termage_status termage_image_load_file(termage_context *context, const char *path,
                                       termage_image **image)
{
    uint8_t *data = NULL;
    size_t size = 0;
    ImageFormat format;
    Image *decoded = NULL;
    char *pathCopy = NULL;
    PlatformFileStamp fileStat;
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

    status = Termage_DecodeImage((Context *)context, data, size, format, &decoded);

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

    Termage_AttachFileSource(decoded, data, size, format, pathCopy, path, &fileStat);
    *image = (termage_image *)decoded;
    return status;
}

termage_status termage_image_load_png(termage_context *context, const void *data, size_t size,
                                      termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data, size, ImageFormat_Png,
                                  (Image **)image);
}

termage_status termage_image_load_png_file(termage_context *context, const char *path,
                                           termage_image **image)
{
    uint8_t *data = NULL;
    size_t size = 0;
    Image *decoded = NULL;
    char *pathCopy = NULL;
    PlatformFileStamp fileStat;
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

    status = Termage_DecodeImage((Context *)context, data, size, ImageFormat_Png, &decoded);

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

    Termage_AttachFileSource(decoded, data, size, ImageFormat_Png, pathCopy, path, &fileStat);
    *image = (termage_image *)decoded;
    return status;
}

termage_status termage_image_load_jpeg(termage_context *context, const void *data, size_t size,
                                       termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data, size, ImageFormat_Jpeg,
                                  (Image **)image);
}

termage_status termage_image_load_webp(termage_context *context, const void *data, size_t size,
                                       termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data, size, ImageFormat_Webp,
                                  (Image **)image);
}

termage_status termage_image_load_gif(termage_context *context, const void *data, size_t size,
                                      termage_image **image)
{
    if (image == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    return Termage_LoadImageBytes((Context *)context, (const uint8_t *)data, size, ImageFormat_Gif,
                                  (Image **)image);
}

termage_status termage_image_create_rgba(termage_context *context, const uint8_t *rgba,
                                         uint32_t width, uint32_t height, uint32_t stride,
                                         termage_image **image)
{
    (void)context;
    return Image_CreateRgba((Image **)image, rgba, width, height, stride);
}

termage_status termage_image_get_size(const termage_image *image, uint32_t *width, uint32_t *height)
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

static termage_status Termage_SetProtocolSelection(Context *ctx, termage_protocol protocol)
{
    if (ctx == NULL || ctx->rendererSessionActive || ctx->probeActive
        || ctx->emitBuffer.count != 0U || ctx->writerWrappedPending.count != 0U
        || ctx->kittyGraphicsLiveCount != 0U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;

    ctx->protocolOverride = 0;
    ctx->protocolPreferredSet = protocol != TERMAGE_PROTOCOL_NONE;
    ctx->protocolPreferred = protocol;
    ctx->protocol = TERMAGE_PROTOCOL_NONE;
    ctx->protocolResolved = false;
    ctx->backend = Backend_Get(TERMAGE_PROTOCOL_NONE);
    ctx->capabilities = ctx->backend->capabilities;
    return TERMAGE_STATUS_OK;
}

termage_status termage_set_protocol_auto(termage_context *context)
{
    return Termage_SetProtocolSelection((Context *)context, TERMAGE_PROTOCOL_NONE);
}

termage_status termage_set_protocol_preferred(termage_context *context, termage_protocol protocol)
{
    if (protocol <= TERMAGE_PROTOCOL_NONE || protocol > TERMAGE_PROTOCOL_DOT_CELL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    return Termage_SetProtocolSelection((Context *)context, protocol);
}

termage_status termage_set_origin(termage_context *context, const termage_origin *origin)
{
    Context *ctx = (Context *)context;
    if (ctx == NULL || ctx->rendererSessionActive || ctx->emitBuffer.count != 0U
        || ctx->writerWrappedPending.count != 0U
        || (origin != NULL && (origin->col > INT32_MAX || origin->row > INT32_MAX)))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }
    ctx->embedded = origin != NULL;
    ctx->origin = origin != NULL ? *origin : (termage_origin){0};
    return TERMAGE_STATUS_OK;
}

termage_status termage_draw(termage_context *context, const termage_image *image,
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

    if (!Termage_LayerValid(placement->layer))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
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

termage_status termage_clear_region(termage_context *context, uint32_t col, uint32_t row,
                                    uint32_t cols, uint32_t rows)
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

termage_status termage_animation_create(termage_context *context, termage_animation **animation)
{
    Animation *created = NULL;
    termage_status status;

    if (animation == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;

    /* The public and internal handle types are distinct. Writing through an
     * Animation ** cast violates strict aliasing when the caller reads its
     * termage_animation * (including the surface's stream member). */
    status = Animation_Create((Context *)context, &created);
    *animation = (termage_animation *)created;
    return status;
}

void termage_animation_destroy(termage_animation *animation)
{
    Animation_Destroy((Animation *)animation);
}

termage_status termage_animation_feed_frame(termage_animation *animation, const uint8_t *rgba,
                                            uint32_t width, uint32_t height, uint32_t stride,
                                            uint32_t delay_ms)
{
    return Animation_FeedFrame((Animation *)animation, rgba, width, height, stride, delay_ms);
}

termage_status termage_animation_push_frame_copy(termage_animation *animation,
                                                 const termage_frame_view *view, uint64_t pts_ns,
                                                 uint64_t duration_ns)
{
    return Animation_PushFrameCopy((Animation *)animation, view, pts_ns, duration_ns);
}

termage_status termage_animation_push_frame_ref(termage_animation *animation,
                                                termage_frame_ref *owned_ref)
{
    return Animation_PushFrameRef((Animation *)animation, owned_ref);
}

termage_status termage_animation_set_source(termage_animation *animation,
                                            const termage_frame_source_ops *ops, void *userdata)
{
    return Animation_SetSource((Animation *)animation, ops, userdata);
}

termage_status termage_animation_end_stream(termage_animation *animation)
{
    return Animation_EndStream((Animation *)animation);
}

termage_status termage_animation_set_options(termage_animation *animation,
                                             const termage_animation_options *options)
{
    return Animation_SetOptions((Animation *)animation, options);
}

termage_status termage_animation_set_loop(termage_animation *animation, uint32_t loop_count)
{
    return Animation_SetLoop((Animation *)animation, loop_count);
}

termage_status termage_animation_load_gif(termage_context *context, const void *data, size_t size,
                                          termage_animation **animation)
{
    Animation *decoded = NULL;
    termage_status status;

    if (animation == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Gif_DecodeAnimation((Context *)context, (const uint8_t *)data, size, &decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    status = Animation_AttachSourceCopy(decoded, (const uint8_t *)data, size, ImageFormat_Gif);

    if (status != TERMAGE_STATUS_OK)
    {
        Animation_Destroy(decoded);
        return status;
    }

    *animation = (termage_animation *)decoded;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_load_webp(termage_context *context, const void *data, size_t size,
                                           termage_animation **animation)
{
    Animation *decoded = NULL;
    termage_status status;

    if (animation == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Webp_DecodeAnimation((Context *)context, (const uint8_t *)data, size,
                                  (Animation **)&decoded);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    status = Animation_AttachSourceCopy(decoded, (const uint8_t *)data, size, ImageFormat_Webp);

    if (status != TERMAGE_STATUS_OK)
    {
        Animation_Destroy(decoded);
        return status;
    }

    *animation = (termage_animation *)decoded;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_frame_count(const termage_animation *animation,
                                                 uint32_t *count)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || count == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *count = anim->frameCount;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_size(const termage_animation *animation, uint32_t *width,
                                          uint32_t *height)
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

termage_status termage_animation_get_frame_delay(const termage_animation *animation, uint32_t index,
                                                 uint32_t *delay_ms)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || delay_ms == NULL || index >= anim->frameCount)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *delay_ms = anim->frames[index].delayMs;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_get_frame_pixels(const termage_animation *animation,
                                                  uint32_t index, const uint8_t **rgba,
                                                  uint32_t *stride)
{
    const Animation *anim = (const Animation *)animation;

    if (anim == NULL || rgba == NULL || stride == NULL || index >= anim->frameCount)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    *rgba = anim->frames[index].pixels;
    *stride = anim->width * 4U;
    return TERMAGE_STATUS_OK;
}

termage_status termage_animation_play(termage_animation *animation,
                                      const termage_placement *placement, uint64_t now_ms,
                                      uint64_t *next_due_ms)
{
    if (placement != NULL && !Termage_LayerValid(placement->layer))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }
    return Animation_Play((Animation *)animation, placement, now_ms, next_due_ms);
}

termage_status termage_animation_tick(termage_animation *animation, uint64_t now_ms,
                                      uint64_t *next_due_ms)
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
    bool layerChanged;
    uint64_t generation;
    termage_rect damage;
};

/* Damage is deliberately conservative. It includes padding and fitted-image
 * gaps so callers can restore their own content without tracking encoder math. */
static void Surface_AddDamage(termage_surface *s, termage_rect r)
{
    uint32_t right, bottom;
    if (r.cols == 0U || r.rows == 0U)
        return;
    if (s->damage.cols == 0U || s->damage.rows == 0U)
    {
        s->damage = r;
        return;
    }
    right = r.col + r.cols > s->damage.col + s->damage.cols
                ? r.col + r.cols : s->damage.col + s->damage.cols;
    bottom = r.row + r.rows > s->damage.row + s->damage.rows
                 ? r.row + r.rows : s->damage.row + s->damage.rows;
    if (r.col < s->damage.col)
        s->damage.col = r.col;
    if (r.row < s->damage.row)
        s->damage.row = r.row;
    s->damage.cols = right - s->damage.col;
    s->damage.rows = bottom - s->damage.row;
}

static termage_rect Surface_Bounds(const termage_surface *s)
{
    return (termage_rect){s->ctx->origin.col, s->ctx->origin.row,
                          s->placement.cols, s->placement.rows};
}

termage_status termage_surface_get_generation(const termage_surface *s, uint64_t *generation)
{
    if (s == NULL || generation == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    *generation = s->generation;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_get_caps(const termage_surface *s, uint32_t *caps)
{
    if (s == NULL || caps == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    *caps = 0U;
    if (s->ctx->surfaceFlags & TERMAGE_SURFACE_HOST_MANAGED)
        *caps |= TERMAGE_SURFACE_CAP_HOST_MANAGED;
    if (s->ctx->surfaceFlags & TERMAGE_SURFACE_RASTER_CLIP)
        *caps |= TERMAGE_SURFACE_CAP_RASTER_CLIP;
    if (s->ctx->surfaceFlags & TERMAGE_SURFACE_EXPERIMENTAL_ITERM2)
        *caps |= TERMAGE_SURFACE_CAP_EXPERIMENTAL;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_get_damage(const termage_surface *s, termage_rect *damage)
{
    if (s == NULL || damage == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    *damage = s->damage;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_ack_damage(termage_surface *s)
{
    if (s == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    s->damage = (termage_rect){0};
    return TERMAGE_STATUS_OK;
}

static bool OcclusionList_Matches(const OcclusionList *list, const termage_rect *rects,
                                  size_t count)
{
    const termage_rect *current =
        list->count <= TERMAGE_INLINE_OCCLUSIONS ? list->inlineRects : list->heapRects;
    size_t i;
    size_t kept = 0U;

    for (i = 0U; i < count; ++i)
    {
        if (rects[i].cols == 0U || rects[i].rows == 0U)
            continue;
        if (kept >= list->count || current[kept].col != rects[i].col
            || current[kept].row != rects[i].row || current[kept].cols != rects[i].cols
            || current[kept].rows != rects[i].rows)
            return false;
        kept++;
    }

    return kept == list->count;
}

static termage_status OcclusionList_Assign(OcclusionList *list, const termage_rect *rects,
                                           size_t count)
{
    size_t kept = 0U;
    size_t i;

    for (i = 0U; i < count; ++i)
    {
        if (rects[i].cols != 0U && rects[i].rows != 0U)
            kept++;
    }

    if (kept <= TERMAGE_INLINE_OCCLUSIONS)
    {
        size_t cursor = 0U;

        free(list->heapRects);
        list->heapRects = NULL;
        list->capacity = 0U;

        for (i = 0U; i < count; ++i)
        {
            if (rects[i].cols == 0U || rects[i].rows == 0U)
                continue;
            list->inlineRects[cursor++] = rects[i];
        }

        list->count = kept;
        return TERMAGE_STATUS_OK;
    }

    if (list->capacity < kept)
    {
        termage_rect *grown = realloc(list->heapRects, kept * sizeof *grown);

        if (grown == NULL)
            return TERMAGE_STATUS_OUT_OF_MEMORY;

        list->heapRects = grown;
        list->capacity = kept;
    }

    {
        size_t cursor = 0U;

        for (i = 0U; i < count; ++i)
        {
            if (rects[i].cols == 0U || rects[i].rows == 0U)
                continue;
            list->heapRects[cursor++] = rects[i];
        }

        list->count = kept;
    }

    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_set_occlusions(termage_surface *s, const termage_rect *rects,
                                              size_t count)
{
    Context *ctx;
    bool changed = false;
    size_t i;

    if (s == NULL || (count != 0U && rects == NULL) || count > TERMAGE_MAX_OCCLUSIONS)
        return TERMAGE_STATUS_INVALID_ARGUMENT;

    ctx = s->ctx;

    for (i = 0U; i < count; ++i)
    {
        if (rects[i].cols == 0U || rects[i].rows == 0U)
            continue;
        if ((uint64_t)rects[i].col + rects[i].cols > INT32_MAX
            || (uint64_t)rects[i].row + rects[i].rows > INT32_MAX)
            return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (count == 0U)
    {
        changed = ctx->occlusions.count != 0U;
        (void)OcclusionList_Assign(&ctx->occlusions, NULL, 0U);
    }
    else if (ctx->protocol == TERMAGE_PROTOCOL_BLOCKFIT
             || ctx->protocol == TERMAGE_PROTOCOL_HALFBLOCK
             || ctx->protocol == TERMAGE_PROTOCOL_DOT_CELL
             || (ctx->surfaceFlags & TERMAGE_SURFACE_RASTER_CLIP))
    {
        changed = !OcclusionList_Matches(&ctx->occlusions, rects, count);
        {
            termage_status status = OcclusionList_Assign(&ctx->occlusions, rects, count);
            if (status != TERMAGE_STATUS_OK)
                return status;
        }
    }
    else if (ctx->protocol == TERMAGE_PROTOCOL_KITTY_GRAPHICS
             && Context_HasDirectGraphics(ctx)
             && s->placement.layer.plane == TERMAGE_LAYER_BEHIND_BACKGROUND)
    {
        /* Kitty already composites host UI in front of a background-plane image. */
        return TERMAGE_STATUS_OK;
    }
    else
    {
        return TERMAGE_STATUS_UNSUPPORTED;
    }

    if (changed)
    {
        s->generation++;
        ctx->halfblockPreviousValid = false;
        ctx->blockfitPreviousValid = false;
        ctx->dotCellPreviousValid = false;
        if (s->visible)
        {
            termage_rect bounds = Surface_Bounds(s);
            const termage_rect *stored = ctx->occlusions.count <= TERMAGE_INLINE_OCCLUSIONS
                                             ? ctx->occlusions.inlineRects : ctx->occlusions.heapRects;
            for (i = 0U; i < ctx->occlusions.count; ++i)
            {
                termage_rect r = stored[i];
                uint32_t right = r.col + r.cols < bounds.col + bounds.cols
                                     ? r.col + r.cols : bounds.col + bounds.cols;
                uint32_t bottom = r.row + r.rows < bounds.row + bounds.rows
                                      ? r.row + r.rows : bounds.row + bounds.rows;
                if (r.col < bounds.col) r.col = bounds.col;
                if (r.row < bounds.row) r.row = bounds.row;
                if (right > r.col && bottom > r.row)
                    Surface_AddDamage(s, (termage_rect){r.col, r.row, right - r.col, bottom - r.row});
            }
        }
    }

    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_set_layer(termage_surface *s, termage_layer layer)
{
    if (s == NULL || !Termage_LayerValid(layer))
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (s->placement.layer.plane != layer.plane || s->placement.layer.order != layer.order)
    {
        s->generation++;
        /* Kitty placement z is attached to the transmitted placement. Restart
         * it on the next presentation so unchanged frames also use the new z. */
        if (s->ctx->protocol == TERMAGE_PROTOCOL_KITTY_GRAPHICS)
            s->layerChanged = true;
    }
    s->placement.layer = layer;
    return TERMAGE_STATUS_OK;
}

static termage_status Surface_Erase(termage_surface *s)
{
    Context *ctx = s->ctx;
    uint32_t first = ctx->origin.col + 1U;
    uint32_t end = first + s->placement.cols;
    if (ctx->occlusions.count == 0U)
        return termage_clear_region((termage_context *)ctx, first, ctx->origin.row + 1U,
                                    s->placement.cols, s->placement.rows);
    for (uint32_t i = 0U; i < s->placement.rows; ++i)
    {
        uint32_t row = ctx->origin.row + i + 1U;
        uint32_t col = first;
        while (col < end)
        {
            uint32_t start = col;
            while (col < end && !Context_Occluded(ctx, col, row))
                col++;
            if (col > start)
            {
                termage_status status =
                    termage_clear_region((termage_context *)ctx, start, row, col - start, 1U);
                if (status != TERMAGE_STATUS_OK)
                    return status;
            }
            while (col < end && Context_Occluded(ctx, col, row))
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
    s->generation++;
    if (s->stream != NULL)
    {
        status = termage_animation_stop(s->stream);
        termage_animation_destroy(s->stream);
        s->stream = NULL;
        s->step = 0U;
    }
    /* Kitty stop deletes only this renderer's IDs. Never erase text behind it. */
    if (s->visible && (s->ctx->surfaceFlags & TERMAGE_SURFACE_HOST_MANAGED))
    {
        Surface_AddDamage(s, Surface_Bounds(s));
    }
    else if (s->visible && s->ctx->protocol != TERMAGE_PROTOCOL_KITTY_GRAPHICS)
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

termage_status termage_surface_set_cell_size(termage_surface *s, uint32_t width, uint32_t height)
{
    termage_status status;
    if (s == NULL || width == 0U || height == 0U || width > 4096U || height > 4096U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    status = termage_surface_clear(s);
    if (status != TERMAGE_STATUS_OK)
        return status;
    s->ctx->metrics.cell_width_px = width;
    s->ctx->metrics.cell_height_px = height;
    s->ctx->metricsExact = true;
    s->ctx->windowPixelWidth = s->ctx->windowPixelHeight = 0U;
    return TERMAGE_STATUS_OK;
}

termage_status termage_surface_configure(termage_surface *s, const termage_origin *o,
                                         const termage_placement *p)
{
    termage_status status;
    if (s == NULL || o == NULL || p == NULL || p->cols == 0U || p->rows == 0U
        || (uint64_t)o->col + p->cols > INT32_MAX || (uint64_t)o->row + p->rows > INT32_MAX
        || (uint64_t)p->cols * p->rows > TERMAGE_MAX_IMAGE_PIXELS || p->halign < -1 || p->halign > 1
        || p->valign < -1 || p->valign > 1 || !Termage_LayerValid(p->layer))
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if ((s->ctx->surfaceFlags & TERMAGE_SURFACE_RASTER_CLIP)
        && (p->offset_x_px != 0U || p->offset_y_px != 0U))
        return TERMAGE_STATUS_UNSUPPORTED;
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

termage_status termage_surface_create_ex(termage_context *parent, const termage_origin *o,
    const termage_placement *p, const termage_surface_options *options, termage_surface **out)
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
    if (options != NULL && (options->struct_size != sizeof *options
        || (options->flags & ~(uint32_t)(TERMAGE_SURFACE_HOST_MANAGED | TERMAGE_SURFACE_RASTER_CLIP
                                | TERMAGE_SURFACE_EXPERIMENTAL_ITERM2)) != 0U
        || ((options->flags & TERMAGE_SURFACE_RASTER_CLIP)
            && (!(options->flags & TERMAGE_SURFACE_HOST_MANAGED)
                || options->cell_width_px == 0U || options->cell_height_px == 0U
                || options->cell_width_px > 4096U || options->cell_height_px > 4096U))
        || ((options->flags & TERMAGE_SURFACE_EXPERIMENTAL_ITERM2)
            && !(options->flags & TERMAGE_SURFACE_RASTER_CLIP))))
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    status = Context_ResolveBackend(src);
    if (status != TERMAGE_STATUS_OK)
        return status;
    if (options != NULL && (options->flags & TERMAGE_SURFACE_RASTER_CLIP)
        && (!Context_HasDirectGraphics(src)
            || ((options->flags & TERMAGE_SURFACE_EXPERIMENTAL_ITERM2)
                    ? src->protocol != TERMAGE_PROTOCOL_ITERM2
                    : src->protocol != TERMAGE_PROTOCOL_SIXEL)))
        return TERMAGE_STATUS_UNSUPPORTED;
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
    if (options != NULL)
    {
        ctx->surfaceFlags = options->flags;
        if (options->flags & TERMAGE_SURFACE_RASTER_CLIP)
        {
            ctx->metrics.cell_width_px = options->cell_width_px;
            ctx->metrics.cell_height_px = options->cell_height_px;
            ctx->metricsExact = true;
            ctx->windowPixelWidth = ctx->windowPixelHeight = 0U;
        }
    }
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

termage_status termage_surface_create(termage_context *parent, const termage_origin *o,
                                      const termage_placement *p, termage_surface **out)
{
    return termage_surface_create_ex(parent, o, p, NULL, out);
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
    if (s->stream != NULL && (s->layerChanged || view->width != s->width || view->height != s->height))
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
        s->layerChanged = false;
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

termage_status termage_surface_present_generation(termage_surface *s,
    const termage_frame_view *view, uint64_t generation)
{
    if (s == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (generation != s->generation)
        return TERMAGE_STATUS_STALE;
    return termage_surface_present(s, view);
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
