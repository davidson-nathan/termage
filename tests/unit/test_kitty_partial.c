#define _POSIX_C_SOURCE 200809L

/* Plan 130 Unit 5: Kitty partial-frame editing (strategy C). */

#include "core.h"
#include "kitty_anim_parser.h"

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
    uint8_t *data;
    size_t capacity;
    size_t count;
    int calls;
} Capture;

static int CaptureWrite(void *userData, const void *data, size_t size)
{
    Capture *capture = userData;
    uint8_t *grown;

    if (size > 0 && data == NULL)
    {
        return 1;
    }

    if (capture->count + size > capture->capacity)
    {
        size_t need = capture->count + size;
        size_t cap = capture->capacity == 0 ? 256 : capture->capacity;

        while (cap < need)
        {
            cap *= 2;
        }

        grown = realloc(capture->data, cap);

        if (grown == NULL)
        {
            return 1;
        }

        capture->data = grown;
        capture->capacity = cap;
    }

    if (size > 0)
    {
        memcpy(capture->data + capture->count, data, size);
        capture->count += size;
    }

    capture->calls += 1;
    return 0;
}

static void CaptureClear(Capture *capture)
{
    capture->count = 0;
    capture->calls = 0;
}

static void CaptureFree(Capture *capture)
{
    free(capture->data);
    memset(capture, 0, sizeof *capture);
}

static int CaptureContainsCString(const Capture *capture, const char *text)
{
    size_t needle;
    size_t i;

    if (capture == NULL || text == NULL)
    {
        return 0;
    }

    needle = strlen(text);

    if (needle == 0 || needle > capture->count)
    {
        return 0;
    }

    for (i = 0; i + needle <= capture->count; ++i)
    {
        if (memcmp(capture->data + i, text, needle) == 0)
        {
            return 1;
        }
    }

    return 0;
}

static uint64_t CaptureHash(const Capture *capture)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t index;

    for (index = 0U; index < capture->count; ++index)
    {
        hash ^= capture->data[index];
        hash *= UINT64_C(1099511628211);
    }

    return hash;
}

static void FillOpaque(uint8_t *pixels, uint32_t width, uint32_t height, uint8_t r, uint8_t g,
                       uint8_t b)
{
    size_t i;
    size_t count = (size_t)width * (size_t)height;

    for (i = 0; i < count; ++i)
    {
        pixels[i * 4U + 0U] = r;
        pixels[i * 4U + 1U] = g;
        pixels[i * 4U + 2U] = b;
        pixels[i * 4U + 3U] = 255U;
    }
}

static void FillRectOpaque(uint8_t *pixels, uint32_t canvasW, uint32_t x, uint32_t y, uint32_t w,
                           uint32_t h, uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t row;
    uint32_t col;

    for (row = 0U; row < h; ++row)
    {
        for (col = 0U; col < w; ++col)
        {
            uint8_t *px = pixels + ((size_t)(y + row) * (size_t)canvasW + (size_t)(x + col)) * 4U;

            px[0] = r;
            px[1] = g;
            px[2] = b;
            px[3] = 255U;
        }
    }
}

static void FillRectTransparent(uint8_t *pixels, uint32_t canvasW, uint32_t x, uint32_t y,
                                uint32_t w, uint32_t h)
{
    uint32_t row;
    uint32_t col;

    for (row = 0U; row < h; ++row)
    {
        for (col = 0U; col < w; ++col)
        {
            uint8_t *px = pixels + ((size_t)(y + row) * (size_t)canvasW + (size_t)(x + col)) * 4U;

            px[3] = 0U;
        }
    }
}

static termage_placement DefaultPlacement(void)
{
    termage_placement placement;

    memset(&placement, 0, sizeof placement);
    placement.cols = 1U;
    placement.rows = 1U;
    placement.preserve_aspect = 0;
    placement.halign = -1;
    placement.valign = -1;
    return placement;
}

