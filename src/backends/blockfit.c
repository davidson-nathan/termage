#include "platform/cells_windows.h"
#include "blockfit.h"

#include "cell_common.h"
#include "geometry.h"

#include <stdio.h>
#include <stdlib.h>

#define BLOCKFIT_GLYPH(cp, bits, count) {cp, bits, count}
#define BLOCKFIT_LEFT(width) (UINT64_C(0x0101010101010101) * ((UINT64_C(1) << (width)) - 1U))
#define BLOCKFIT_LOWER(width) (UINT64_MAX << ((8U - (width)) * 8U))
#define BLOCKFIT_UL UINT64_C(0x000000000F0F0F0F)
#define BLOCKFIT_UR UINT64_C(0x00000000F0F0F0F0)
#define BLOCKFIT_LL UINT64_C(0x0F0F0F0F00000000)
#define BLOCKFIT_LR UINT64_C(0xF0F0F0F000000000)
#define BLOCKFIT_DIAG_A (BLOCKFIT_UL | BLOCKFIT_LR)
#define BLOCKFIT_DIAG_B (BLOCKFIT_UR | BLOCKFIT_LL)
#define BLOCKFIT_CANDIDATES(...)                                                                   \
    BLOCKFIT_GLYPH(0x20U, 0U, 0U), BLOCKFIT_GLYPH(0x2588U, UINT64_MAX, 64U),                       \
        BLOCKFIT_GLYPH(0x2580U, UINT64_C(0x00000000FFFFFFFF), 32U),                                \
        BLOCKFIT_GLYPH(0x2584U, UINT64_C(0xFFFFFFFF00000000), 32U),                                \
        BLOCKFIT_GLYPH(0x258CU, UINT64_C(0x0F0F0F0F0F0F0F0F), 32U),                                \
        BLOCKFIT_GLYPH(0x2590U, UINT64_C(0xF0F0F0F0F0F0F0F0), 32U),                                \
        BLOCKFIT_GLYPH(0x2598U, BLOCKFIT_UL, 16U), BLOCKFIT_GLYPH(0x259DU, BLOCKFIT_UR, 16U),      \
        BLOCKFIT_GLYPH(0x2596U, BLOCKFIT_LL, 16U), BLOCKFIT_GLYPH(0x2597U, BLOCKFIT_LR, 16U),      \
        BLOCKFIT_GLYPH(0x259AU, BLOCKFIT_DIAG_A, 32U),                                             \
        BLOCKFIT_GLYPH(0x259EU, BLOCKFIT_DIAG_B, 32U), __VA_ARGS__

static const BlockfitGlyph s_minimalCandidates[] = {BLOCKFIT_CANDIDATES()};
static const BlockfitGlyph s_standardCandidates[] = {BLOCKFIT_CANDIDATES(
    BLOCKFIT_GLYPH(0x2581U, BLOCKFIT_LOWER(1U), 8U),
    BLOCKFIT_GLYPH(0x2582U, BLOCKFIT_LOWER(2U), 16U),
    BLOCKFIT_GLYPH(0x2583U, BLOCKFIT_LOWER(3U), 24U),
    BLOCKFIT_GLYPH(0x2584U, BLOCKFIT_LOWER(4U), 32U),
    BLOCKFIT_GLYPH(0x2585U, BLOCKFIT_LOWER(5U), 40U),
    BLOCKFIT_GLYPH(0x2586U, BLOCKFIT_LOWER(6U), 48U),
    BLOCKFIT_GLYPH(0x2587U, BLOCKFIT_LOWER(7U), 56U),
    BLOCKFIT_GLYPH(0x258FU, BLOCKFIT_LEFT(1U), 8U), BLOCKFIT_GLYPH(0x258EU, BLOCKFIT_LEFT(2U), 16U),
    BLOCKFIT_GLYPH(0x258DU, BLOCKFIT_LEFT(3U), 24U),
    BLOCKFIT_GLYPH(0x258BU, BLOCKFIT_LEFT(5U), 40U),
    BLOCKFIT_GLYPH(0x258AU, BLOCKFIT_LEFT(6U), 48U),
    BLOCKFIT_GLYPH(0x2589U, BLOCKFIT_LEFT(7U), 56U))};
