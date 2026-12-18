#include "backends/blockfit.h"
#include "codec/codec.h"
#include "core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (!(cond))                                                                               \
        {                                                                                          \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);                       \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

typedef struct Capture
{
    uint8_t data[4096];
    size_t count;
} Capture;

static int GoldenEquals(const char *name, const uint8_t *actual, size_t actualSize)
{
    char path[256];
    FILE *file;
    long size;
    uint8_t bytes[4096];

    if (snprintf(path, sizeof path, "tests/fixtures/blockfit/%s", name) < 0)
        return 0;
    file = fopen(path, "rb");
    if (file == NULL)
        return 0;
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0
        || (size_t)size > sizeof bytes || fread(bytes, 1U, (size_t)size, file) != (size_t)size)
    {
        fclose(file);
        return 0;
    }
    fclose(file);
    return (size_t)size == actualSize && memcmp(bytes, actual, actualSize) == 0;
}

static int CaptureWrite(void *userData, const void *data, size_t size)
{
    Capture *capture = userData;
    if (size > sizeof capture->data - capture->count)
        return 1;
    memcpy(capture->data + capture->count, data, size);
    capture->count += size;
    return 0;
}

static int CaptureContainsCString(const Capture *capture, const char *text)
{
    size_t needle = strlen(text);
    size_t i;

    if (needle == 0U || needle > capture->count)
        return 0;
    for (i = 0U; i + needle <= capture->count; ++i)
    {
        if (memcmp(capture->data + i, text, needle) == 0)
            return 1;
    }
    return 0;
}

static uint32_t Popcount(uint64_t mask)
{
    uint32_t count = 0U;
    while (mask != 0U)
    {
        count += (uint32_t)(mask & 1U);
        mask >>= 1U;
    }
    return count;
}

static int TestCandidates(void)
{
    static const uint8_t documentedCoverage[28] = {0U,  64U, 32U, 32U, 32U, 32U, 16U, 16U, 16U, 16U,
                                                   32U, 32U, 8U,  16U, 24U, 32U, 40U, 48U, 56U, 8U,
                                                   16U, 24U, 40U, 48U, 56U, 16U, 32U, 48U};
    const BlockfitGlyph *minimal;
    const BlockfitGlyph *standard;
    const BlockfitGlyph *full;
    const BlockfitGlyph *repeated;
    size_t minimalCount = Blockfit_GetCandidates(TERMAGE_BLOCKFIT_GLYPHS_MINIMAL, &minimal);
    size_t standardCount = Blockfit_GetCandidates(TERMAGE_BLOCKFIT_GLYPHS_STANDARD, &standard);
    size_t fullCount = Blockfit_GetCandidates(TERMAGE_BLOCKFIT_GLYPHS_FULL, &full);
    size_t index;

    CHECK(minimalCount == 12U);
    CHECK(standardCount == 25U);
    CHECK(fullCount == 28U);
    CHECK(Blockfit_GetCandidates(TERMAGE_BLOCKFIT_GLYPHS_MINIMAL, &repeated) == minimalCount);
    CHECK(repeated == minimal);
    CHECK(Backend_Get(TERMAGE_PROTOCOL_BLOCKFIT) == Blockfit_GetVTable());
    for (index = 0U; index < fullCount; ++index)
    {
        CHECK(full[index].coverage == documentedCoverage[index]);
        CHECK(full[index].coverage == Popcount(full[index].mask));
    }
    for (index = 0U; index < minimalCount; ++index)
    {
        CHECK(minimal[index].coverage == Popcount(minimal[index].mask));
        CHECK(minimal[index].codepoint == standard[index].codepoint);
    }
    for (index = 0U; index < standardCount; ++index)
    {
        CHECK(standard[index].coverage == Popcount(standard[index].mask));
        CHECK(standard[index].codepoint == full[index].codepoint);
    }
    return 0;
}