static int SetupCtx(termage_context **context, Capture *capture)
{
    termage_config config;
    Context *ctx;

    memset(capture, 0, sizeof *capture);
    memset(&config, 0, sizeof config);
    config.write_fd = -1;
    config.write_fn = CaptureWrite;
    config.write_user_data = capture;
    config.protocol_override = (int)TERMAGE_PROTOCOL_KITTY_GRAPHICS;

    if (termage_context_create(context, &config) != TERMAGE_STATUS_OK)
    {
        return -1;
    }

    ctx = (Context *)*context;
    ctx->metrics.cell_width_px = 8U;
    ctx->metrics.cell_height_px = 16U;
    ctx->metrics.grid_cols = 80U;
    ctx->metrics.grid_rows = 24U;
    ctx->metricsExact = true;
    ctx->probeResolvedMask = 0;
    unsetenv("TERMAGE_KITTY_GRAPHICS_VERBOSE");
    unsetenv("TERMAGE_KITTY_ANIM_ZLIB_LEVEL");
    return 0;
}

static int PlayFiniteDirect(termage_animation *animation, Capture *capture, bool zlib, bool partial)
{
    Animation *internal = (Animation *)animation;
    Context *ctx;
    termage_placement placement = DefaultPlacement();

    if (internal == NULL || internal->context == NULL)
    {
        return -1;
    }

    ctx = internal->context;
    internal->placement = placement;
    internal->hasPlacement = true;

    if (Context_ResolveBackend(ctx) != TERMAGE_STATUS_OK)
    {
        return -1;
    }

    ctx->capabilities.kittyZlib = zlib;
    ctx->capabilities.kittyGraphicsPartialFrames = partial;

    if (AnimationRenderer_Prepare(internal) != TERMAGE_STATUS_OK)
    {
        return -1;
    }

    CaptureClear(capture);
    return KittyGraphicsAnim_Play(internal) == TERMAGE_STATUS_OK ? 0 : -1;
}

static size_t SumActionPayload(const KittyAnimCommand *commands, size_t count,
                               KittyAnimAction action)
{
    size_t i;
    size_t total = 0U;

    for (i = 0U; i < count; ++i)
    {
        if (commands[i].action == action)
        {
            total += commands[i].payloadSize;
        }
    }

    return total;
}

static const KittyAnimCommand *FirstFrameTransmit(const KittyAnimCommand *commands, size_t count)
{
    size_t i;

    for (i = 0U; i < count; ++i)
    {
        if (commands[i].action == KITTY_ANIM_ACTION_F
            && (i == 0U || !commands[i - 1U].continuation))
        {
            return &commands[i];
        }
    }

    return NULL;
}

static int TestDirtyAnalyzerSmallRegion(void)
{
    enum
    {
        W = 8,
        H = 8
    };
    uint8_t prev[(size_t)W * (size_t)H * 4U];
    uint8_t curr[(size_t)W * (size_t)H * 4U];
    KittyAnimDirtyRect rect;

    FillOpaque(prev, (uint32_t)W, (uint32_t)H, 10U, 20U, 30U);
    memcpy(curr, prev, sizeof curr);
    FillRectOpaque(curr, (uint32_t)W, 2U, 3U, 2U, 1U, 40U, 50U, 60U);

    KittyGraphicsAnim_AnalyzeDirtyRect(prev, curr, (uint32_t)W, (uint32_t)H, &rect);
    CHECK(rect.x == 2U);
    CHECK(rect.y == 3U);
    CHECK(rect.w == 2U);
    CHECK(rect.h == 1U);
    CHECK(rect.changedPixels == 2U);
    return 0;
}

static int TestDirtyAnalyzerIdentical(void)
{
    enum
    {
        W = 4,
        H = 4
    };
    uint8_t prev[(size_t)W * (size_t)H * 4U];
    uint8_t curr[(size_t)W * (size_t)H * 4U];
    KittyAnimDirtyRect rect;

    FillOpaque(prev, (uint32_t)W, (uint32_t)H, 1U, 2U, 3U);
    memcpy(curr, prev, sizeof curr);
    KittyGraphicsAnim_AnalyzeDirtyRect(prev, curr, (uint32_t)W, (uint32_t)H, &rect);
    CHECK(rect.w == 0U || rect.h == 0U);
    CHECK(rect.changedPixels == 0U);
    return 0;
}