static const BlockfitGlyph s_fullCandidates[] = {BLOCKFIT_CANDIDATES(
    BLOCKFIT_GLYPH(0x2581U, BLOCKFIT_LOWER(1U), 8U),
    BLOCKFIT_GLYPH(0x2582U, BLOCKFIT_LOWER(2U), 16U),
    BLOCKFIT_GLYPH(0x2583U, BLOCKFIT_LOWER(3U), 24U),
    BLOCKFIT_GLYPH(0x2584U, BLOCKFIT_LOWER(4U), 32U),
    BLOCKFIT_GLYPH(0x2585U, BLOCKFIT_LOWER(5U), 40U),
    BLOCKFIT_GLYPH(0x2586U, BLOCKFIT_LOWER(6U), 48U),
    BLOCKFIT_GLYPH(0x2587U, BLOCKFIT_LOWER(7U), 56U),
    BLOCKFIT_GLYPH(0x258FU, BLOCKFIT_LEFT(1U), 8U), BLOCKFIT_GLYPH(0x258EU, BLOCKFIT_LEFT(2U), 16U),
    BLOCKFIT_GLYPH(0x258DU, BLOCKFIT_LEFT(3U), 24U),
    BLOCKFIT_GLYPH(0x258BU, BLOCKFIT_LEFT(5U), 40U),
    BLOCKFIT_GLYPH(0x258AU, BLOCKFIT_LEFT(6U), 48U),
    BLOCKFIT_GLYPH(0x2589U, BLOCKFIT_LEFT(7U), 56U),
    BLOCKFIT_GLYPH(0x2591U, UINT64_C(0x1111111111111111), 16U),
    BLOCKFIT_GLYPH(0x2592U, UINT64_C(0x3333333333333333), 32U),
    BLOCKFIT_GLYPH(0x2593U, UINT64_C(0x7777777777777777), 48U))};
#undef BLOCKFIT_CANDIDATES
#undef BLOCKFIT_DIAG_B
#undef BLOCKFIT_DIAG_A
#undef BLOCKFIT_LR
#undef BLOCKFIT_LL
#undef BLOCKFIT_UR
#undef BLOCKFIT_UL
#undef BLOCKFIT_LOWER
#undef BLOCKFIT_LEFT
#undef BLOCKFIT_GLYPH

size_t Blockfit_GetCandidates(termage_blockfit_glyphs set, const BlockfitGlyph **out)
{
    if (out == NULL)
        return 0U;
    if (set == TERMAGE_BLOCKFIT_GLYPHS_MINIMAL)
    {
        *out = s_minimalCandidates;
        return sizeof s_minimalCandidates / sizeof s_minimalCandidates[0];
    }
    if (set == TERMAGE_BLOCKFIT_GLYPHS_STANDARD)
    {
        *out = s_standardCandidates;
        return sizeof s_standardCandidates / sizeof s_standardCandidates[0];
    }
    *out = s_fullCandidates;
    return sizeof s_fullCandidates / sizeof s_fullCandidates[0];
}

static bool Blockfit_AppendUtf8(Buffer *buffer, uint32_t codepoint)
{
    uint8_t bytes[3] = {(uint8_t)(0xE0U | (codepoint >> 12U)),
                        (uint8_t)(0x80U | ((codepoint >> 6U) & 0x3FU)),
                        (uint8_t)(0x80U | (codepoint & 0x3FU))};
    if (codepoint < 0x80U)
        return Buffer_AppendByte(buffer, (uint8_t)codepoint);
    return Buffer_Append(buffer, bytes, sizeof bytes);
}

static bool Blockfit_ColorEqual(const CellColorSpec *left, const CellColorSpec *right)
{
    if (left->mode != right->mode)
        return false;
    if (left->mode == 24U)
        return left->r == right->r && left->g == right->g && left->b == right->b;
    return left->idx == right->idx;
}

static uint32_t Blockfit_Pack(const uint8_t rgb[3], uint8_t glyph)
{
    return ((uint32_t)glyph << 24U) | ((uint32_t)rgb[0] << 16U) | ((uint32_t)rgb[1] << 8U) | rgb[2];
}

