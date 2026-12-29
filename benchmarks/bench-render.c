#define _POSIX_C_SOURCE 200809L

#include "core.h"
#include "platform/time.h"

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef TERMAGE_SOURCE_DIR
#define TERMAGE_SOURCE_DIR "."
#endif

typedef enum BenchWorkload
{
    BENCH_WORKLOAD_PHOTO,
    BENCH_WORKLOAD_GRADIENT,
    BENCH_WORKLOAD_LOCALIZED
} BenchWorkload;

typedef struct BenchOptions
{
    const char *protocol;
    const char *mode;
    const char *workload;
    uint32_t cols;
    uint32_t rows;
    uint32_t frames;
    uint32_t warmup;
    int json;
    int sixelDither;
    int sixelDitherSet;
    termage_cell_resolution resolution;
    termage_cell_dither cellDither;
    uint32_t blockfitGrid;
    termage_blockfit_glyphs blockfitGlyphs;
} BenchOptions;

typedef struct BenchSink
{
    uint64_t bytes;
    double writeMs;
} BenchSink;

typedef struct BenchResult
{
    double *frameMs;
    double *frameCpuMs;
    uint32_t frameCount;
    uint64_t bytes;
    uint64_t droppedFrames;
    double totalCpuMs;
    double totalWallMs;
    double scaleCompositeMs;
    double backendEncodeMs;
    double writeMs;
    int sixelDither;
    int cellResolution;
    int cellDither;
    uint32_t blockfitGrid;
    int blockfitGlyphs;
} BenchResult;

static const termage_protocol kProtocols[] = {
    TERMAGE_PROTOCOL_BLOCKFIT,       TERMAGE_PROTOCOL_HALFBLOCK, TERMAGE_PROTOCOL_DOT_CELL,
    TERMAGE_PROTOCOL_KITTY_GRAPHICS, TERMAGE_PROTOCOL_ITERM2,    TERMAGE_PROTOCOL_SIXEL};

static const char *Bench_ProtocolName(termage_protocol protocol)
{
    switch (protocol)
    {
    case TERMAGE_PROTOCOL_BLOCKFIT:
        return "blockfit";
    case TERMAGE_PROTOCOL_HALFBLOCK:
        return "halfblock";
    case TERMAGE_PROTOCOL_DOT_CELL:
        return "dot-cell";
    case TERMAGE_PROTOCOL_KITTY_GRAPHICS:
        return "kitty";
    case TERMAGE_PROTOCOL_ITERM2:
        return "iterm2";
    case TERMAGE_PROTOCOL_SIXEL:
        return "sixel";
    default:
        return "unknown";
    }
}

static int Bench_ParseProtocol(const char *name, termage_protocol *protocol)
{
    size_t index;

    for (index = 0U; index < sizeof kProtocols / sizeof kProtocols[0]; ++index)
    {
        if (strcmp(name, Bench_ProtocolName(kProtocols[index])) == 0)
        {
            *protocol = kProtocols[index];
            return 1;
        }
    }
    return 0;
}

static int Bench_ParseUnsigned(const char *text, uint32_t *value)
{
    char *end = NULL;
    unsigned long parsed;

    errno = 0;
    parsed = strtoul(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || parsed > UINT32_MAX)
    {
        return 0;
    }
    *value = (uint32_t)parsed;
    return 1;
}

static int Bench_OptionValue(int argc, char **argv, int *index, const char **value)
{
    if (*index + 1 >= argc)
    {
        return 0;
    }
    *value = argv[++(*index)];
    return 1;
}