static void AnalyzeDirtyRectReference(const uint8_t *prevRgba, const uint8_t *currRgba,
                                      uint32_t width, uint32_t height, KittyAnimDirtyRect *outRect)
{
    uint32_t minX;
    uint32_t minY;
    uint32_t maxX;
    uint32_t maxY;
    uint64_t changed = 0U;
    uint32_t row;
    uint32_t col;

    if (outRect == NULL)
    {
        return;
    }

    memset(outRect, 0, sizeof *outRect);

    if (prevRgba == NULL || currRgba == NULL || width == 0U || height == 0U
        || width > TERMAGE_MAX_IMAGE_DIMENSION || height > TERMAGE_MAX_IMAGE_DIMENSION
        || (uint64_t)width * (uint64_t)height > TERMAGE_MAX_IMAGE_PIXELS)
    {
        return;
    }

    minX = width;
    minY = height;
    maxX = 0U;
    maxY = 0U;

    for (row = 0U; row < height; ++row)
    {
        const uint8_t *prevRow = prevRgba + (size_t)row * (size_t)width * 4U;
        const uint8_t *currRow = currRgba + (size_t)row * (size_t)width * 4U;

        for (col = 0U; col < width; ++col)
        {
            const uint8_t *prevPixel = prevRow + (size_t)col * 4U;
            const uint8_t *currPixel = currRow + (size_t)col * 4U;

            if (prevPixel[0] != currPixel[0] || prevPixel[1] != currPixel[1]
                || prevPixel[2] != currPixel[2] || prevPixel[3] != currPixel[3])
            {
                if (changed == UINT32_MAX)
                {
                    return;
                }

                ++changed;
                if (col < minX)
                {
                    minX = col;
                }
                if (row < minY)
                {
                    minY = row;
                }
                if (col > maxX)
                {
                    maxX = col;
                }
                if (row > maxY)
                {
                    maxY = row;
                }
            }
        }
    }

    if (changed != 0U)
    {
        outRect->x = minX;
        outRect->y = minY;
        outRect->w = (maxX - minX) + 1U;
        outRect->h = (maxY - minY) + 1U;
        outRect->changedPixels = (uint32_t)changed;
    }
}

static int CheckDirtyRectEquivalent(const uint8_t *prev, const uint8_t *curr, uint32_t width,
                                    uint32_t height)
{
    KittyAnimDirtyRect actual;
    KittyAnimDirtyRect expected;

    KittyGraphicsAnim_AnalyzeDirtyRect(prev, curr, width, height, &actual);
    AnalyzeDirtyRectReference(prev, curr, width, height, &expected);
    CHECK(actual.x == expected.x);
    CHECK(actual.y == expected.y);
    CHECK(actual.w == expected.w);
    CHECK(actual.h == expected.h);
    CHECK(actual.changedPixels == expected.changedPixels);
    return 0;
}

static int TestDirtyAnalyzerReferenceEquivalence(void)
{
    static const uint32_t widths[] = {1U, 3U, 17U, 64U};
    enum
    {
        FIXTURES_PER_WIDTH = 6,
        MAX_WIDTH = 64,
        MAX_HEIGHT = 13
    };
    uint8_t prev[(size_t)MAX_WIDTH * (size_t)MAX_HEIGHT * 4U];
    uint8_t curr[(size_t)MAX_WIDTH * (size_t)MAX_HEIGHT * 4U];
    size_t widthIndex;

    for (widthIndex = 0U; widthIndex < sizeof widths / sizeof widths[0]; ++widthIndex)
    {
        uint32_t width = widths[widthIndex];
        uint32_t fixture;

        for (fixture = 0U; fixture < FIXTURES_PER_WIDTH; ++fixture)
        {
            uint32_t height = 3U + fixture * 2U;
            uint32_t row;
            uint32_t col;
            size_t bytes = (size_t)width * (size_t)height * 4U;

            for (row = 0U; row < height; ++row)
            {
                for (col = 0U; col < width; ++col)
                {
                    size_t offset = ((size_t)row * (size_t)width + (size_t)col) * 4U;
                    uint32_t seed =
                        (uint32_t)(widthIndex * 31U + fixture * 13U + row * 7U + col * 3U);

                    prev[offset] = (uint8_t)seed;
                    prev[offset + 1U] = (uint8_t)(seed + 1U);
                    prev[offset + 2U] = (uint8_t)(seed + 2U);
                    prev[offset + 3U] = (uint8_t)(seed + 3U);
                }
            }
            memcpy(curr, prev, bytes);

            switch (fixture)
            {
            case 0U:
                break;
            case 1U:
                for (row = 0U; row < height; ++row)
                {
                    for (col = 0U; col < width; ++col)
                    {
                        curr[((size_t)row * (size_t)width + (size_t)col) * 4U] ^= 0x80U;
                    }
                }
                break;
            case 2U:
                curr[0] ^= 0x01U;
                break;
            case 3U:
                curr[bytes - 4U] ^= 0x01U;
                break;
            case 4U:
                curr[((size_t)(height / 2U) * (size_t)width + (size_t)(width / 2U)) * 4U + 3U] ^=
                    0x01U;
                break;
            default:
                for (row = 0U; row < height; ++row)
                {
                    for (col = 0U; col < width; ++col)
                    {
                        if (((row * 5U + col * 7U + (uint32_t)widthIndex) % 4U) == 0U)
                        {
                            curr[((size_t)row * (size_t)width + (size_t)col) * 4U + 1U] ^= 0x40U;
                        }
                    }
                }
                break;
            }

            CHECK(CheckDirtyRectEquivalent(prev, curr, width, height) == 0);
        }
    }

    {
        uint8_t pixel[4] = {0U, 0U, 0U, 0U};
        KittyAnimDirtyRect rejected;

        CHECK(CheckDirtyRectEquivalent(pixel, pixel, TERMAGE_MAX_IMAGE_DIMENSION + 1U, 1U) == 0);
        memset(&rejected, 0xFF, sizeof rejected);
        KittyGraphicsAnim_AnalyzeDirtyRect(pixel, pixel, TERMAGE_MAX_IMAGE_DIMENSION + 1U, 1U,
                                           &rejected);
        CHECK(rejected.x == 0U && rejected.y == 0U && rejected.w == 0U && rejected.h == 0U
              && rejected.changedPixels == 0U);
    }

    return 0;
}