static void Blockfit_FitCell(const Image *sample, uint32_t x0, uint32_t y0, uint32_t grid,
                             const BlockfitGlyph *candidates, size_t candidateCount,
                             const uint8_t sampleBits[64], termage_cell *out)
{
    uint64_t bestError = UINT64_MAX;
    size_t candidateIndex;
    uint8_t bestFg[3] = {0U, 0U, 0U};
    uint8_t bestBg[3] = {0U, 0U, 0U};
    uint8_t bestGlyph = 0U;
    uint8_t red[64];
    uint8_t green[64];
    uint8_t blue[64];
    uint32_t sampleCount = grid * grid;
    uint32_t pixelIndex = 0U;
    uint32_t y;

    for (y = 0U; y < grid; ++y)
    {
        uint32_t x;
        for (x = 0U; x < grid; ++x)
        {
            const uint8_t *pixel =
                sample->pixels + (size_t)(y0 + y) * sample->stride + (size_t)(x0 + x) * 4U;
            red[pixelIndex] = pixel[0];
            green[pixelIndex] = pixel[1];
            blue[pixelIndex] = pixel[2];
            pixelIndex += 1U;
        }
    }

    for (candidateIndex = 0U; candidateIndex < candidateCount; ++candidateIndex)
    {
        uint64_t sums[2][3] = {{0U, 0U, 0U}, {0U, 0U, 0U}};
        uint32_t counts[2] = {0U, 0U};
        uint8_t colors[2][3];
        uint64_t error = 0U;
        for (pixelIndex = 0U; pixelIndex < sampleCount; ++pixelIndex)
        {
            unsigned setIndex =
                (candidates[candidateIndex].mask & (UINT64_C(1) << sampleBits[pixelIndex])) != 0U;
            sums[setIndex][0] += red[pixelIndex];
            sums[setIndex][1] += green[pixelIndex];
            sums[setIndex][2] += blue[pixelIndex];
            counts[setIndex]++;
        }
        for (unsigned group = 0U; group < 2U; ++group)
        {
            uint32_t channel;
            for (channel = 0U; channel < 3U; ++channel)
                colors[group][channel] =
                    counts[group] == 0U
                        ? 0U
                        : (uint8_t)((sums[group][channel] + counts[group] / 2U) / counts[group]);
        }
        for (pixelIndex = 0U; pixelIndex < sampleCount; ++pixelIndex)
        {
            unsigned group =
                (candidates[candidateIndex].mask & (UINT64_C(1) << sampleBits[pixelIndex])) != 0U;
            static const uint32_t weights[3] = {299U, 587U, 114U};
            int32_t delta = (int32_t)red[pixelIndex] - colors[group][0];
            error += (uint64_t)weights[0] * (uint32_t)(delta * delta);
            delta = (int32_t)green[pixelIndex] - colors[group][1];
            error += (uint64_t)weights[1] * (uint32_t)(delta * delta);
            delta = (int32_t)blue[pixelIndex] - colors[group][2];
            error += (uint64_t)weights[2] * (uint32_t)(delta * delta);
        }
        if (error < bestError)
        {
            bestError = error;
            memcpy(bestFg, colors[1], 3U);
            memcpy(bestBg, colors[0], 3U);
            bestGlyph = (uint8_t)candidateIndex;
        }
    }
    out->fg = Blockfit_Pack(bestFg, bestGlyph);
    out->bg = ((uint32_t)bestBg[0] << 16U) | ((uint32_t)bestBg[1] << 8U) | bestBg[2];
}

static int Blockfit_Depth(const Context *context)
{
    return context->colorDepthHint == 16 || context->colorDepthHint == 256 ? context->colorDepthHint
                                                                           : 24;
}