static int Bench_ParseOptions(int argc, char **argv, BenchOptions *options)
{
    int index;

    memset(options, 0, sizeof *options);
    options->protocol = "all";
    options->mode = "still";
    options->workload = "photo";
    options->cols = 80U;
    options->rows = 24U;
    options->frames = 10U;
    options->warmup = 2U;
    options->sixelDither = -1;

    for (index = 1; index < argc; ++index)
    {
        const char *value = NULL;
        const char *option = argv[index];

        if (strcmp(option, "--json") == 0)
        {
            options->json = 1;
            continue;
        }
        if (!Bench_OptionValue(argc, argv, &index, &value))
        {
            return 0;
        }
        if (strcmp(option, "--protocol") == 0)
        {
            options->protocol = value;
        }
        else if (strcmp(option, "--mode") == 0)
        {
            options->mode = value;
        }
        else if (strcmp(option, "--workload") == 0)
        {
            options->workload = value;
        }
        else if (strcmp(option, "--cols") == 0)
        {
            if (!Bench_ParseUnsigned(value, &options->cols) || options->cols == 0U)
            {
                return 0;
            }
        }
        else if (strcmp(option, "--rows") == 0)
        {
            if (!Bench_ParseUnsigned(value, &options->rows) || options->rows == 0U)
            {
                return 0;
            }
        }
        else if (strcmp(option, "--frames") == 0)
        {
            if (!Bench_ParseUnsigned(value, &options->frames) || options->frames == 0U)
            {
                return 0;
            }
        }
        else if (strcmp(option, "--warmup") == 0)
        {
            if (!Bench_ParseUnsigned(value, &options->warmup))
            {
                return 0;
            }
        }
        else if (strcmp(option, "--sixel-dither") == 0)
        {
            if (strcmp(value, "on") == 0)
            {
                options->sixelDither = 1;
            }
            else if (strcmp(value, "off") == 0)
            {
                options->sixelDither = 0;
            }
            else
            {
                return 0;
            }
            options->sixelDitherSet = 1;
        }
        else if (strcmp(option, "--res") == 0)
        {
            if (strcmp(value, "low") == 0)
                options->resolution = TERMAGE_CELL_RESOLUTION_LOW;
            else if (strcmp(value, "medium") == 0)
                options->resolution = TERMAGE_CELL_RESOLUTION_MEDIUM;
            else if (strcmp(value, "high") == 0)
                options->resolution = TERMAGE_CELL_RESOLUTION_HIGH;
            else if (strcmp(value, "extra") == 0)
                options->resolution = TERMAGE_CELL_RESOLUTION_EXTRA;
            else
                return 0;
        }
        else if (strcmp(option, "--blockfit-grid") == 0)
        {
            if (!Bench_ParseUnsigned(value, &options->blockfitGrid)
                || (options->blockfitGrid != 2U && options->blockfitGrid != 4U
                    && options->blockfitGrid != 8U))
            {
                return 0;
            }
        }
        else if (strcmp(option, "--blockfit-glyphs") == 0)
        {
            if (strcmp(value, "minimal") == 0)
                options->blockfitGlyphs = TERMAGE_BLOCKFIT_GLYPHS_MINIMAL;
            else if (strcmp(value, "standard") == 0)
                options->blockfitGlyphs = TERMAGE_BLOCKFIT_GLYPHS_STANDARD;
            else if (strcmp(value, "full") == 0)
                options->blockfitGlyphs = TERMAGE_BLOCKFIT_GLYPHS_FULL;
            else
                return 0;
        }
        else if (strcmp(option, "--dither") == 0)
        {
            if (strcmp(value, "off") == 0)
                options->cellDither = TERMAGE_CELL_DITHER_OFF;
            else if (strcmp(value, "fs") == 0)
                options->cellDither = TERMAGE_CELL_DITHER_FS;
            else
                return 0;
        }
        else
        {
            return 0;
        }
    }

    if (strcmp(options->mode, "still") != 0 && strcmp(options->mode, "anim") != 0)
    {
        return 0;
    }
    if (strcmp(options->workload, "photo") != 0 && strcmp(options->workload, "gradient") != 0
        && strcmp(options->workload, "localized") != 0)
    {
        return 0;
    }
    if (strcmp(options->protocol, "all") != 0)
    {
        termage_protocol protocol;
        if (!Bench_ParseProtocol(options->protocol, &protocol))
        {
            return 0;
        }
    }
    return 1;
}

static double Bench_WallNowMs(void)
{
    uint64_t ns;
    return Platform_MonotonicNs(&ns) ? (double)ns / 1000000.0 : -1.0;
}

static double Bench_CpuNowMs(void)
{
    uint64_t ns;
    return Platform_ThreadCpuNs(&ns) ? (double)ns / 1000000.0 : -1.0;
}

