#include "test_cleanup.h"
#include "codec/codec.h"
#include "core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do                                                                                             \
    {                                                                                              \
        if (!(condition))                                                                          \
        {                                                                                          \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #condition);                  \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

typedef struct Capture
{
    uint8_t *data;
    size_t size;
    size_t capacity;
} Capture;

static int CaptureWrite(void *userData, const void *data, size_t size)
{
    Capture *capture = userData;
    if (capture->size + size > capture->capacity)
    {
        size_t capacity = capture->capacity == 0U ? 128U : capture->capacity;
        uint8_t *grown;
        while (capacity < capture->size + size)
            capacity *= 2U;
        grown = realloc(capture->data, capacity);
        if (grown == NULL)
            return 1;
        capture->data = grown;
        capture->capacity = capacity;
    }
    memcpy(capture->data + capture->size, data, size);
    capture->size += size;
    return 0;
}

static void FillSolid(uint8_t pixels[8U * 8U * 4U], uint8_t value)
{
    for (size_t index = 0U; index < 8U * 8U; ++index)
    {
        pixels[index * 4U] = value;
        pixels[index * 4U + 1U] = value;
        pixels[index * 4U + 2U] = value;
        pixels[index * 4U + 3U] = 255U;
    }
}

static int DrawPixels(const uint8_t pixels[8U * 8U * 4U], int depth,
                      termage_cell_resolution resolution, termage_cell_dither dither,
                      Capture *capture)
{
    termage_config config;
    termage_context *context = NULL;
    termage_image *image = NULL;
    termage_placement placement;
    Context *internal;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = capture;
    config.protocol_override = TERMAGE_PROTOCOL_DOT_CELL;
    config.color_depth_hint = depth;
    config.cell_resolution = resolution;
    config.cell_dither = dither;
    config.background_rgba = 0xFF000000U;
    CHECK(termage_context_create(&context, &config) == TERMAGE_STATUS_OK);
    internal = (Context *)context;
    internal->metrics.cell_width_px = 1U;
    internal->metrics.cell_height_px = 2U;
    internal->metrics.grid_cols = 80U;
    internal->metrics.grid_rows = 24U;
    internal->metricsExact = true;
    CHECK(termage_image_create_rgba(context, pixels, 8U, 8U, 32U, &image) == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_draw(context, image, &placement) == TERMAGE_STATUS_OK);
    CHECK(termage_flush(context) == TERMAGE_STATUS_OK);
    termage_image_destroy(image);
    termage_context_destroy(context);
    return 0;
}

static int CheckGolden(const Capture *capture, const char *name)
{
    int result = 1;
    static const char *prefixes[] = {"tests/fixtures/dot_cell/", "../tests/fixtures/dot_cell/",
                                     "../../tests/fixtures/dot_cell/"};
    char path[256];
    FILE *file = NULL;
    uint8_t expected[512];
    size_t size;
    for (size_t index = 0U; index < sizeof prefixes / sizeof prefixes[0]; ++index)
    {
        snprintf(path, sizeof path, "%s%s", prefixes[index], name);
        file = fopen(path, "rb");
        if (file != NULL)
            break;
    }
    CHECK_CLEANUP(file != NULL);
    size = fread(expected, 1U, sizeof expected, file);
    CHECK_CLEANUP(!ferror(file));
    CHECK_CLEANUP(feof(file));
    fclose(file);
    file = NULL;
    CHECK_CLEANUP(capture->size == size);
    CHECK_CLEANUP(memcmp(capture->data, expected, size) == 0);
    result = 0;
cleanup:
    if (file != NULL)
        fclose(file);
    return result;
}

static int TestDarkAndBright(void)
{
    uint8_t pixels[8U * 8U * 4U];
    Capture capture = {0};
    FillSolid(pixels, 0U);
    CHECK(
        DrawPixels(pixels, 24, TERMAGE_CELL_RESOLUTION_HIGH, TERMAGE_CELL_DITHER_INHERIT, &capture)
        == 0);
    CHECK(CheckGolden(&capture, "dark_1x1.bin") == 0);
    free(capture.data);
    memset(&capture, 0, sizeof capture);
    FillSolid(pixels, 255U);
    CHECK(
        DrawPixels(pixels, 24, TERMAGE_CELL_RESOLUTION_HIGH, TERMAGE_CELL_DITHER_INHERIT, &capture)
        == 0);
    CHECK(CheckGolden(&capture, "bright_1x1.bin") == 0);
    free(capture.data);
    return 0;
}

static int TestThresholdBitmapAndLitAverage(void)
{
    uint8_t pixels[8U * 8U * 4U];
    Capture capture = {0};
    FillSolid(pixels, 0U);
    for (uint32_t y = 0U; y < 2U; ++y)
        for (uint32_t x = 0U; x < 4U; ++x)
        {
            size_t offset = ((size_t)y * 8U + x) * 4U;
            pixels[offset] = pixels[offset + 1U] = pixels[offset + 2U] = 255U;
        }
    for (uint32_t y = 6U; y < 8U; ++y)
        for (uint32_t x = 0U; x < 4U; ++x)
        {
            size_t offset = ((size_t)y * 8U + x) * 4U;
            pixels[offset] = pixels[offset + 1U] = 255U;
        }
    CHECK(
        DrawPixels(pixels, 24, TERMAGE_CELL_RESOLUTION_HIGH, TERMAGE_CELL_DITHER_INHERIT, &capture)
        == 0);
    CHECK(CheckGolden(&capture, "threshold_1x1.bin") == 0);
    free(capture.data);

    memset(&capture, 0, sizeof capture);
    FillSolid(pixels, 0U);
    for (uint32_t y = 0U; y < 2U; ++y)
    {
        for (uint32_t x = 0U; x < 4U; ++x)
        {
            size_t left = ((size_t)y * 8U + x) * 4U;
            size_t right = ((size_t)y * 8U + x + 4U) * 4U;
            pixels[left] = pixels[left + 1U] = pixels[left + 2U] = 127U;
            pixels[right] = pixels[right + 1U] = pixels[right + 2U] = 128U;
        }
    }
    CHECK(
        DrawPixels(pixels, 24, TERMAGE_CELL_RESOLUTION_HIGH, TERMAGE_CELL_DITHER_INHERIT, &capture)
        == 0);
    CHECK(CheckGolden(&capture, "threshold_boundary_1x1.bin") == 0);
    free(capture.data);
    return 0;
}

static int TestPresetAndExtraDither(void)
{
    uint8_t pixels[8U * 8U * 4U];
    Capture low = {0};
    Capture extra = {0};
    FillSolid(pixels, 0U);
    for (uint32_t y = 0U; y < 2U; ++y)
    {
        for (uint32_t x = 0U; x < 8U; ++x)
        {
            size_t offset = ((size_t)y * 8U + x) * 4U;
            pixels[offset] = pixels[offset + 1U] = pixels[offset + 2U] = 255U;
        }
    }
    CHECK(DrawPixels(pixels, 16, TERMAGE_CELL_RESOLUTION_LOW, TERMAGE_CELL_DITHER_INHERIT, &low)
          == 0);
    CHECK(DrawPixels(pixels, 16, TERMAGE_CELL_RESOLUTION_EXTRA, TERMAGE_CELL_DITHER_INHERIT, &extra)
          == 0);
    CHECK(CheckGolden(&low, "low_1x1.bin") == 0);
    CHECK(CheckGolden(&extra, "extra_1x1.bin") == 0);
    CHECK(low.size != extra.size || memcmp(low.data, extra.data, low.size) != 0);
    free(low.data);
    free(extra.data);
    memset(&low, 0, sizeof low);
    memset(&extra, 0, sizeof extra);
    FillSolid(pixels, 0U);
    for (size_t index = 0U; index < 8U * 8U; ++index)
    {
        pixels[index * 4U] = (uint8_t)(72U + index * 2U);
        pixels[index * 4U + 1U] = (uint8_t)(90U + index);
        pixels[index * 4U + 2U] = (uint8_t)(150U - index);
    }
    CHECK(DrawPixels(pixels, 16, TERMAGE_CELL_RESOLUTION_EXTRA, TERMAGE_CELL_DITHER_INHERIT, &low)
          == 0);
    CHECK(DrawPixels(pixels, 16, TERMAGE_CELL_RESOLUTION_EXTRA, TERMAGE_CELL_DITHER_OFF, &extra)
          == 0);
    CHECK(low.size != extra.size || memcmp(low.data, extra.data, low.size) != 0);
    free(low.data);
    free(extra.data);
    return 0;
}

static int CaptureHasText(const Capture *capture, const char *text);

static size_t CaptureCount(const Capture *capture, const char *text)
{
    size_t needle = strlen(text);
    size_t count = 0U;
    size_t index;

    if (needle == 0U || needle > capture->size)
        return 0U;
    for (index = 0U; index + needle <= capture->size; ++index)
        if (memcmp(capture->data + index, text, needle) == 0)
            count += 1U;
    return count;
}

static int DrawWithPlacement(const uint8_t pixel[4], const termage_placement *placement,
                             Capture *capture)
{
    termage_config config;
    termage_context *context = NULL;
    termage_image *image = NULL;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = capture;
    config.protocol_override = TERMAGE_PROTOCOL_DOT_CELL;
    config.color_depth_hint = 24;
    config.background_rgba = 0xFF000000U;
    CHECK(termage_context_create(&context, &config) == TERMAGE_STATUS_OK);
    {
        Context *internal = (Context *)context;
        internal->metrics.cell_width_px = 1U;
        internal->metrics.cell_height_px = 2U;
        internal->metrics.grid_cols = 80U;
        internal->metrics.grid_rows = 24U;
        internal->metricsExact = true;
    }
    CHECK(termage_image_create_rgba(context, pixel, 1U, 1U, 4U, &image) == TERMAGE_STATUS_OK);
    CHECK(termage_draw(context, image, placement) == TERMAGE_STATUS_OK);
    CHECK(termage_flush(context) == TERMAGE_STATUS_OK);
    termage_image_destroy(image);
    termage_context_destroy(context);
    return 0;
}

static int TestStandalonePaddingCursorOrigin(void)
{
    static const uint8_t pixel[4] = {255U, 0U, 0U, 255U};
    termage_placement placement;
    Capture capture = {0};

    memset(&placement, 0, sizeof placement);
    placement.cols = 5U;
    placement.rows = 4U;
    placement.halign = -1;
    placement.valign = -1;
    placement.padding = (termage_cell_padding){.top = 1U, .right = 1U, .bottom = 1U, .left = 2U};
    CHECK(DrawWithPlacement(pixel, &placement, &capture) == 0);
    CHECK(CaptureCount(&capture, "\x1b[1B") == 1U);
    CHECK(CaptureCount(&capture, "\x1b[2C") == 1U);
    free(capture.data);
    return 0;
}

static int TestZeroPaddingCenteredPlacement(void)
{
    static const uint8_t pixel[4] = {255U, 0U, 0U, 255U};
    termage_placement centered;
    termage_placement corner;
    Capture centeredCapture = {0};
    Capture cornerCapture = {0};

    memset(&centered, 0, sizeof centered);
    centered.cols = 4U;
    centered.rows = 4U;
    centered.preserve_aspect = 1;
    centered.halign = 0;
    centered.valign = 0;
    corner = centered;
    corner.halign = -1;
    corner.valign = -1;
    CHECK(DrawWithPlacement(pixel, &centered, &centeredCapture) == 0);
    CHECK(DrawWithPlacement(pixel, &corner, &cornerCapture) == 0);
    CHECK(centeredCapture.size > 0U);
    CHECK(centeredCapture.size == cornerCapture.size);
    CHECK(memcmp(centeredCapture.data, cornerCapture.data, centeredCapture.size) == 0);
    CHECK(CaptureCount(&centeredCapture, "\x1b[1B") == 0U);
    free(centeredCapture.data);
    free(cornerCapture.data);
    return 0;
}

static int TestPreparedSessionBuffersAndDiff(termage_cell_dither dither)
{
    uint8_t first[32U * 8U * 4U];
    uint8_t second[32U * 8U * 4U];
    termage_config config;
    termage_context *publicContext = NULL;
    termage_image *firstImage = NULL;
    termage_image *secondImage = NULL;
    termage_placement placement;
    Capture capture = {0};
    Context *context;
    termage_cell *current;
    termage_cell *previous;
    uint8_t *scaled;
    uint8_t *frame;

    for (size_t index = 0U; index < 32U * 8U; ++index)
    {
        uint8_t value = index % 32U < 8U ? 32U : 96U;
        first[index * 4U] = value;
        first[index * 4U + 1U] = value;
        first[index * 4U + 2U] = value;
        first[index * 4U + 3U] = 255U;
    }
    memcpy(second, first, sizeof first);
    for (size_t y = 0U; y < 8U; ++y)
    {
        for (size_t x = 16U; x < 24U; ++x)
        {
            size_t index = (y * 32U + x) * 4U;
            second[index] = 220U;
            second[index + 1U] = 24U;
            second[index + 2U] = 80U;
        }
    }

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_DOT_CELL;
    config.color_depth_hint = 16;
    config.cell_dither = dither;
    config.background_rgba = 0xFF000000U;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metrics.grid_cols = 80U;
    context->metrics.grid_rows = 24U;
    context->metricsExact = true;
    context->rendererTargetValid = true;
    context->rendererTargetCellCol = 1U;
    context->rendererTargetCellRow = 1U;
    context->rendererTargetCellCols = 4U;
    context->rendererTargetCellRows = 1U;
    CHECK(termage_image_create_rgba(publicContext, first, 32U, 8U, 128U, &firstImage)
          == TERMAGE_STATUS_OK);
    CHECK(termage_image_create_rgba(publicContext, second, 32U, 8U, 128U, &secondImage)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 4U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(context->backend->PrepareSession(context) == TERMAGE_STATUS_OK);
    current = context->dotCellCurrentCells;
    previous = context->dotCellPreviousCells;
    scaled = context->dotCellScaled.data;
    frame = context->dotCellFrame.data;
    context->rendererSubmitting = true;
    CHECK(context->backend->Draw(context, (const Image *)firstImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size > 0U);
    CHECK(context->dotCellCurrentCells == current);
    CHECK(context->dotCellPreviousCells == previous);
    CHECK(context->dotCellScaled.data == scaled);
    CHECK(context->dotCellFrame.data == frame);

    capture.size = 0U;
    CHECK(context->backend->Draw(context, (const Image *)firstImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size == 0U);
    CHECK(context->dotCellLastOutputBytes == 0U);

    CHECK(context->backend->Draw(context, (const Image *)secondImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size > 0U);
    CHECK(context->dotCellLastOutputBytes == capture.size);
    CHECK(context->dotCellCurrentCells == current);
    CHECK(context->dotCellPreviousCells == previous);
    CHECK(context->dotCellScaled.data == scaled);
    CHECK(context->dotCellFrame.data == frame);

    capture.size = 0U;
    context->occlusions.inlineRects[0] = (termage_rect){0U, 0U, 1U, 1U};
    context->occlusions.count = 1U;
    CHECK(context->backend->Draw(context, (const Image *)firstImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size > 0U);
    CHECK(CaptureHasText(&capture, "\x1b"
                                   "8\x1b[2C"));

    context->rendererSubmitting = false;
    CHECK(context->backend->Draw(context, (const Image *)secondImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size > 0U);
    CHECK(context->dotCellCurrentCells == current);
    CHECK(context->dotCellPreviousCells == previous);
    CHECK(context->dotCellScaled.data == scaled);
    CHECK(context->dotCellFrame.data == frame);

    context->backend->StopSession(context);
    CHECK(context->dotCellCurrentCells == NULL);
    CHECK(context->dotCellPreviousCells == NULL);
    CHECK(context->dotCellScaled.data == NULL);
    CHECK(context->dotCellFrame.data == NULL);
    CHECK(context->backend->PrepareSession(context) == TERMAGE_STATUS_OK);
    CHECK(!context->dotCellPreviousValid);
    context->rendererSubmitting = true;
    capture.size = 0U;
    CHECK(context->backend->Draw(context, (const Image *)firstImage, &placement)
          == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.size > 0U);
    context->backend->StopSession(context);
    termage_image_destroy(firstImage);
    termage_image_destroy(secondImage);
    termage_context_destroy(publicContext);
    free(capture.data);
    return 0;
}

static int CaptureHasText(const Capture *capture, const char *text)
{
    size_t needle = strlen(text);
    size_t i;

    if (needle == 0U || needle > capture->size)
        return 0;
    for (i = 0U; i + needle <= capture->size; ++i)
    {
        if (memcmp(capture->data + i, text, needle) == 0)
            return 1;
    }
    return 0;
}

static int TestGifWebpFixtures(void)
{
    static const char *const k_prefixes[] = {"tests/fixtures/", "../tests/fixtures/",
                                             "../../tests/fixtures/"};
    static const char *const k_stills[] = {"gif/basic.gif", "gif/transparent.gif",
                                           "webp/one_pixel_lossless.webp", "webp/lossy_alpha.webp"};
    size_t index;

    for (index = 0U; index < sizeof k_stills / sizeof k_stills[0]; ++index)
    {
        Capture capture = {0};
        uint8_t *data = NULL;
        size_t size = 0U;
        size_t prefix;
        int loaded = -1;
        termage_config config;
        termage_context *context = NULL;
        termage_image *image = NULL;
        termage_placement placement;

        memset(&config, 0, sizeof config);
        config.write_fd = -1;
        config.write_fn = CaptureWrite;
        config.write_user_data = &capture;
        config.protocol_override = TERMAGE_PROTOCOL_DOT_CELL;
        config.color_depth_hint = 24;
        config.background_rgba = 0xFF000000U;

        for (prefix = 0U; prefix < sizeof k_prefixes / sizeof k_prefixes[0]; ++prefix)
        {
            char path[256];
            int length = snprintf(path, sizeof path, "%s%s", k_prefixes[prefix], k_stills[index]);

            if (length > 0 && (size_t)length < sizeof path
                && File_Read(path, &data, &size) == TERMAGE_STATUS_OK)
            {
                loaded = 0;
                break;
            }
        }

        CHECK(loaded == 0);
        CHECK(termage_context_create(&context, &config) == TERMAGE_STATUS_OK);
        {
            Context *internal = (Context *)context;

            internal->metrics.cell_width_px = 1U;
            internal->metrics.cell_height_px = 2U;
            internal->metrics.grid_cols = 80U;
            internal->metrics.grid_rows = 24U;
            internal->metricsExact = true;
        }
        CHECK(termage_image_load(context, data, size, &image) == TERMAGE_STATUS_OK);
        memset(&placement, 0, sizeof placement);
        placement.cols = 1U;
        placement.rows = 1U;
        placement.halign = -1;
        placement.valign = -1;
        CHECK(termage_draw(context, image, &placement) == TERMAGE_STATUS_OK);
        CHECK(termage_flush(context) == TERMAGE_STATUS_OK);
        CHECK(capture.size > 0U);
        CHECK(capture.data[0] == 0x1bU);
        free(capture.data);
        termage_image_destroy(image);
        termage_context_destroy(context);
        free(data);
    }

    {
        static const char *const k_anims[] = {"gif/animated.gif", "webp/animated.webp"};

        for (index = 0U; index < sizeof k_anims / sizeof k_anims[0]; ++index)
        {
            Capture capture = {0};
            uint8_t *data = NULL;
            size_t size = 0U;
            size_t prefix;
            int loaded = -1;
            termage_config config;
            termage_context *context = NULL;
            termage_animation *animation = NULL;
            termage_placement placement;
            uint64_t nextDue = 0U;
            int isWebp = strstr(k_anims[index], ".webp") != NULL;

            memset(&config, 0, sizeof config);
            config.write_fd = -1;
            config.write_fn = CaptureWrite;
            config.write_user_data = &capture;
            config.protocol_override = TERMAGE_PROTOCOL_DOT_CELL;
            config.color_depth_hint = 24;
            config.background_rgba = 0xFF000000U;

            for (prefix = 0U; prefix < sizeof k_prefixes / sizeof k_prefixes[0]; ++prefix)
            {
                char path[256];
                int length =
                    snprintf(path, sizeof path, "%s%s", k_prefixes[prefix], k_anims[index]);

                if (length > 0 && (size_t)length < sizeof path
                    && File_Read(path, &data, &size) == TERMAGE_STATUS_OK)
                {
                    loaded = 0;
                    break;
                }
            }

            CHECK(loaded == 0);
            CHECK(termage_context_create(&context, &config) == TERMAGE_STATUS_OK);
            {
                Context *internal = (Context *)context;

                internal->metrics.cell_width_px = 1U;
                internal->metrics.cell_height_px = 2U;
                internal->metrics.grid_cols = 80U;
                internal->metrics.grid_rows = 24U;
                internal->metricsExact = true;
            }
            if (isWebp)
            {
                CHECK(termage_animation_load_webp(context, data, size, &animation)
                      == TERMAGE_STATUS_OK);
            }
            else
            {
                CHECK(termage_animation_load_gif(context, data, size, &animation)
                      == TERMAGE_STATUS_OK);
            }
            memset(&placement, 0, sizeof placement);
            placement.cols = 2U;
            placement.rows = 2U;
            placement.halign = -1;
            placement.valign = -1;
            CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
            CHECK(capture.size > 0U);
            CHECK(CaptureHasText(&capture, "\x1b"
                                           "8"));
            CHECK(!CaptureHasText(&capture, "\x1b[1;1H"));
            CHECK(!CaptureHasText(&capture, "\n"));
            CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
            CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
            termage_animation_destroy(animation);
            termage_context_destroy(context);
            free(capture.data);
            free(data);
        }
    }

    return 0;
}

int main(void)
{
    if (TestDarkAndBright() != 0 || TestThresholdBitmapAndLitAverage() != 0
        || TestPresetAndExtraDither() != 0 || TestStandalonePaddingCursorOrigin() != 0
        || TestZeroPaddingCenteredPlacement() != 0
        || TestPreparedSessionBuffersAndDiff(TERMAGE_CELL_DITHER_OFF) != 0
        || TestPreparedSessionBuffersAndDiff(TERMAGE_CELL_DITHER_FS) != 0
        || TestGifWebpFixtures() != 0)
        return 1;
    return 0;
}