static int TestHeuristicDeterminism(void)
{
    bool first;
    bool second;
    KittyAnimDirtyRect a;
    KittyAnimDirtyRect b;
    enum
    {
        W = 6,
        H = 5
    };
    uint8_t prev[(size_t)W * (size_t)H * 4U];
    uint8_t curr[(size_t)W * (size_t)H * 4U];

    first = KittyGraphicsAnim_PartialIsCheaper(32U, 768U);
    second = KittyGraphicsAnim_PartialIsCheaper(32U, 768U);
    CHECK(first == second);
    CHECK(first);

    CHECK(!KittyGraphicsAnim_PartialIsCheaper(768U, 768U));
    CHECK(!KittyGraphicsAnim_PartialIsCheaper(700U, 768U));

    FillOpaque(prev, (uint32_t)W, (uint32_t)H, 9U, 8U, 7U);
    memcpy(curr, prev, sizeof curr);
    FillRectOpaque(curr, (uint32_t)W, 1U, 2U, 3U, 2U, 0U, 0U, 0U);
    KittyGraphicsAnim_AnalyzeDirtyRect(prev, curr, (uint32_t)W, (uint32_t)H, &a);
    KittyGraphicsAnim_AnalyzeDirtyRect(prev, curr, (uint32_t)W, (uint32_t)H, &b);
    CHECK(a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h);
    CHECK(a.changedPixels == b.changedPixels);
    CHECK(a.x == 1U && a.y == 2U && a.w == 3U && a.h == 2U);
    return 0;
}

static int TestParserRectXY(void)
{
    const char *apc = "\x1b_Ga=f,i=7,c=3,x=4,y=5,s=2,v=1,t=d,q=2;AAAA\x1b\\";
    KittyAnimCommand *commands = NULL;
    size_t count = 0;

    CHECK(KittyAnimParser_Parse((const uint8_t *)apc, strlen(apc), &commands, &count) == 0);
    CHECK(count == 1U);
    CHECK(commands[0].action == KITTY_ANIM_ACTION_F);
    CHECK(commands[0].imageId == 7U);
    CHECK(commands[0].cellCols == 3U);
    CHECK(commands[0].rectX == 4U);
    CHECK(commands[0].rectY == 5U);
    CHECK(commands[0].width == 2U);
    CHECK(commands[0].height == 1U);
    KittyAnimParser_Free(commands, count);
    return 0;
}