static void Bench_WaitUntil(uint64_t dueMs)
{
    for (;;)
    {
        double now = Bench_WallNowMs();
        struct timespec delay;

        if (now < 0.0 || now >= (double)dueMs)
        {
            return;
        }
        delay.tv_sec = 0;
        delay.tv_nsec = (long)((double)dueMs - now) * 1000000L;
        if (delay.tv_nsec < 1000000L)
        {
            delay.tv_nsec = 1000000L;
        }
        if (delay.tv_nsec > 10000000L)
        {
            delay.tv_nsec = 10000000L;
        }
        (void)nanosleep(&delay, NULL);
    }
}

static int Bench_Write(void *userData, const void *data, size_t size)
{
    BenchSink *sink = (BenchSink *)userData;
    double start = Bench_CpuNowMs();

    (void)data;
    if (sink->bytes > UINT64_MAX - (uint64_t)size)
    {
        return -1;
    }
    sink->bytes += (uint64_t)size;
    double end = Bench_CpuNowMs();
    if (start < 0.0 || end < start)
        return -1;
    sink->writeMs += end - start;
    return 0;
}

static int Bench_LoadAsset(const char *name, const char **path)
{
    static char assetPath[512];
    int written =
        snprintf(assetPath, sizeof assetPath, "%s/samples/data/%s", TERMAGE_SOURCE_DIR, name);

    if (written < 0 || (size_t)written >= sizeof assetPath)
    {
        return 0;
    }
    *path = assetPath;
    return 1;
}

static void Bench_GenerateLocalized(uint8_t *pixels, uint32_t width, uint32_t height,
                                    uint32_t frame)
{
    uint32_t y;
    uint32_t x;
    uint32_t boxWidth = width / 6U + 1U;
    uint32_t boxHeight = height / 6U + 1U;
    uint32_t left = (frame * 17U) % (width - boxWidth + 1U);
    uint32_t top = (frame * 13U) % (height - boxHeight + 1U);

    for (y = 0U; y < height; ++y)
    {
        for (x = 0U; x < width; ++x)
        {
            size_t offset = ((size_t)y * width + x) * 4U;
            uint8_t base = (uint8_t)((x * 37U + y * 19U + (x ^ y) * 7U) & 0xffU);
            int changed = x >= left && x < left + boxWidth && y >= top && y < top + boxHeight;
            pixels[offset] = changed ? (uint8_t)(255U - base) : base;
            pixels[offset + 1U] =
                changed ? (uint8_t)((base + frame * 23U) & 0xffU) : (uint8_t)((base * 3U) & 0xffU);
            pixels[offset + 2U] =
                changed ? (uint8_t)((base + 91U) & 0xffU) : (uint8_t)(255U - base);
            pixels[offset + 3U] = 255U;
        }
    }
}

static int Bench_LoadWorkload(termage_context *context, BenchWorkload workload,
                              termage_image **image, uint8_t **localized, uint32_t *imageWidth,
                              uint32_t *imageHeight)
{
    const char *path = NULL;
    termage_status status;

    *image = NULL;
    *localized = NULL;
    if (workload == BENCH_WORKLOAD_LOCALIZED)
    {
        size_t bytes;
        if (!Bench_LoadAsset("chicky_512.png", &path))
        {
            return 0;
        }
        status = termage_image_load_file(context, path, image);
        if (status != TERMAGE_STATUS_OK)
        {
            return 0;
        }
        if (termage_image_get_size(*image, imageWidth, imageHeight) != TERMAGE_STATUS_OK
            || *imageWidth == 0U || *imageHeight == 0U
            || (size_t)*imageWidth > SIZE_MAX / (size_t)*imageHeight / 4U)
        {
            termage_image_destroy(*image);
            *image = NULL;
            return 0;
        }
        bytes = (size_t)*imageWidth * (size_t)*imageHeight * 4U;
        *localized = (uint8_t *)malloc(bytes);
        if (*localized == NULL)
        {
            termage_image_destroy(*image);
            *image = NULL;
            return 0;
        }
        termage_image_destroy(*image);
        *image = NULL;
        return 1;
    }

    if (!Bench_LoadAsset(workload == BENCH_WORKLOAD_PHOTO ? "building.jpg" : "gradient.png", &path))
    {
        return 0;
    }
    status = termage_image_load_file(context, path, image);
    if (status != TERMAGE_STATUS_OK)
    {
        return 0;
    }
    return termage_image_get_size(*image, imageWidth, imageHeight) == TERMAGE_STATUS_OK;
}