static termage_status Blockfit_Encode(Context *context, const Image *image, uint32_t cols,
                                      uint32_t rows, uint32_t originCol, uint32_t originRow,
                                      bool session)
{
    Image scaled;
    termage_status status;
    uint32_t grid = context->blockfitGrid;
    uint32_t width;
    uint32_t height;
    size_t scaledBytes;
    size_t cellCount;
    termage_cell *current = session ? context->blockfitCurrentCells : NULL;
    const BlockfitGlyph *candidates;
    size_t candidateCount;
    uint8_t sampleBits[64];
    size_t index;
    size_t nextCell = SIZE_MAX;
    bool haveSgr = false;
    bool sampleCacheMatches = false;
    CellColorSpec lastFg = {0};
    CellColorSpec lastBg = {0};

    context->blockfitFittedCells = 0U;
    context->blockfitSkippedProtectedCells = 0U;
    context->blockfitReusedCells = 0U;
    if (grid == 0U || cols == 0U || rows == 0U
        || cols > UINT32_MAX / grid || rows > UINT32_MAX / grid)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (!Termage_SizeMul(cols, rows, &cellCount) || cellCount > TERMAGE_MAX_IMAGE_PIXELS)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    width = cols * grid;
    height = rows * grid;
    if (!Termage_SizeMul((size_t)width, (size_t)height, &scaledBytes)
        || !Termage_SizeMul(scaledBytes, 4U, &scaledBytes))
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    if (session && (!context->blockfitSessionPrepared || current == NULL
                    || context->blockfitPreviousCells == NULL
                    || context->blockfitPreviousSamples == NULL
                    || context->blockfitPreviousSampleCells == NULL
                    || cellCount != context->blockfitCellCount
                    || width != context->blockfitSampleWidth
                    || height != context->blockfitSampleHeight))
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (!session)
    {
        current = calloc(cellCount, sizeof *current);
        if (current == NULL)
            return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    candidateCount = Blockfit_GetCandidates(context->blockfitGlyphs, &candidates);
    for (index = 0U; index < (size_t)grid * grid; ++index)
    {
        uint32_t x = (uint32_t)(index % grid);
        uint32_t y = (uint32_t)(index / grid);
        uint32_t mx = ((2U * x + 1U) * 4U) / grid;
        uint32_t my = ((2U * y + 1U) * 4U) / grid;
        sampleBits[index] = (uint8_t)(my * 8U + mx);
    }
    context->blockfitScaled.count = scaledBytes;
    status = Scale_BoxToBuffer(image, width, height, context->blockfitScaled.data,
                               context->blockfitScaled.capacity);
    if (status != TERMAGE_STATUS_OK)
        goto done;
    memset(&scaled, 0, sizeof scaled);
    scaled.pixels = context->blockfitScaled.data;
    scaled.width = width;
    scaled.height = height;
    scaled.stride = width * 4U;
    Composite_OverBg(&scaled, context->backgroundRgba);
    if (context->cellDither == TERMAGE_CELL_DITHER_FS)
        CellCommon_Dither(&scaled, Blockfit_Depth(context));

    if (session && context->cellDither == TERMAGE_CELL_DITHER_OFF
        && context->blockfitPreviousSamplesValid
        && context->blockfitPreviousSampleBytes == scaledBytes
        && context->blockfitPreviousSampleWidth == width
        && context->blockfitPreviousSampleHeight == height
        && context->blockfitPreviousTargetCols == cols
        && context->blockfitPreviousTargetRows == rows && context->blockfitPreviousGrid == grid
        && context->blockfitPreviousDepth == Blockfit_Depth(context)
        && context->blockfitPreviousGlyphs == context->blockfitGlyphs
        && context->blockfitPreviousDither == context->cellDither)
    {
        sampleCacheMatches = true;
    }
    else if (session && context->blockfitPreviousSampleCells != NULL)
    {
        memset(context->blockfitPreviousSampleCells, 0, cellCount);
    }
    if (session && context->cellDither == TERMAGE_CELL_DITHER_FS)
        context->blockfitPreviousSamplesValid = false;

    for (uint32_t row = 0U; row < rows; ++row)
    {
        for (uint32_t col = 0U; col < cols; ++col)
        {
            size_t cellIndex = (size_t)row * cols + col;
            uint32_t originCellCol = originCol + col;
            uint32_t originCellRow = originRow + row;
            if (Context_Occluded(context, originCellCol, originCellRow))
            {
                context->blockfitSkippedProtectedCells += 1U;
                if (session)
                    context->blockfitPreviousSampleCells[cellIndex] = 0U;
                continue;
            }
            if (session && sampleCacheMatches
                && context->blockfitPreviousSampleCells[cellIndex] != 0U)
            {
                bool same = true;
                for (uint32_t sampleRow = 0U; sampleRow < grid; ++sampleRow)
                {
                    size_t sampleOffset =
                        ((size_t)(row * grid + sampleRow) * width + (size_t)col * grid) * 4U;
                    if (memcmp(context->blockfitScaled.data + sampleOffset,
                               context->blockfitPreviousSamples + sampleOffset, (size_t)grid * 4U)
                        != 0)
                    {
                        same = false;
                        break;
                    }
                }
                if (same)
                {
                    current[cellIndex] = context->blockfitPreviousCells[cellIndex];
                    context->blockfitReusedCells += 1U;
                    continue;
                }
            }
            Blockfit_FitCell(&scaled, col * grid, row * grid, grid, candidates, candidateCount,
                             sampleBits, &current[cellIndex]);
            context->blockfitFittedCells += 1U;
            if (session)
                context->blockfitPreviousSampleCells[cellIndex] = 1U;
        }
    }
#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        NativeCells frame;
        status = Native_Begin(&frame, context, originCol, originRow, cols, rows);
        if (status != TERMAGE_STATUS_OK) goto done;
        for (index = 0; index < cellCount; ++index)
        {
            uint32_t x = (uint32_t)(index % cols), y = (uint32_t)(index / cols);
            const termage_cell *cell = &current[index];
            if (!Context_Occluded(context, originCol + x, originRow + y)
                && !(session && context->blockfitPreviousValid
                     && CellCommon_CellEqual(cell, &context->blockfitPreviousCells[index])))
                Native_Put(&frame, x, y, candidates[cell->fg >> 24].codepoint,
                           cell->fg & 0xffffffU, cell->bg);
        }
        status = Native_End(&frame, !session && !context->embedded);
        goto emitted;
    }
#endif
    Buffer_Clear(&context->blockfitFrame);
    if (!session && !context->embedded && (originRow > 1U || originCol > 1U))
    {
        if ((originRow > 1U
             && (!Buffer_AppendCString(&context->blockfitFrame, "\x1b[")
                 || !Buffer_AppendU32(&context->blockfitFrame, originRow - 1U)
                 || !Buffer_AppendByte(&context->blockfitFrame, 'B')))
            || (originCol > 1U
                && (!Buffer_AppendCString(&context->blockfitFrame, "\x1b[")
                    || !Buffer_AppendU32(&context->blockfitFrame, originCol - 1U)
                    || !Buffer_AppendByte(&context->blockfitFrame, 'C'))))
        {
            status = TERMAGE_STATUS_OUT_OF_MEMORY;
            goto done;
        }
    }
    for (index = 0U; index < cellCount; ++index)
    {
        const termage_cell *cell;
        uint8_t glyphIndex;
        uint32_t fgRgb;
        CellColorSpec fg;
        CellColorSpec bg;

        if (Context_Occluded(context, originCol + (uint32_t)(index % cols),
                             originRow + (uint32_t)(index / cols)))
            continue;
        cell = &current[index];
        glyphIndex = (uint8_t)(cell->fg >> 24U);
        fgRgb = cell->fg & 0xFFFFFFU;
        fg = (CellColorSpec){(uint16_t)Blockfit_Depth(context), (uint8_t)(fgRgb >> 16U),
                             (uint8_t)(fgRgb >> 8U), (uint8_t)fgRgb, 0U};
        bg = (CellColorSpec){(uint16_t)Blockfit_Depth(context), (uint8_t)(cell->bg >> 16U),
                             (uint8_t)(cell->bg >> 8U), (uint8_t)cell->bg, 0U};
        if (session && context->blockfitPreviousValid
            && CellCommon_CellEqual(cell, &context->blockfitPreviousCells[index]))
            continue;
        /* Adjacent changed cells form one run. Restart after any gap or wrap. */
        if ((session || context->embedded) && (index != nextCell || index % cols == 0U))
        {
            if (context->embedded)
            {
                char move[48];
                int length =
                    snprintf(move, sizeof move, "\x1b[%u;%uH", originRow + (uint32_t)(index / cols),
                             originCol + (uint32_t)(index % cols));

                if (length < 0 || (size_t)length >= sizeof move
                    || !Buffer_Append(&context->blockfitFrame, move, (size_t)length))
                {
                    status = TERMAGE_STATUS_OUT_OF_MEMORY;
                    goto done;
                }
            }
            else
            {
                /* Standalone sessions return via DECRC, so anchor with the
                 * shared relative cursor move instead of absolute CUP. */
                status = CellCommon_AppendMove(&context->blockfitFrame,
                                               originRow + (uint32_t)(index / cols),
                                               originCol + (uint32_t)(index % cols));

                if (status != TERMAGE_STATUS_OK)
                {
                    goto done;
                }
            }

            haveSgr = false;
        }
        if (Blockfit_Depth(context) == 256)
        {
            CellCommon_Quantize256(fg.r, fg.g, fg.b, &fg.idx, NULL);
            CellCommon_Quantize256(bg.r, bg.g, bg.b, &bg.idx, NULL);
        }
        else if (Blockfit_Depth(context) == 16)
        {
            Color_ToSpec16(fg.r, fg.g, fg.b, &fg);
            Color_ToSpec16(bg.r, bg.g, bg.b, &bg);
        }
        if (!haveSgr || !Blockfit_ColorEqual(&fg, &lastFg) || !Blockfit_ColorEqual(&bg, &lastBg))
        {
            status = CellCommon_AppendSgr(&context->blockfitFrame, &fg, &bg);
            if (status != TERMAGE_STATUS_OK)
                goto done;
            lastFg = fg;
            lastBg = bg;
            haveSgr = true;
        }
        nextCell = index + 1U;
        if (!Blockfit_AppendUtf8(&context->blockfitFrame, candidates[glyphIndex].codepoint))
        {
            status = TERMAGE_STATUS_OUT_OF_MEMORY;
            goto done;
        }
        if (!session && !context->embedded && index + 1U < cellCount && (index + 1U) % cols == 0U)
        {
            status = CellCommon_AppendNextRow(&context->blockfitFrame, cols);
            if (status != TERMAGE_STATUS_OK)
            {
                goto done;
            }
            haveSgr = false;
        }
    }
    if (!session)
    {
        if (!Buffer_AppendCString(&context->blockfitFrame,
                                  context->embedded ? "\x1b[0m" : "\x1b[0m\n"))
        {
            status = TERMAGE_STATUS_OUT_OF_MEMORY;
            goto done;
        }
    }
    else if (context->blockfitFrame.count != 0U
             && !Buffer_AppendCString(&context->blockfitFrame, "\x1b[0m"))
    {
        status = TERMAGE_STATUS_OUT_OF_MEMORY;
        goto done;
    }
    status = context->blockfitFrame.count == 0U
                 ? TERMAGE_STATUS_OK
                 : Context_Emit(context, context->blockfitFrame.data, context->blockfitFrame.count);
#if TERMAGE_OS_WINDOWS
emitted:
#endif
    if (status == TERMAGE_STATUS_OK && session)
    {
        memcpy(context->blockfitPreviousCells, current, cellCount * sizeof *current);
        context->blockfitPreviousValid = true;
        if (context->cellDither == TERMAGE_CELL_DITHER_OFF)
        {
            memcpy(context->blockfitPreviousSamples, context->blockfitScaled.data, scaledBytes);
            context->blockfitPreviousSampleBytes = scaledBytes;
            context->blockfitPreviousSampleWidth = width;
            context->blockfitPreviousSampleHeight = height;
            context->blockfitPreviousTargetCols = cols;
            context->blockfitPreviousTargetRows = rows;
            context->blockfitPreviousGrid = grid;
            context->blockfitPreviousDepth = Blockfit_Depth(context);
            context->blockfitPreviousGlyphs = context->blockfitGlyphs;
            context->blockfitPreviousDither = context->cellDither;
            context->blockfitPreviousSamplesValid = true;
        }
    }
    if (status != TERMAGE_STATUS_OK && session)
        context->blockfitPreviousSamplesValid = false;
done:
    if (!session)
        free(current);
    return status;
}