static int TestExactTruecolorAndGolden(void)
{
    static const char expected[] = "\x1b[38;2;0;0;0;48;2;255;0;0m \x1b[0m\n";
    uint8_t pixels[8U * 8U * 4U];
    termage_config config;
    termage_context *publicContext = NULL;
    termage_image *publicImage = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    const BackendVTable *backend = Blockfit_GetVTable();
    size_t index;

    for (index = 0U; index < 64U; ++index)
    {
        pixels[index * 4U] = 255U;
        pixels[index * 4U + 1U] = 0U;
        pixels[index * 4U + 2U] = 0U;
        pixels[index * 4U + 3U] = 255U;
    }
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 1U;
    context->metrics.grid_cols = 80U;
    context->metrics.grid_rows = 24U;
    context->metricsExact = true;
    CHECK(termage_image_create_rgba(publicContext, pixels, 8U, 8U, 32U, &publicImage)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_draw(publicContext, publicImage, &placement) == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.count == sizeof expected - 1U);
    CHECK(memcmp(capture.data, expected, sizeof expected - 1U) == 0);
    CHECK(GoldenEquals("truecolor_uniform_tie_1x1.bin", capture.data, capture.count));
    CHECK(backend->capabilities.cellText);
    termage_image_destroy(publicImage);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestGlyphClassFixture(void)
{
    static const uint32_t codepoints[6] = {0x258CU, 0x2580U, 0x2598U, 0x259AU, 0x2581U, 0x2591U};
    static const char expected[] =
        "\x1b[38;2;255;0;0;48;2;0;0;0m"
        "\xE2\x96\x8C\xE2\x96\x80\xE2\x96\x98\xE2\x96\x9A\xE2\x96\x81\xE2\x96\x91"
        "\x1b[0m\n";
    const BlockfitGlyph *candidates;
    size_t candidateCount = Blockfit_GetCandidates(TERMAGE_BLOCKFIT_GLYPHS_FULL, &candidates);
    uint8_t pixels[48U * 8U * 4U];
    termage_config config;
    termage_context *publicContext = NULL;
    termage_image *publicImage = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    size_t classIndex;

    memset(pixels, 0, sizeof pixels);
    for (classIndex = 0U; classIndex < 6U; ++classIndex)
    {
        size_t candidateIndex;
        const BlockfitGlyph *glyph = NULL;
        for (candidateIndex = 0U; candidateIndex < candidateCount; ++candidateIndex)
        {
            if (candidates[candidateIndex].codepoint == codepoints[classIndex])
            {
                glyph = &candidates[candidateIndex];
                break;
            }
        }
        CHECK(glyph != NULL);
        for (uint32_t y = 0U; y < 8U; ++y)
        {
            for (uint32_t x = 0U; x < 8U; ++x)
            {
                size_t pixelIndex = ((size_t)y * 48U + classIndex * 8U + x) * 4U;
                bool foreground = (glyph->mask & (UINT64_C(1) << (y * 8U + x))) != 0U;
                pixels[pixelIndex] = foreground ? 255U : 0U;
                pixels[pixelIndex + 3U] = 255U;
            }
        }
    }
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    config.blockfit_glyphs = TERMAGE_BLOCKFIT_GLYPHS_FULL;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 1U;
    context->metricsExact = true;
    CHECK(termage_image_create_rgba(publicContext, pixels, 48U, 8U, 192U, &publicImage)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 6U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_draw(publicContext, publicImage, &placement) == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.count == sizeof expected - 1U);
    CHECK(memcmp(capture.data, expected, sizeof expected - 1U) == 0);
    CHECK(GoldenEquals("truecolor_classes_6x1.bin", capture.data, capture.count));
    termage_image_destroy(publicImage);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestGridTwoMatchesHalfblockAndLimits(void)
{
    static const char expected[] = "\x1b[38;2;255;0;0;48;2;0;0;255m\xE2\x96\x80\x1b[0m\n";
    uint8_t pixels[16U] = {255U, 0U, 0U,   255U, 255U, 0U, 0U,   255U,
                           0U,   0U, 255U, 255U, 0U,   0U, 255U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_image *publicImage = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    config.blockfit_grid = 2U;
    config.blockfit_glyphs = TERMAGE_BLOCKFIT_GLYPHS_MINIMAL;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metrics.grid_cols = 80U;
    context->metrics.grid_rows = 24U;
    context->metricsExact = true;
    CHECK(termage_image_create_rgba(publicContext, pixels, 2U, 2U, 8U, &publicImage)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_draw(publicContext, publicImage, &placement) == TERMAGE_STATUS_OK);
    CHECK(termage_flush(publicContext) == TERMAGE_STATUS_OK);
    CHECK(capture.count == sizeof expected - 1U);
    CHECK(memcmp(capture.data, expected, sizeof expected - 1U) == 0);
    placement.cols = TERMAGE_MAX_IMAGE_DIMENSION + 1U;
    CHECK(termage_draw(publicContext, publicImage, &placement) == TERMAGE_STATUS_INVALID_ARGUMENT);
    termage_image_destroy(publicImage);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestSessionStableFrame(void)
{
    uint8_t pixels[4U] = {20U, 30U, 40U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_animation *animation = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    uint64_t nextDue = 0U;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metricsExact = true;
    CHECK(termage_animation_create(publicContext, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 1U, 1U, 4U, 10U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 1U, 1U, 4U, 10U) == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitPreviousValid);
    CHECK(capture.count > 0U);
    capture.count = 0U;
    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitFrame.count == 0U);
    CHECK(capture.count == 0U);
    CHECK(context->blockfitFittedCells == 0U);
    CHECK(context->blockfitReusedCells == 1U);
    CHECK(context->blockfitSkippedProtectedCells == 0U);
    CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
    termage_animation_destroy(animation);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestSessionProtectedCellsAreNotFitted(void)
{
    uint8_t pixels[8U] = {20U, 30U, 40U, 255U, 60U, 70U, 80U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_animation *animation = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    uint64_t nextDue = 0U;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    config.blockfit_grid = 2U;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metricsExact = true;
    context->occlusions.inlineRects[0] = (termage_rect){0U, 0U, 2U, 1U};
    context->occlusions.count = 1U;
    CHECK(termage_animation_create(publicContext, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 2U, 1U, 8U, 10U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 2U, 1U, 8U, 10U) == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 2U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitFittedCells == 0U);
    CHECK(context->blockfitSkippedProtectedCells == 2U);
    CHECK(context->blockfitReusedCells == 0U);
    context->occlusions.inlineRects[0] = (termage_rect){0U, 0U, 1U, 1U};
    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitFittedCells == 1U);
    CHECK(context->blockfitSkippedProtectedCells == 1U);
    CHECK(context->blockfitReusedCells == 0U);
    CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
    termage_animation_destroy(animation);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestDitherDisablesSampleReuse(void)
{
    uint8_t pixels[4U] = {20U, 30U, 40U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_animation *animation = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    uint64_t nextDue = 0U;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    config.cell_dither = TERMAGE_CELL_DITHER_FS;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metricsExact = true;
    CHECK(termage_animation_create(publicContext, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 1U, 1U, 4U, 10U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, pixels, 1U, 1U, 4U, 10U) == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    capture.count = 0U;
    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitFittedCells == 1U);
    CHECK(context->blockfitReusedCells == 0U);
    CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
    termage_animation_destroy(animation);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestSessionReusesOnlyUnchangedSamples(void)
{
    uint8_t firstFrame[8U] = {20U, 30U, 40U, 255U, 60U, 70U, 80U, 255U};
    uint8_t secondFrame[8U] = {20U, 30U, 40U, 255U, 90U, 100U, 110U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_animation *animation = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    uint64_t nextDue = 0U;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    config.blockfit_grid = 2U;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metricsExact = true;
    CHECK(termage_animation_create(publicContext, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, firstFrame, 2U, 1U, 8U, 10U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, secondFrame, 2U, 1U, 8U, 10U)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 2U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitFittedCells == 1U);
    CHECK(context->blockfitReusedCells == 1U);
    CHECK(context->blockfitSkippedProtectedCells == 0U);
    CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
    termage_animation_destroy(animation);
    termage_context_destroy(publicContext);
    return 0;
}

static int TestOneShotPreservesPreparedSession(void)
{
    uint8_t firstFrame[4U] = {20U, 30U, 40U, 255U};
    uint8_t secondFrame[4U] = {40U, 30U, 20U, 255U};
    termage_config config;
    termage_context *publicContext = NULL;
    termage_animation *animation = NULL;
    termage_image *publicImage = NULL;
    termage_placement placement;
    Capture capture = {{0U}, 0U};
    Context *context;
    uint64_t nextDue = 0U;

    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = &capture;
    config.protocol_override = TERMAGE_PROTOCOL_BLOCKFIT;
    config.color_depth_hint = 24;
    CHECK(termage_context_create(&publicContext, &config) == TERMAGE_STATUS_OK);
    context = (Context *)publicContext;
    context->metrics.cell_width_px = 1U;
    context->metrics.cell_height_px = 2U;
    context->metricsExact = true;
    CHECK(termage_animation_create(publicContext, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, firstFrame, 1U, 1U, 4U, 10U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, secondFrame, 1U, 1U, 4U, 10U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_image_create_rgba(publicContext, firstFrame, 1U, 1U, 4U, &publicImage)
          == TERMAGE_STATUS_OK);
    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.halign = -1;
    placement.valign = -1;
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitSessionPrepared);
    CHECK(termage_draw(publicContext, publicImage, &placement) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitSessionPrepared);
    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    CHECK(context->blockfitSessionPrepared);
    CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
    termage_image_destroy(publicImage);
    termage_animation_destroy(animation);
    termage_context_destroy(publicContext);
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
        Capture capture;
        uint8_t *data = NULL;
        size_t size = 0U;
        size_t prefix;
        int loaded = -1;
        termage_config config;
        termage_context *context = NULL;
        termage_image *image = NULL;
        termage_placement placement;

        memset(&capture, 0, sizeof capture);
        memset(&config, 0, sizeof config);
        config.write_fd = -1;
        config.write_fn = CaptureWrite;
        config.write_user_data = &capture;
        config.protocol_override = (int)TERMAGE_PROTOCOL_BLOCKFIT;
        config.color_depth_hint = 24;
        config.background_rgba = 0xFF000000u;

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
            Context *ctx = (Context *)context;

            ctx->metrics.cell_width_px = 1U;
            ctx->metrics.cell_height_px = 2U;
            ctx->metrics.grid_cols = 80U;
            ctx->metrics.grid_rows = 24U;
            ctx->metricsExact = true;
        }
        CHECK(termage_image_load(context, data, size, &image) == TERMAGE_STATUS_OK);
        memset(&placement, 0, sizeof placement);
        placement.cols = 1U;
        placement.rows = 1U;
        placement.halign = -1;
        placement.valign = -1;
        CHECK(termage_draw(context, image, &placement) == TERMAGE_STATUS_OK);
        CHECK(termage_flush(context) == TERMAGE_STATUS_OK);
        CHECK(capture.count > 0U);
        CHECK(CaptureContainsCString(&capture, "\x1b["));
        termage_image_destroy(image);
        termage_context_destroy(context);
        free(data);
    }

    {
        static const char *const k_anims[] = {"gif/animated.gif", "webp/animated.webp"};

        for (index = 0U; index < sizeof k_anims / sizeof k_anims[0]; ++index)
        {
            Capture capture;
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

            memset(&capture, 0, sizeof capture);
            memset(&config, 0, sizeof config);
            config.write_fd = -1;
            config.write_fn = CaptureWrite;
            config.write_user_data = &capture;
            config.protocol_override = (int)TERMAGE_PROTOCOL_BLOCKFIT;
            config.color_depth_hint = 24;
            config.background_rgba = 0xFF000000u;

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
                Context *ctx = (Context *)context;

                ctx->metrics.cell_width_px = 1U;
                ctx->metrics.cell_height_px = 2U;
                ctx->metrics.grid_cols = 80U;
                ctx->metrics.grid_rows = 24U;
                ctx->metricsExact = true;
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
            CHECK(capture.count > 0U);
            CHECK(CaptureContainsCString(&capture, "\x1b"
                                                   "8"));
            CHECK(!CaptureContainsCString(&capture, "\x1b[1;1H"));
            CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
            CHECK(termage_animation_stop(animation) == TERMAGE_STATUS_OK);
            termage_animation_destroy(animation);
            termage_context_destroy(context);
            free(data);
        }
    }

    return 0;
}

int main(void)
{
    CHECK(TestCandidates() == 0);
    CHECK(TestExactTruecolorAndGolden() == 0);
    CHECK(TestGlyphClassFixture() == 0);
    CHECK(TestGridTwoMatchesHalfblockAndLimits() == 0);
    CHECK(TestSessionStableFrame() == 0);
    CHECK(TestSessionProtectedCellsAreNotFitted() == 0);
    CHECK(TestDitherDisablesSampleReuse() == 0);
    CHECK(TestSessionReusesOnlyUnchangedSamples() == 0);
    CHECK(TestOneShotPreservesPreparedSession() == 0);
    CHECK(TestGifWebpFixtures() == 0);
    return 0;
}