static int Bench_RunOne(const BenchOptions *options, termage_protocol protocol,
                        BenchWorkload workload, BenchResult *result)
{
    termage_config config;
    termage_context *context = NULL;
    termage_image *image = NULL;
    termage_image *drawImage = NULL;
    termage_animation *animation = NULL;
    uint8_t *localized = NULL;
    uint8_t *animationPixels = NULL;
    uint32_t imageWidth = 0U;
    uint32_t imageHeight = 0U;
    uint32_t frame;
    uint32_t totalFrames;
    BenchSink sink = {0U, 0.0};
    termage_placement placement;
    termage_status status;
    double *samples = NULL;
    double *cpuSamples = NULL;
    uint64_t nextDue = 0U;
    uint64_t droppedBefore = 0U;
    size_t animationBytes = 0U;
    const int animationMode = strcmp(options->mode, "anim") == 0;

    memset(result, 0, sizeof *result);
    if (options->frames > UINT32_MAX - options->warmup)
    {
        return 0;
    }
    totalFrames = options->frames + options->warmup;
    samples = (double *)calloc(options->frames, sizeof *samples);
    cpuSamples = (double *)calloc(options->frames, sizeof *cpuSamples);
    if (samples == NULL || cpuSamples == NULL)
    {
        free(samples);
        free(cpuSamples);
        return 0;
    }

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = Bench_Write;
    config.write_user_data = &sink;
    config.protocol_override = (int)protocol;
    config.cell_resolution = options->resolution;
    config.cell_dither = options->cellDither;
    config.blockfit_grid = options->blockfitGrid;
    config.blockfit_glyphs = options->blockfitGlyphs;
    if (options->sixelDitherSet != 0)
    {
        config.sixel_dither = options->sixelDither;
    }

    status = termage_context_create(&context, &config);
    if (status != TERMAGE_STATUS_OK
        || !Bench_LoadWorkload(context, workload, &image, &localized, &imageWidth, &imageHeight))
    {
        termage_image_destroy(image);
        free(localized);
        termage_context_destroy(context);
        free(samples);
        free(cpuSamples);
        return 0;
    }
    result->sixelDither = ((Context *)context)->sixelDither;
    result->cellResolution = (int)((Context *)context)->cellResolution;
    result->cellDither = (int)((Context *)context)->cellDither;
    result->blockfitGrid = ((Context *)context)->blockfitGrid;
    result->blockfitGlyphs = (int)((Context *)context)->blockfitGlyphs;

    memset(&placement, 0, sizeof placement);
    placement.cols = options->cols;
    placement.rows = options->rows;
    placement.preserve_aspect = 1;
    placement.halign = 0;
    placement.valign = 0;

    if (animationMode)
    {
        termage_animation_options animationOptions = TERMAGE_ANIMATION_OPTIONS_INIT;
        if (imageWidth == 0U || imageHeight == 0U
            || (size_t)imageWidth > SIZE_MAX / (size_t)imageHeight / 4U)
        {
            goto cleanup;
        }
        animationBytes = (size_t)imageWidth * (size_t)imageHeight * 4U;
        animationPixels = (uint8_t *)malloc(animationBytes);
        if (animationPixels == NULL)
        {
            goto cleanup;
        }
        status = termage_animation_create(context, &animation);
        if (status != TERMAGE_STATUS_OK)
        {
            goto cleanup;
        }
        animationOptions.queue_depth = 3U;
        animationOptions.drop_policy = TERMAGE_ANIMATION_DROP_OLDEST;
        status = termage_animation_set_options(animation, &animationOptions);
        if (status != TERMAGE_STATUS_OK)
        {
            goto cleanup;
        }
        droppedBefore = ((Animation *)animation)->streamDroppedFrames;
    }

    for (frame = 0U; frame < totalFrames; ++frame)
    {
        double start;
        double cpuStart;
        double elapsed;
        double cpuElapsed;
        double writeBefore;
        double scaleComposite;
        uint64_t nowMs;

        if (animationMode)
        {
            placement.halign = (int32_t)(frame % 3U) - 1;
            placement.valign = (int32_t)((frame / 3U) % 3U) - 1;
        }
        if (workload == BENCH_WORKLOAD_LOCALIZED)
        {
            Bench_GenerateLocalized(localized, imageWidth, imageHeight, frame);
            if (image != NULL)
            {
                termage_image_destroy(image);
                image = NULL;
            }
            status = termage_image_create_rgba(context, localized, imageWidth, imageHeight,
                                               imageWidth * 4U, &image);
            if (status != TERMAGE_STATUS_OK)
            {
                break;
            }
        }
        else if (strcmp(options->mode, "still") == 0)
        {
            const Image *source = (const Image *)image;

            termage_image_destroy(drawImage);
            drawImage = NULL;
            status = termage_image_create_rgba(context, source->pixels, imageWidth, imageHeight,
                                               source->stride, &drawImage);
            if (status != TERMAGE_STATUS_OK)
            {
                break;
            }
        }
        if (animationMode)
        {
            const Image *source = (const Image *)image;
            termage_frame_view view = TERMAGE_FRAME_VIEW_INIT;
            size_t rowBytes = (size_t)imageWidth * 4U;
            const uint8_t *sourcePixels = source->pixels;
            uint32_t sourceStride = source->stride;
            uint32_t y;

            for (y = 0U; y < imageHeight; ++y)
            {
                memcpy(animationPixels + (size_t)y * rowBytes,
                       sourcePixels + (size_t)y * sourceStride, rowBytes);
            }
            if (workload != BENCH_WORKLOAD_LOCALIZED && animationBytes >= 4U)
            {
                animationPixels[frame % (animationBytes - 3U)] ^= (uint8_t)(frame + 1U);
            }
            view.planes[0] = animationPixels;
            view.strides[0] = (ptrdiff_t)rowBytes;
            view.width = imageWidth;
            view.height = imageHeight;
            view.plane_count = 1U;
            view.format = TERMAGE_PIXFMT_RGBA32;
            status = termage_animation_push_frame_copy(animation, &view,
                                                       (uint64_t)frame * 10000000ULL, 10000000ULL);
            if (status != TERMAGE_STATUS_OK)
            {
                break;
            }
        }
        if (frame == options->warmup)
        {
            sink.bytes = 0U;
            sink.writeMs = 0.0;
        }
        writeBefore = sink.writeMs;
        if (animation != NULL && frame != 0U)
        {
            Bench_WaitUntil(nextDue);
        }
        BenchTiming_Reset();
        start = Bench_WallNowMs();
        cpuStart = Bench_CpuNowMs();
        if (start < 0.0 || cpuStart < 0.0)
            break;
        nowMs = (uint64_t)start;
        if (animationMode)
        {
            status = frame == 0U ? termage_animation_play(animation, &placement, nowMs, &nextDue)
                                 : termage_animation_tick(animation, nowMs, &nextDue);
        }
        else
        {
            status = termage_draw(context, workload == BENCH_WORKLOAD_LOCALIZED ? image : drawImage,
                                  &placement);
            if (status == TERMAGE_STATUS_OK)
            {
                status = termage_flush(context);
            }
        }
        double cpuEnd = Bench_CpuNowMs();
        double wallEnd = Bench_WallNowMs();
        if (cpuEnd < cpuStart || wallEnd < start)
            break;
        cpuElapsed = cpuEnd - cpuStart;
        elapsed = wallEnd - start;
        if (status != TERMAGE_STATUS_OK)
        {
            break;
        }
        if (frame >= options->warmup)
        {
            double encode;
            samples[frame - options->warmup] = elapsed;
            cpuSamples[frame - options->warmup] = cpuElapsed;
            result->totalCpuMs += cpuElapsed;
            result->totalWallMs += elapsed;
            scaleComposite = BenchTiming_ScaleCompositeMs();
            result->scaleCompositeMs += scaleComposite;
            encode = cpuElapsed - scaleComposite - (sink.writeMs - writeBefore);
            result->backendEncodeMs += encode > 0.0 ? encode : 0.0;
        }
    }

    if (frame != totalFrames)
    {
        goto cleanup;
    }
    if (animation != NULL)
    {
        uint64_t drainNow;
        status = termage_animation_end_stream(animation);
        if (status != TERMAGE_STATUS_OK)
        {
            goto cleanup;
        }
        Bench_WaitUntil(nextDue);
        drainNow = (uint64_t)Bench_WallNowMs();
        status = termage_animation_tick(animation, drainNow, &nextDue);
        if (status != TERMAGE_STATUS_OK || ((Animation *)animation)->playing
            || ((Animation *)animation)->streamQueueCount != 0U
            || ((Animation *)animation)->streamCurrent != NULL)
        {
            goto cleanup;
        }
        result->droppedFrames = ((Animation *)animation)->streamDroppedFrames - droppedBefore;
    }

    result->frameMs = samples;
    result->frameCpuMs = cpuSamples;
    result->frameCount = options->frames;
    result->bytes = sink.bytes;
    result->writeMs = sink.writeMs;
    free(animationPixels);
    termage_animation_destroy(animation);
    termage_image_destroy(drawImage);
    termage_image_destroy(image);
    free(localized);
    termage_context_destroy(context);
    return 1;

cleanup:
    free(animationPixels);
    termage_animation_destroy(animation);
    termage_image_destroy(drawImage);
    termage_image_destroy(image);
    free(localized);
    termage_context_destroy(context);
    free(samples);
    free(cpuSamples);
    return 0;
}