static void Blockfit_StopSession(Context *context)
{
    if (context == NULL)
        return;
    free(context->blockfitCurrentCells);
    free(context->blockfitPreviousCells);
    free(context->blockfitPreviousSamples);
    free(context->blockfitPreviousSampleCells);
    context->blockfitCurrentCells = NULL;
    context->blockfitPreviousCells = NULL;
    context->blockfitPreviousSamples = NULL;
    context->blockfitPreviousSampleCells = NULL;
    context->blockfitPreviousSampleBytes = 0U;
    context->blockfitCellCount = 0U;
    context->blockfitSessionPrepared = false;
    context->blockfitPreviousValid = false;
    context->blockfitPreviousSamplesValid = false;
    Buffer_Destroy(&context->blockfitScaled);
    Buffer_Destroy(&context->blockfitFrame);
}

static termage_status Blockfit_PrepareSession(Context *context)
{
    uint64_t count;
    size_t sampleBytes;
    if (context == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    Blockfit_StopSession(context);
    if (!context->rendererTargetValid || context->blockfitGrid == 0U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    count = (uint64_t)context->rendererTargetCellCols * context->rendererTargetCellRows;
    if (context->rendererTargetCellCols > UINT32_MAX / context->blockfitGrid
        || context->rendererTargetCellRows > UINT32_MAX / context->blockfitGrid)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    context->blockfitSampleWidth = context->rendererTargetCellCols * context->blockfitGrid;
    context->blockfitSampleHeight = context->rendererTargetCellRows * context->blockfitGrid;
    if (count == 0U || count > SIZE_MAX / sizeof(termage_cell)
        || context->blockfitSampleWidth > TERMAGE_MAX_IMAGE_DIMENSION
        || context->blockfitSampleHeight > TERMAGE_MAX_IMAGE_DIMENSION)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    sampleBytes = (size_t)context->blockfitSampleWidth * context->blockfitSampleHeight * 4U;
    if (sampleBytes > TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    context->blockfitCurrentCells = calloc((size_t)count, sizeof(termage_cell));
    context->blockfitPreviousCells = calloc((size_t)count, sizeof(termage_cell));
    context->blockfitPreviousSamples = malloc(sampleBytes);
    context->blockfitPreviousSampleCells = calloc((size_t)count, sizeof(uint8_t));
    if (context->blockfitCurrentCells == NULL || context->blockfitPreviousCells == NULL
        || context->blockfitPreviousSamples == NULL || context->blockfitPreviousSampleCells == NULL
        || !Buffer_InitLimited(&context->blockfitScaled, sampleBytes,
                               TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        || !Buffer_InitLimited(&context->blockfitFrame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
    {
        Blockfit_StopSession(context);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    context->blockfitCellCount = (size_t)count;
    context->blockfitSessionPrepared = true;
    return TERMAGE_STATUS_OK;
}

static termage_status Blockfit_Draw(Context *context, const Image *image,
                                    const termage_placement *placement)
{
    Place_Input input;
    Place_Result result;
    termage_status status;
    uint32_t cellW;
    uint32_t cellH;
    uint32_t sampleW;
    uint32_t sampleH;
    uint32_t originCol;
    uint32_t originRow;
    size_t bytes;
    bool session;
    bool preserveSessionBuffers;
    Buffer savedScaled = {0};
    Buffer savedFrame = {0};

    if (context == NULL || image == NULL || placement == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    session = context->rendererSubmitting && context->blockfitSessionPrepared;
    cellW = context->metrics.cell_width_px;
    cellH = context->metrics.cell_height_px;
    if (!context->metricsExact || cellW == 0U || cellH == 0U)
    {
        cellW = 8U;
        cellH = 16U;
    }
    if (session)
        return Blockfit_Encode(context, image, context->rendererTargetCellCols,
                               context->rendererTargetCellRows, context->rendererTargetCellCol,
                               context->rendererTargetCellRow, true);
    memset(&input, 0, sizeof input);
    input.imageW = image->width;
    input.imageH = image->height;
    input.targetCols = placement->cols;
    input.targetRows = placement->rows;
    input.preserveAspect = placement->preserve_aspect != 0;
    input.halign = placement->halign;
    input.valign = placement->valign;
    input.metrics = context->metrics;
    input.metrics.cell_width_px = cellW;
    input.metrics.cell_height_px = cellH;
    input.metrics.grid_cols = context->metrics.grid_cols;
    input.metrics.grid_rows = context->metrics.grid_rows;
    status = Place_ComputeDraw(placement, &input, &result);
    if (status != TERMAGE_STATUS_OK)
        return status;
    originCol = context->embedded ? context->origin.col + result.cellCol
                : (placement->padding.top || placement->padding.right || placement->padding.bottom
                   || placement->padding.left)
                    ? result.cellCol
                    : 1U;
    originRow = context->embedded ? context->origin.row + result.cellRow
                : (placement->padding.top || placement->padding.right || placement->padding.bottom
                   || placement->padding.left)
                    ? result.cellRow
                    : 1U;
    if (result.cellCols > UINT32_MAX / context->blockfitGrid
        || result.cellRows > UINT32_MAX / context->blockfitGrid)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    sampleW = result.cellCols * context->blockfitGrid;
    sampleH = result.cellRows * context->blockfitGrid;
    if (sampleW > TERMAGE_MAX_IMAGE_DIMENSION || sampleH > TERMAGE_MAX_IMAGE_DIMENSION
        || (uint64_t)sampleW * sampleH * 4U > TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (!Termage_SizeMul(sampleW, sampleH, &bytes) || !Termage_SizeMul(bytes, 4U, &bytes))
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    preserveSessionBuffers = context->blockfitSessionPrepared;
    if (preserveSessionBuffers)
    {
        if (!Buffer_InitLimited(&savedScaled, bytes, TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
            || !Buffer_InitLimited(&savedFrame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
        {
            Buffer_Destroy(&savedScaled);
            Buffer_Destroy(&savedFrame);
            return TERMAGE_STATUS_OUT_OF_MEMORY;
        }
        {
            Buffer sessionScaled = context->blockfitScaled;
            Buffer sessionFrame = context->blockfitFrame;
            context->blockfitScaled = savedScaled;
            context->blockfitFrame = savedFrame;
            savedScaled = sessionScaled;
            savedFrame = sessionFrame;
        }
    }
    else
    {
        Buffer_Destroy(&context->blockfitScaled);
        Buffer_Destroy(&context->blockfitFrame);
        if (!Buffer_InitLimited(&context->blockfitScaled, bytes, TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
            || !Buffer_InitLimited(&context->blockfitFrame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
        {
            Buffer_Destroy(&context->blockfitScaled);
            Buffer_Destroy(&context->blockfitFrame);
            return TERMAGE_STATUS_OUT_OF_MEMORY;
        }
    }
    status = Blockfit_Encode(context, image, result.cellCols, result.cellRows, originCol, originRow,
                             false);
    if (status == TERMAGE_STATUS_OK && preserveSessionBuffers)
        status = Context_Flush(context);
    if (preserveSessionBuffers)
    {
        Buffer_Destroy(&context->blockfitScaled);
        Buffer_Destroy(&context->blockfitFrame);
        context->blockfitScaled = savedScaled;
        context->blockfitFrame = savedFrame;
    }
    else
    {
        Buffer_Destroy(&context->blockfitScaled);
        Buffer_Destroy(&context->blockfitFrame);
    }
    return status;
}

static termage_status Blockfit_ClearScreen(Context *context)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, 1, 1, 0, 0, true, &nativeStatus))
        return nativeStatus;

    return context == NULL ? TERMAGE_STATUS_INVALID_ARGUMENT
                           : Context_Emit(context, "\x1b[2J\x1b[H", 7U);
}

static termage_status Blockfit_ClearRegion(Context *context, uint32_t col, uint32_t row,
                                           uint32_t cols, uint32_t rows)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, col, row, cols, rows, false, &nativeStatus))
        return nativeStatus;

    if (context == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (cols == 0U || rows == 0U)
        return TERMAGE_STATUS_OK;
    for (uint32_t index = 0U; index < rows; ++index)
    {
        char sequence[64];
        int length =
            snprintf(sequence, sizeof sequence, "\x1b[%u;%uH\x1b[%uX", row + index, col, cols);
        if (length < 0 || (size_t)length >= sizeof sequence)
            return TERMAGE_STATUS_ENCODE;
        termage_status status = Context_Emit(context, sequence, (size_t)length);
        if (status != TERMAGE_STATUS_OK)
            return status;
    }
    return TERMAGE_STATUS_OK;
}

static termage_status Blockfit_DeleteAll(Context *context)
{
    (void)context;
    return TERMAGE_STATUS_OK;
}

static const BackendVTable s_blockfitVTable = {TERMAGE_PROTOCOL_BLOCKFIT,
                                               Blockfit_Draw,
                                               Blockfit_ClearScreen,
                                               Blockfit_ClearRegion,
                                               Blockfit_DeleteAll,
                                               {false, false, false, false, false, false, false,
                                                true, false, false, false, false, false, true},
                                               Blockfit_PrepareSession,
                                               Blockfit_StopSession};

const BackendVTable *Blockfit_GetVTable(void)
{
    return &s_blockfitVTable;
}