static int TestPartialTransmitFinite(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *frame;
    KittyAnimEncodeCounters encodeCounters;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 10U, 20U, 30U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 4U, 5U, 2U, 2U, 200U, 10U, 10U);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 80U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    encodeCounters = KittyGraphicsAnim_DebugGetEncodeCounters(((Animation *)animation)->renderer);
    CHECK(encodeCounters.opaqueScans == 3U);
    CHECK(encodeCounters.packs == 3U);
    CHECK(encodeCounters.compressions == 3U);

    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    CHECK(KittyAnimParser_ValidateChunking(commands, commandCount) == 0);
    CHECK(KittyAnimParser_CountTransmissions(commands, commandCount, KITTY_ANIM_ACTION_T) == 1U);
    CHECK(KittyAnimParser_CountTransmissions(commands, commandCount, KITTY_ANIM_ACTION_F) == 1U);

    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->rectX == 4U);
    CHECK(frame->rectY == 5U);
    CHECK(frame->width == 2U);
    CHECK(frame->height == 2U);
    CHECK(frame->cellCols == 1U); /* c=1, previous/root frame */
    CHECK(frame->gapMs == 80U);
    CHECK(frame->format == 24U);
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F) == 2U * 2U * 3U);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestPartialTransmitChunkHash(void)
{
    enum
    {
        W = 64,
        H = 64,
        RECT_W = 40,
        RECT_H = 40
    };
    uint8_t frame0[(size_t)W * H * 4U];
    uint8_t frame1[(size_t)W * H * 4U];
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0U;
    size_t payloadSize = 0U;
    uint64_t firstHash;
    size_t index;

    FillOpaque(frame0, W, H, 10U, 20U, 30U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, W, 7U, 9U, RECT_W, RECT_H, 90U, 80U, 70U);
    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, W, H, W * 4U, 40U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, W, H, W * 4U, 40U) == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    CHECK(KittyAnimParser_ValidateChunking(commands, commandCount) == 0);
    for (index = 0U; index < commandCount; ++index)
    {
        if (commands[index].action == KITTY_ANIM_ACTION_F)
        {
            payloadSize += commands[index].payloadSize;
        }
    }
    CHECK(payloadSize == (size_t)RECT_W * RECT_H * 3U);
    CHECK(KittyAnimParser_CountAction(commands, commandCount, KITTY_ANIM_ACTION_F) > 1U);
    CHECK(KittyAnimParser_CountTransmissions(commands, commandCount, KITTY_ANIM_ACTION_F) == 1U);
    firstHash = CaptureHash(&capture);
    CHECK(firstHash == UINT64_C(0x66375b947371dae3));
    KittyAnimParser_Free(commands, commandCount);
    commands = NULL;
    commandCount = 0U;

    CaptureClear(&capture);
    CHECK(KittyGraphicsAnim_Play((Animation *)animation) == TERMAGE_STATUS_OK);
    CHECK(CaptureHash(&capture) == firstHash);

    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestHeuristicChoosesPartialAndFull(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t small[(size_t)W * (size_t)H * 4U];
    uint8_t full[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *frame;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 1U, 2U, 3U);
    memcpy(small, frame0, sizeof small);
    FillRectOpaque(small, (uint32_t)W, 1U, 1U, 1U, 1U, 9U, 8U, 7U);
    FillOpaque(full, (uint32_t)W, (uint32_t)H, 4U, 5U, 6U);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, small, (uint32_t)W, (uint32_t)H, (uint32_t)W * 4U,
                                       40U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->width == 1U && frame->height == 1U);
    CHECK(frame->rectX == 1U && frame->rectY == 1U);
    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    animation = NULL;
    commands = NULL;
    commandCount = 0;

    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, full, (uint32_t)W, (uint32_t)H, (uint32_t)W * 4U,
                                       40U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->rectX == 0U && frame->rectY == 0U);
    CHECK(frame->width == (uint32_t)W);
    CHECK(frame->height == (uint32_t)H);
    CHECK(frame->cellCols == 0U); /* no c= on full-frame fallback */
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F)
          == (size_t)W * (size_t)H * 3U);
    CHECK(!CaptureContainsCString(&capture, ",x="));

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestPartialTransmitLive(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    termage_placement placement = DefaultPlacement();
    uint64_t nextDue = 0U;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    size_t afterPrepare;
    const KittyAnimCommand *frame;
    KittyAnimEncodeCounters encodeCounters;
    termage_frame_view view0 = TERMAGE_FRAME_VIEW_INIT;
    termage_frame_view view1 = TERMAGE_FRAME_VIEW_INIT;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 11U, 22U, 33U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 3U, 6U, 2U, 1U, 99U, 88U, 77U);

    view0.planes[0] = frame0;
    view0.strides[0] = (ptrdiff_t)W * 4;
    view0.width = (uint32_t)W;
    view0.height = (uint32_t)H;
    view0.plane_count = 1;
    view0.format = TERMAGE_PIXFMT_RGBA32;
    view1 = view0;
    view1.planes[0] = frame1;

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_push_frame_copy(animation, &view0, 0U, 10000000U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_push_frame_copy(animation, &view1, 10000000U, 10000000U)
          == TERMAGE_STATUS_OK);

    CaptureClear(&capture);
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    ((Context *)context)->capabilities.kittyZlib = false;
    afterPrepare = capture.count;

    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    encodeCounters = KittyGraphicsAnim_DebugGetEncodeCounters(((Animation *)animation)->renderer);
    CHECK(encodeCounters.opaqueScans == 2U);
    CHECK(encodeCounters.packs == 2U);
    CHECK(encodeCounters.compressions == 2U);
    {
        Capture suffix;

        memset(&suffix, 0, sizeof suffix);
        suffix.data = capture.data + afterPrepare;
        suffix.count = capture.count - afterPrepare;
        CHECK(CaptureContainsCString(&suffix, ",X=1"));
        CHECK(!CaptureContainsCString(&suffix, "X=1,X=1"));
        CHECK(KittyAnimParser_Parse(suffix.data, suffix.count, &commands, &commandCount) == 0);
        CHECK(KittyAnimParser_ValidateChunking(commands, commandCount) == 0);
        frame = FirstFrameTransmit(commands, commandCount);
        CHECK(frame != NULL);
        CHECK(frame->frameIndex == 1U); /* r=1 */
        CHECK(frame->rectX == 3U);
        CHECK(frame->rectY == 6U);
        CHECK(frame->width == 2U);
        CHECK(frame->height == 1U);
        CHECK(frame->cellCols == 0U); /* live omits c= */
        CHECK(frame->format == 24U);
        CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F) == 2U * 1U * 3U);
        KittyAnimParser_Free(commands, commandCount);
    }

    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestCapabilityOffNoPartial(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *frame;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 10U, 20U, 30U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 4U, 5U, 2U, 2U, 200U, 10U, 10U);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, false) == 0);
    CHECK(!CaptureContainsCString(&capture, ",x="));
    CHECK(!CaptureContainsCString(&capture, ",y="));
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->rectX == 0U && frame->rectY == 0U);
    CHECK(frame->width == (uint32_t)W);
    CHECK(frame->height == (uint32_t)H);
    CHECK(frame->cellCols == 0U);
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F)
          == (size_t)W * (size_t)H * 3U);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestCapabilityOffLive(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    termage_placement placement = DefaultPlacement();
    uint64_t nextDue = 0U;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    size_t afterPrepare;
    const KittyAnimCommand *frame;
    KittyAnimEncodeCounters encodeCounters;
    termage_frame_view view0 = TERMAGE_FRAME_VIEW_INIT;
    termage_frame_view view1 = TERMAGE_FRAME_VIEW_INIT;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 11U, 22U, 33U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 3U, 6U, 2U, 1U, 99U, 88U, 77U);

    view0.planes[0] = frame0;
    view0.strides[0] = (ptrdiff_t)W * 4;
    view0.width = (uint32_t)W;
    view0.height = (uint32_t)H;
    view0.plane_count = 1;
    view0.format = TERMAGE_PIXFMT_RGBA32;
    view1 = view0;
    view1.planes[0] = frame1;

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_push_frame_copy(animation, &view0, 0U, 10000000U) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_push_frame_copy(animation, &view1, 10000000U, 10000000U)
          == TERMAGE_STATUS_OK);

    CaptureClear(&capture);
    CHECK(termage_animation_play(animation, &placement, 0U, &nextDue) == TERMAGE_STATUS_OK);
    ((Context *)context)->capabilities.kittyZlib = false;
    ((Context *)context)->capabilities.kittyGraphicsPartialFrames = false;
    afterPrepare = capture.count;

    CHECK(termage_animation_tick(animation, nextDue, &nextDue) == TERMAGE_STATUS_OK);
    encodeCounters = KittyGraphicsAnim_DebugGetEncodeCounters(((Animation *)animation)->renderer);
    CHECK(encodeCounters.opaqueScans == 1U);
    CHECK(encodeCounters.packs == 1U);
    CHECK(encodeCounters.compressions == 1U);
    {
        Capture suffix;

        memset(&suffix, 0, sizeof suffix);
        suffix.data = capture.data + afterPrepare;
        suffix.count = capture.count - afterPrepare;
        CHECK(!CaptureContainsCString(&suffix, ",x="));
        CHECK(KittyAnimParser_Parse(suffix.data, suffix.count, &commands, &commandCount) == 0);
        frame = FirstFrameTransmit(commands, commandCount);
        CHECK(frame != NULL);
        CHECK(frame->frameIndex == 1U);
        CHECK(frame->rectX == 0U && frame->rectY == 0U);
        CHECK(frame->width == (uint32_t)W);
        CHECK(frame->height == (uint32_t)H);
        CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F)
              == (size_t)W * (size_t)H * 3U);
        KittyAnimParser_Free(commands, commandCount);
    }

    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestSourceMetadataAuthoritative(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *frame;
    KittyAnimDirtyRect dirty;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 1U, 2U, 3U);
    FillOpaque(frame1, (uint32_t)W, (uint32_t)H, 9U, 8U, 7U);
    KittyGraphicsAnim_AnalyzeDirtyRect(frame0, frame1, (uint32_t)W, (uint32_t)H, &dirty);
    CHECK(dirty.w == (uint32_t)W && dirty.h == (uint32_t)H);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(Animation_SetLastFrameSource((Animation *)animation, 4U, 5U, 2U, 2U, 0U, 0U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->rectX == 4U && frame->rectY == 5U);
    CHECK(frame->width == 2U && frame->height == 2U);
    CHECK(frame->cellCols == 1U);
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F) == 2U * 2U * 3U);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestSourceMetadataDefaultsUseAnalyzer(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *frame;
    KittyAnimDirtyRect dirty;
    Animation *internal;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 10U, 20U, 30U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 7U, 8U, 3U, 1U, 1U, 2U, 3U);
    KittyGraphicsAnim_AnalyzeDirtyRect(frame0, frame1, (uint32_t)W, (uint32_t)H, &dirty);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    internal = (Animation *)animation;
    CHECK(internal->frames[1].sourceX == 0U && internal->frames[1].sourceY == 0U
          && internal->frames[1].sourceW == 0U && internal->frames[1].sourceH == 0U);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);
    CHECK(frame->rectX == dirty.x && frame->rectY == dirty.y);
    CHECK(frame->width == dirty.w && frame->height == dirty.h);
    CHECK(frame->cellCols == 1U);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestDisposalMetadataUsesAnalyzer(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 16,
        H = 16
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0U;
    const KittyAnimCommand *frame;
    bool coversClearedRegion;
    bool fullFrame;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 10U, 20U, 30U);
    FillRectOpaque(frame0, (uint32_t)W, 2U, 3U, 2U, 2U, 200U, 10U, 10U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectTransparent(frame1, (uint32_t)W, 2U, 3U, 2U, 2U);
    FillRectOpaque(frame1, (uint32_t)W, 10U, 3U, 2U, 2U, 10U, 80U, 200U);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(Animation_SetLastFrameSource((Animation *)animation, 2U, 3U, 2U, 2U, 2U, 0U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(Animation_SetLastFrameSource((Animation *)animation, 10U, 3U, 2U, 2U, 0U, 0U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(frame != NULL);

    fullFrame = frame->rectX == 0U && frame->rectY == 0U && frame->width == (uint32_t)W
                && frame->height == (uint32_t)H;
    coversClearedRegion = frame->rectX <= 2U && frame->rectY <= 3U
                          && frame->rectX + frame->width >= 4U
                          && frame->rectY + frame->height >= 5U;
    CHECK(fullFrame || coversClearedRegion);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

static int TestFullFrameFallbackSequence(void)
{
    termage_context *context = NULL;
    termage_animation *animation = NULL;
    Capture capture;
    enum
    {
        W = 8,
        H = 8
    };
    uint8_t frame0[(size_t)W * (size_t)H * 4U];
    uint8_t frame1[(size_t)W * (size_t)H * 4U];
    KittyAnimCommand *commands = NULL;
    size_t commandCount = 0;
    const KittyAnimCommand *root;
    const KittyAnimCommand *frame;
    KittyAnimEncodeCounters encodeCounters;

    FillOpaque(frame0, (uint32_t)W, (uint32_t)H, 1U, 2U, 3U);
    memcpy(frame1, frame0, sizeof frame1);
    FillRectOpaque(frame1, (uint32_t)W, 0U, 0U, 7U, 7U, 4U, 5U, 6U);

    CHECK(SetupCtx(&context, &capture) == 0);
    CHECK(termage_animation_create(context, &animation) == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame0, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 40U)
          == TERMAGE_STATUS_OK);
    CHECK(termage_animation_feed_frame(animation, frame1, (uint32_t)W, (uint32_t)H,
                                       (uint32_t)W * 4U, 50U)
          == TERMAGE_STATUS_OK);
    CHECK(PlayFiniteDirect(animation, &capture, false, true) == 0);
    encodeCounters = KittyGraphicsAnim_DebugGetEncodeCounters(((Animation *)animation)->renderer);
    CHECK(encodeCounters.packs == 3U);
    CHECK(encodeCounters.opaqueScans == 3U);
    CHECK(encodeCounters.compressions == 3U);
    CHECK(!CaptureContainsCString(&capture, ",x="));
    CHECK(!CaptureContainsCString(&capture, ",X=1"));
    CHECK(KittyAnimParser_Parse(capture.data, capture.count, &commands, &commandCount) == 0);
    CHECK(KittyAnimParser_ValidateChunking(commands, commandCount) == 0);
    root = KittyAnimParser_FindAction(commands, commandCount, KITTY_ANIM_ACTION_T);
    frame = FirstFrameTransmit(commands, commandCount);
    CHECK(root != NULL && frame != NULL);
    CHECK(root->width == (uint32_t)W && root->height == (uint32_t)H);
    CHECK(frame->width == (uint32_t)W && frame->height == (uint32_t)H);
    CHECK(frame->rectX == 0U && frame->rectY == 0U);
    CHECK(frame->frameIndex == 0U); /* no r= on finite full a=f */
    CHECK(frame->gapMs == 50U);
    CHECK(frame->format == 24U);
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_T)
          == (size_t)W * (size_t)H * 3U);
    CHECK(SumActionPayload(commands, commandCount, KITTY_ANIM_ACTION_F)
          == (size_t)W * (size_t)H * 3U);
    CHECK(KittyAnimParser_CountTransmissions(commands, commandCount, KITTY_ANIM_ACTION_A) == 2U);

    KittyAnimParser_Free(commands, commandCount);
    termage_animation_destroy(animation);
    termage_context_destroy(context);
    CaptureFree(&capture);
    return 0;
}

int main(void)
{
    if (TestDirtyAnalyzerSmallRegion() != 0)
    {
        return 1;
    }

    if (TestDirtyAnalyzerIdentical() != 0)
    {
        return 1;
    }

    if (TestDirtyAnalyzerReferenceEquivalence() != 0)
    {
        return 1;
    }

    if (TestHeuristicDeterminism() != 0)
    {
        return 1;
    }

    if (TestParserRectXY() != 0)
    {
        return 1;
    }

    if (TestPartialTransmitFinite() != 0)
    {
        return 1;
    }

    if (TestPartialTransmitChunkHash() != 0)
    {
        return 1;
    }

    if (TestHeuristicChoosesPartialAndFull() != 0)
    {
        return 1;
    }

    if (TestPartialTransmitLive() != 0)
    {
        return 1;
    }

    if (TestCapabilityOffNoPartial() != 0)
    {
        return 1;
    }

    if (TestCapabilityOffLive() != 0)
    {
        return 1;
    }

    if (TestSourceMetadataAuthoritative() != 0)
    {
        return 1;
    }

    if (TestSourceMetadataDefaultsUseAnalyzer() != 0)
    {
        return 1;
    }

    if (TestDisposalMetadataUsesAnalyzer() != 0)
    {
        return 1;
    }

    if (TestFullFrameFallbackSequence() != 0)
    {
        return 1;
    }

    return 0;
}