static int Bench_CompareDouble(const void *left, const void *right)
{
    double a = *(const double *)left;
    double b = *(const double *)right;
    return a < b ? -1 : a > b ? 1 : 0;
}

static double Bench_Percentile(const double *samples, uint32_t count, double percentile)
{
    double *sorted;
    uint32_t rank;
    double value;

    sorted = (double *)malloc((size_t)count * sizeof *sorted);
    if (sorted == NULL)
    {
        return 0.0;
    }
    memcpy(sorted, samples, (size_t)count * sizeof *sorted);
    qsort(sorted, count, sizeof *sorted, Bench_CompareDouble);
    rank = (uint32_t)(percentile * (double)count);
    if ((double)rank < percentile * (double)count)
    {
        ++rank;
    }
    if (rank == 0U)
    {
        rank = 1U;
    }
    value = sorted[rank - 1U];
    free(sorted);
    return value;
}

static const char *Bench_WorkloadName(BenchWorkload workload)
{
    return workload == BENCH_WORKLOAD_PHOTO      ? "photo"
           : workload == BENCH_WORKLOAD_GRADIENT ? "gradient"
                                                 : "localized";
}

static int Bench_RunProtocol(const BenchOptions *options, termage_protocol protocol,
                             BenchWorkload workload, BenchResult *result)
{
    if (!Bench_RunOne(options, protocol, workload, result))
    {
        fprintf(stderr, "bench_render: failed to render %s/%s/%s\n", Bench_ProtocolName(protocol),
                options->mode, Bench_WorkloadName(workload));
        return 0;
    }
    return 1;
}

static void Bench_PrintResult(const BenchOptions *options, termage_protocol protocol,
                              BenchWorkload workload, const BenchResult *result, int *first)
{
    double median = Bench_Percentile(result->frameMs, result->frameCount, 0.50);
    double p95 = Bench_Percentile(result->frameMs, result->frameCount, 0.95);
    double medianCpu = Bench_Percentile(result->frameCpuMs, result->frameCount, 0.50);
    double p95Cpu = Bench_Percentile(result->frameCpuMs, result->frameCount, 0.95);
    double bytesPerFrame = (double)result->bytes / (double)result->frameCount;
    double cpuPerFrame = result->totalCpuMs / (double)result->frameCount;
    double wallPerFrame = result->totalWallMs / (double)result->frameCount;

    if (options->json != 0)
    {
        if (!*first)
        {
            putchar(',');
        }
        *first = 0;
        printf("{\"protocol\":\"%s\",\"mode\":\"%s\",\"workload\":\"%s\","
               "\"cols\":%" PRIu32 ",\"rows\":%" PRIu32 ",\"frames\":%" PRIu32
               ",\"warmup\":%" PRIu32 ",\"median_wall_ms\":%.6f,\"p95_wall_ms\":%.6f,"
               "\"median_cpu_ms\":%.6f,\"p95_cpu_ms\":%.6f,"
               "\"render_cpu_ms\":%.6f,\"render_wall_ms\":%.6f,"
               "\"scale_composite_cpu_ms\":%.6f,\"backend_encode_cpu_ms\":%.6f,"
               "\"write_callback_cpu_ms\":%.6f,\"write_sink\":\"counting_simulated\","
               "\"total_cpu_ms_per_frame\":%.6f,\"total_wall_ms_per_frame\":%.6f,"
               "\"bytes\":%" PRIu64 ",\"bytes_per_frame\":%.3f,"
               "\"dropped_frames\":%" PRIu64 ",\"dropped_frames_scope\":\"%s\","
               "\"cell_resolution\":%d,\"cell_dither\":%d,\"blockfit_grid\":%" PRIu32
               ",\"blockfit_glyphs\":%d,\"sixel_dither\":%d}",
               Bench_ProtocolName(protocol), options->mode, Bench_WorkloadName(workload),
               options->cols, options->rows, options->frames, options->warmup, median, p95,
               medianCpu, p95Cpu, result->totalCpuMs, result->totalWallMs, result->scaleCompositeMs,
               result->backendEncodeMs, result->writeMs, cpuPerFrame, wallPerFrame, result->bytes,
               bytesPerFrame, result->droppedFrames,
               strcmp(options->mode, "anim") == 0 ? "full_playback_including_warmup"
                                                  : "not_applicable",
               result->cellResolution, result->cellDither, result->blockfitGrid,
               result->blockfitGlyphs, result->sixelDither);
    }
    else
    {
        printf("%-10s %-5s %-10s median_wall=%8.3f ms p95_wall=%8.3f ms "
               "median_cpu=%8.3f ms p95_cpu=%8.3f ms render_cpu=%8.3f ms "
               "render_wall=%8.3f ms scale/composite_cpu=%8.3f ms encode_cpu=%8.3f ms "
               "write-callback_cpu=%8.3f ms cpu/frame=%8.3f ms wall/frame=%8.3f ms "
               "bytes/frame=%10.1f dropped=%" PRIu64 " (%s; counting sink)\n",
               Bench_ProtocolName(protocol), options->mode, Bench_WorkloadName(workload), median,
               p95, medianCpu, p95Cpu, result->totalCpuMs, result->totalWallMs,
               result->scaleCompositeMs, result->backendEncodeMs, result->writeMs, cpuPerFrame,
               wallPerFrame, bytesPerFrame, result->droppedFrames,
               strcmp(options->mode, "anim") == 0 ? "full playback including warmup"
                                                  : "drops not applicable");
    }
}

int main(int argc, char **argv)
{
    BenchOptions options;
    BenchWorkload workload;
    size_t index;
    int first = 1;

    if (Bench_WallNowMs() < 0.0 || Bench_CpuNowMs() < 0.0)
    {
        fputs("benchmark clocks unavailable\n", stderr);
        return 77;
    }

    if (!Bench_ParseOptions(argc, argv, &options))
    {
        fputs("usage: bench_render [--protocol all|blockfit|halfblock|dot-cell|kitty|iterm2|sixel] "
              "[--mode still|anim] [--workload photo|gradient|localized] [--cols N] "
              "[--rows N] [--frames N] [--warmup N] [--json] [--res low|medium|high|extra] "
              "[--blockfit-grid 2|4|8] [--blockfit-glyphs minimal|standard|full] "
              "[--dither off|fs] [--sixel-dither on|off]\n",
              stderr);
        return 2;
    }

    workload = strcmp(options.workload, "photo") == 0      ? BENCH_WORKLOAD_PHOTO
               : strcmp(options.workload, "gradient") == 0 ? BENCH_WORKLOAD_GRADIENT
                                                           : BENCH_WORKLOAD_LOCALIZED;

    if (options.json != 0)
    {
        printf("{\"mode\":\"%s\",\"workload\":\"%s\",\"backends\":[", options.mode,
               options.workload);
    }

    for (index = 0U; index < sizeof kProtocols / sizeof kProtocols[0]; ++index)
    {
        BenchResult result;
        termage_protocol protocol = kProtocols[index];

        if (strcmp(options.protocol, "all") != 0
            && strcmp(options.protocol, Bench_ProtocolName(protocol)) != 0)
        {
            continue;
        }
        if (!Bench_RunProtocol(&options, protocol, workload, &result))
        {
            return 1;
        }
        Bench_PrintResult(&options, protocol, workload, &result, &first);
        free(result.frameMs);
        free(result.frameCpuMs);
    }

    if (options.json != 0)
    {
        puts("]}");
    }
    return 0;
}
