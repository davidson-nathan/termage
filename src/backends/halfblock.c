#include "platform/cells_windows.h"
#include "core.h"
#include "geometry.h"
#include "cell_common.h"
#include "core/color.h"

#include <stdio.h>
#include <stdlib.h>

/* Color helpers live in src/core/color.c (no public header; internal only). */
typedef TermageColorSpec HalfblockColorSpec;

/* UTF-8 for U+2580 UPPER HALF BLOCK (▀). */
static const uint8_t s_halfBlockUtf8[3] = {0xE2u, 0x96u, 0x80u};

static termage_status Halfblock_EmitCString(Context *context, const char *text)
{
    return Context_Emit(context, text, strlen(text));
}

static termage_status Halfblock_EmitCUP(Context *context, uint32_t row, uint32_t col)
{
    char seq[64];
    int length;

    /* CSI row ; col H */
    length = snprintf(seq, sizeof seq, "\x1b[%u;%uH", row, col);

    if (length < 0 || (size_t)length >= sizeof seq)
    {
        return TERMAGE_STATUS_ENCODE;
    }

    return Context_Emit(context, seq, (size_t)length);
}

static void Halfblock_ToSpec(int depth, uint8_t r, uint8_t g, uint8_t b, HalfblockColorSpec *spec)
{
    if (depth == 16)
    {
        Color_ToSpec16(r, g, b, spec);
    }
    else if (depth == 256)
    {
        spec->mode = 256;
        spec->r = r;
        spec->g = g;
        spec->b = b;
        CellCommon_Quantize256(r, g, b, &spec->idx, NULL);
    }
    else
    {
        Color_ToSpec24(r, g, b, spec);
    }
}

static termage_status Halfblock_EmitSGR(Context *context, const HalfblockColorSpec *fg,
                                        const HalfblockColorSpec *bg)
{
    char seq[96];
    int length;

    if (fg->mode == 16)
    {
        unsigned fgCode;
        unsigned bgCode;

        if (fg->idx < 8U)
        {
            fgCode = 30U + (unsigned)fg->idx;
        }
        else
        {
            fgCode = 90U + (unsigned)(fg->idx - 8U);
        }

        if (bg->idx < 8U)
        {
            bgCode = 40U + (unsigned)bg->idx;
        }
        else
        {
            bgCode = 100U + (unsigned)(bg->idx - 8U);
        }

        length = snprintf(seq, sizeof seq, "\x1b[%u;%um", fgCode, bgCode);
    }
    else if (fg->mode == 256)
    {
        length = snprintf(seq, sizeof seq, "\x1b[38;5;%u;48;5;%um", (unsigned)fg->idx,
                          (unsigned)bg->idx);
    }
    else
    {
        length = snprintf(seq, sizeof seq, "\x1b[38;2;%u;%u;%u;48;2;%u;%u;%um", (unsigned)fg->r,
                          (unsigned)fg->g, (unsigned)fg->b, (unsigned)bg->r, (unsigned)bg->g,
                          (unsigned)bg->b);
    }

    if (length < 0 || (size_t)length >= sizeof seq)
    {
        return TERMAGE_STATUS_ENCODE;
    }

    return Context_Emit(context, seq, (size_t)length);
}

static bool Halfblock_SpecEqual(const HalfblockColorSpec *a, const HalfblockColorSpec *b)
{
    if (a->mode != b->mode)
    {
        return false;
    }

    if (a->mode == 24)
    {
        return a->r == b->r && a->g == b->g && a->b == b->b;
    }

    return a->idx == b->idx;
}

static int Halfblock_NormalizeDepth(const Context *context)
{
    int depth = context->colorDepthHint;

    if (depth != 16 && depth != 256 && depth != 24)
    {
        depth = 24;
    }

    return depth;
}

static uint32_t Halfblock_PackRgb(const uint8_t *rgb)
{
    return ((uint32_t)rgb[0] << 16U) | ((uint32_t)rgb[1] << 8U) | (uint32_t)rgb[2];
}

static void Halfblock_Build256Lookup(Context *context)
{
    uint32_t r;
    uint32_t g;
    uint32_t b;

    if (context == NULL || context->halfblock256Lookup == NULL)
    {
        return;
    }

    for (r = 0U; r < 32U; ++r)
    {
        for (g = 0U; g < 32U; ++g)
        {
            for (b = 0U; b < 32U; ++b)
            {
                HalfblockColorSpec spec;
                uint8_t red = (uint8_t)((r * 255U + 15U) / 31U);
                uint8_t green = (uint8_t)((g * 255U + 15U) / 31U);
                uint8_t blue = (uint8_t)((b * 255U + 15U) / 31U);
                size_t index = ((size_t)r << 10U) | ((size_t)g << 5U) | b;

                CellCommon_Quantize256(red, green, blue, &spec.idx, NULL);
                context->halfblock256Lookup[index] = spec.idx;
            }
        }
    }

    context->halfblock256LookupReady = true;
}

static void Halfblock_ToSessionSpec(const Context *context, int depth, uint8_t r, uint8_t g,
                                    uint8_t b, HalfblockColorSpec *spec)
{
    spec->mode = (uint16_t)depth;
    spec->r = r;
    spec->g = g;
    spec->b = b;
    spec->idx = 0U;

    if (depth == 256 && context->halfblock256LookupReady)
    {
        size_t index = ((size_t)(r >> 3U) << 10U) | ((size_t)(g >> 3U) << 5U) | (size_t)(b >> 3U);
        spec->idx = context->halfblock256Lookup[index];
    }
    else
    {
        Halfblock_ToSpec(depth, r, g, b, spec);
    }
}

static void Halfblock_StopSession(Context *context)
{
    if (context == NULL)
    {
        return;
    }

    free(context->halfblockCurrentCells);
    free(context->halfblockPreviousCells);
    context->halfblockCurrentCells = NULL;
    context->halfblockPreviousCells = NULL;
    context->halfblockCellCount = 0U;
    context->halfblockSampleWidth = 0U;
    context->halfblockSampleHeight = 0U;
    free(context->halfblock256Lookup);
    context->halfblock256Lookup = NULL;
    context->halfblock256LookupReady = false;
    context->halfblockSessionPrepared = false;
    context->halfblockPreviousValid = false;
    Buffer_Destroy(&context->halfblockScaled);
    Buffer_Destroy(&context->halfblockFrame);
}

static termage_status Halfblock_PrepareSession(Context *context)
{
    uint32_t cellW;
    uint32_t cellH;
    uint64_t sampleW64;
    uint64_t sampleH64;
    uint64_t cellCount64;
    size_t sampleBytes;

    if (context == NULL || !context->rendererTargetValid || context->rendererTargetCellCols == 0U
        || context->rendererTargetCellRows == 0U)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    Halfblock_StopSession(context);

    cellW = context->metrics.cell_width_px;
    cellH = context->metrics.cell_height_px;

    if (!context->metricsExact || cellW == 0U || cellH == 0U)
    {
        cellW = 8U;
    }

    sampleW64 = (uint64_t)context->rendererTargetCellCols * (uint64_t)cellW;
    sampleH64 = (uint64_t)context->rendererTargetCellRows * 2ULL;
    cellCount64 =
        (uint64_t)context->rendererTargetCellCols * (uint64_t)context->rendererTargetCellRows;

    if (sampleW64 == 0ULL || sampleH64 == 0ULL || sampleW64 > TERMAGE_MAX_IMAGE_DIMENSION
        || sampleH64 > TERMAGE_MAX_IMAGE_DIMENSION || cellCount64 > TERMAGE_MAX_IMAGE_PIXELS
        || cellCount64 > SIZE_MAX / sizeof(termage_cell))
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (sampleH64 > SIZE_MAX / (size_t)sampleW64
        || (size_t)sampleW64 * (size_t)sampleH64 > TERMAGE_MAX_IMAGE_PIXELS
        || (size_t)sampleW64 * (size_t)sampleH64 > SIZE_MAX / 4U)
    {
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    sampleBytes = (size_t)sampleW64 * (size_t)sampleH64 * 4U;

    context->halfblockCurrentCells = calloc((size_t)cellCount64, sizeof(termage_cell));
    context->halfblockPreviousCells = calloc((size_t)cellCount64, sizeof(termage_cell));

    if (context->halfblockCurrentCells == NULL || context->halfblockPreviousCells == NULL
        || !Buffer_InitLimited(&context->halfblockScaled, sampleBytes,
                               TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        || !Buffer_InitLimited(&context->halfblockFrame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
    {
        Halfblock_StopSession(context);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    if (Halfblock_NormalizeDepth(context) == 256)
    {
        context->halfblock256Lookup = malloc(32768U);

        if (context->halfblock256Lookup == NULL)
        {
            Halfblock_StopSession(context);
            return TERMAGE_STATUS_OUT_OF_MEMORY;
        }

        Halfblock_Build256Lookup(context);
    }

    context->halfblockCellCount = (size_t)cellCount64;
    context->halfblockSampleWidth = (uint32_t)sampleW64;
    context->halfblockSampleHeight = (uint32_t)sampleH64;
    context->halfblockSessionPrepared = true;
    context->halfblockPreviousValid = false;
    context->halfblockSparseFrames = 0U;
    context->halfblockDenseFrames = 0U;
    context->halfblockStableFrames = 0U;
    context->halfblockChangedCells = 0U;
    context->halfblockLastOutputBytes = 0U;
    return TERMAGE_STATUS_OK;
}

static termage_status Halfblock_ConvertSession(Context *context, const Image *image)
{
    Image scaled;
    uint32_t row;
    uint32_t cellW;
    termage_status status;

    cellW = context->metrics.cell_width_px;

    if (!context->metricsExact || cellW == 0U)
    {
        cellW = 8U;
    }

    if (!Termage_SizeMul((size_t)context->halfblockSampleWidth,
                         (size_t)context->halfblockSampleHeight, &context->halfblockScaled.count)
        || !Termage_SizeMul(context->halfblockScaled.count, 4U, &context->halfblockScaled.count))
    {
        context->halfblockScaled.count = 0U;
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    status = Scale_BoxToBuffer(image, context->halfblockSampleWidth, context->halfblockSampleHeight,
                               context->halfblockScaled.data, context->halfblockScaled.capacity);

    if (status != TERMAGE_STATUS_OK)
    {
        context->halfblockScaled.count = 0U;
        return status;
    }

    memset(&scaled, 0, sizeof scaled);
    scaled.pixels = context->halfblockScaled.data;
    scaled.width = context->halfblockSampleWidth;
    scaled.height = context->halfblockSampleHeight;
    scaled.stride = context->halfblockSampleWidth * 4U;
    Composite_OverBg(&scaled, context->backgroundRgba);
    if (context->cellDither == TERMAGE_CELL_DITHER_FS)
    {
        CellCommon_Dither(&scaled, Halfblock_NormalizeDepth(context));
    }

    for (row = 0U; row < context->rendererTargetCellRows; ++row)
    {
        uint32_t col;

        for (col = 0U; col < context->rendererTargetCellCols; ++col)
        {
            uint8_t upper[3];
            uint8_t lower[3];
            size_t cellIndex = (size_t)row * (size_t)context->rendererTargetCellCols + col;
            uint32_t x0 = col * cellW;
            uint32_t x1 = x0 + cellW;

            CellCommon_AverageSpan(&scaled, x0, x1, row * 2U, upper);
            CellCommon_AverageSpan(&scaled, x0, x1, row * 2U + 1U, lower);
            context->halfblockCurrentCells[cellIndex].fg = Halfblock_PackRgb(upper);
            context->halfblockCurrentCells[cellIndex].bg = Halfblock_PackRgb(lower);
        }
    }

    return TERMAGE_STATUS_OK;
}

static termage_status Halfblock_DrawSession(Context *context, const Image *image)
{
    size_t changed = 0U;
    bool dense;
    bool haveSgr = false;
    HalfblockColorSpec lastFg;
    HalfblockColorSpec lastBg;
    int depth;
    uint32_t row;
    termage_status status;

    status = Halfblock_ConvertSession(context, image);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        status = CellCommon_DrawNativeChanged(context, context->rendererTargetCellCol,
                                    context->rendererTargetCellRow, context->rendererTargetCellCols,
                                    context->rendererTargetCellRows, context->halfblockCurrentCells,
                                    context->halfblockPreviousCells, context->halfblockPreviousValid, false);
        if (status == TERMAGE_STATUS_OK)
        {
            memcpy(context->halfblockPreviousCells, context->halfblockCurrentCells,
                   context->halfblockCellCount * sizeof(termage_cell));
            context->halfblockPreviousValid = true;
        }
        return status;
    }
#endif
    if (!context->halfblockPreviousValid)
    {
        changed = context->halfblockCellCount;
    }
    else
    {
        changed =
            CellCommon_CountChanges(context->halfblockCurrentCells, context->halfblockPreviousCells,
                                    context->halfblockCellCount);
    }

    context->halfblockChangedCells = (uint64_t)changed;
    context->halfblockLastOutputBytes = 0U;

    if (changed == 0U)
    {
        context->halfblockStableFrames += 1U;
        return TERMAGE_STATUS_OK;
    }

    dense = !context->halfblockPreviousValid
            || CellCommon_IsDense(changed, context->halfblockCellCount);

    if (dense)
    {
        context->halfblockDenseFrames += 1U;
    }
    else
    {
        context->halfblockSparseFrames += 1U;
    }

    depth = Halfblock_NormalizeDepth(context);
    memset(&lastFg, 0, sizeof lastFg);
    memset(&lastBg, 0, sizeof lastBg);
    Buffer_Clear(&context->halfblockFrame);

    for (row = 0U; row < context->rendererTargetCellRows; ++row)
    {
        uint32_t col = 0U;

        while (col < context->rendererTargetCellCols)
        {
            uint32_t start = col;
            size_t index;

            if (Context_Occluded(context, context->rendererTargetCellCol + col,
                                 context->rendererTargetCellRow + row))
            {
                col++;
                continue;
            }
            if (!dense
                && CellCommon_CellEqual(
                    &context->halfblockCurrentCells[(size_t)row * context->rendererTargetCellCols
                                                    + col],
                    &context->halfblockPreviousCells[(size_t)row * context->rendererTargetCellCols
                                                     + col]))
            {
                col += 1U;
                continue;
            }

            if (!dense)
            {
                while (
                    col < context->rendererTargetCellCols
                    && !Context_Occluded(context, context->rendererTargetCellCol + col,
                                         context->rendererTargetCellRow + row)
                    && !CellCommon_CellEqual(
                        &context
                             ->halfblockCurrentCells[(size_t)row * context->rendererTargetCellCols
                                                     + col],
                        &context
                             ->halfblockPreviousCells[(size_t)row * context->rendererTargetCellCols
                                                      + col]))
                {
                    col += 1U;
                }
            }
            else
            {
                while (col < context->rendererTargetCellCols
                       && !Context_Occluded(context, context->rendererTargetCellCol + col,
                                            context->rendererTargetCellRow + row))
                    col++;
            }

            if (context->embedded)
            {
                Buffer *frame = &context->halfblockFrame;
                if (!Buffer_AppendCString(frame, "\x1b[")
                    || !Buffer_AppendU32(frame, context->rendererTargetCellRow + row)
                    || !Buffer_AppendByte(frame, ';')
                    || !Buffer_AppendU32(frame, context->rendererTargetCellCol + start)
                    || !Buffer_AppendByte(frame, 'H'))
                    return TERMAGE_STATUS_OUT_OF_MEMORY;
            }
            else
            {
                status = CellCommon_AppendMove(&context->halfblockFrame,
                                               context->rendererTargetCellRow + row,
                                               context->rendererTargetCellCol + start);
            }

            if (status != TERMAGE_STATUS_OK)
            {
                return status;
            }

            haveSgr = false;

            for (index = (size_t)row * context->rendererTargetCellCols + start;
                 index < (size_t)row * context->rendererTargetCellCols + col; ++index)
            {
                const termage_cell *cell = &context->halfblockCurrentCells[index];
                HalfblockColorSpec fg;
                HalfblockColorSpec bg;

                fg.mode = (uint16_t)depth;
                bg.mode = (uint16_t)depth;
                fg.r = (uint8_t)((cell->fg >> 16U) & 0xFFU);
                fg.g = (uint8_t)((cell->fg >> 8U) & 0xFFU);
                fg.b = (uint8_t)(cell->fg & 0xFFU);
                fg.idx = 0U;
                bg.r = (uint8_t)((cell->bg >> 16U) & 0xFFU);
                bg.g = (uint8_t)((cell->bg >> 8U) & 0xFFU);
                bg.b = (uint8_t)(cell->bg & 0xFFU);
                bg.idx = 0U;

                Halfblock_ToSessionSpec(context, depth, fg.r, fg.g, fg.b, &fg);
                Halfblock_ToSessionSpec(context, depth, bg.r, bg.g, bg.b, &bg);

                if (!haveSgr || !Halfblock_SpecEqual(&fg, &lastFg)
                    || !Halfblock_SpecEqual(&bg, &lastBg))
                {
                    status = CellCommon_AppendSgr(&context->halfblockFrame, &fg, &bg);

                    if (status != TERMAGE_STATUS_OK)
                    {
                        return status;
                    }

                    lastFg = fg;
                    lastBg = bg;
                    haveSgr = true;
                }

                if (!Buffer_Append(&context->halfblockFrame, s_halfBlockUtf8,
                                   sizeof s_halfBlockUtf8))
                {
                    return TERMAGE_STATUS_OUT_OF_MEMORY;
                }
            }
        }
    }

    if (!Buffer_AppendCString(&context->halfblockFrame, "\x1b[0m"))
    {
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }

    status = Context_Emit(context, context->halfblockFrame.data, context->halfblockFrame.count);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    memcpy(context->halfblockPreviousCells, context->halfblockCurrentCells,
           context->halfblockCellCount * sizeof(termage_cell));
    context->halfblockPreviousValid = true;
    context->halfblockLastOutputBytes = context->halfblockFrame.count;
    return TERMAGE_STATUS_OK;
}

static termage_status Halfblock_Draw(Context *context, const Image *image,
                                     const termage_placement *placement)
{
    Place_Input placeIn;
    Place_Result placeOut;
    termage_status status;
    Image *sample = NULL;
    uint32_t cellW;
    uint32_t cellH;
    uint32_t sampleW;
    uint32_t sampleH;
    uint32_t row;
    int depth;
    HalfblockColorSpec lastFg;
    HalfblockColorSpec lastBg;
    bool haveLast;

    /* Draw buffers into context->emitBuffer only. Caller flushes via
     * termage_flush / termage_draw path, we do not flush here. */

    if (context == NULL || image == NULL || placement == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (context->rendererSubmitting && context->halfblockSessionPrepared)
    {
        return Halfblock_DrawSession(context, image);
    }

    (void)placement->layer;
    (void)placement->offset_x_px;
    (void)placement->offset_y_px;

    cellW = context->metrics.cell_width_px;
    cellH = context->metrics.cell_height_px;

    if (!context->metricsExact || cellW == 0U || cellH == 0U)
    {
        cellW = 8U;
        cellH = 16U;
    }

    memset(&placeIn, 0, sizeof placeIn);
    placeIn.imageW = image->width;
    placeIn.imageH = image->height;
    placeIn.targetCols = placement->cols;
    placeIn.targetRows = placement->rows;
    placeIn.preserveAspect = placement->preserve_aspect != 0;
    placeIn.halign = placement->halign;
    placeIn.valign = placement->valign;
    placeIn.metrics.cell_width_px = cellW;
    placeIn.metrics.cell_height_px = cellH;
    placeIn.metrics.grid_cols = context->metrics.grid_cols;
    placeIn.metrics.grid_rows = context->metrics.grid_rows;

    if (context->rendererSubmitting && context->rendererTargetValid)
    {
        placeOut.outWpx = context->rendererTargetPixelWidth;
        placeOut.outHpx = context->rendererTargetPixelHeight;
        placeOut.cellCol = context->rendererTargetCellCol;
        placeOut.cellRow = context->rendererTargetCellRow;
        placeOut.cellCols = context->rendererTargetCellCols;
        placeOut.cellRows = context->rendererTargetCellRows;
        status = TERMAGE_STATUS_OK;
    }
    else
    {
        status = Place_ComputeDraw(placement, &placeIn, &placeOut);
    }

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    /* Halfblock samples: cellCols horizontal display pixels grouped by cellW,
     * and exactly two vertical samples per cell row (upper=fg, lower=bg).
     * Scaling to cellRows*2 avoids an odd-row special case. */
    sampleW = placeOut.cellCols * cellW;
    sampleH = placeOut.cellRows * 2U;

    if (sampleW == 0U || sampleH == 0U)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    status = Scale_BoxTo(image, sampleW, sampleH, &sample);

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    Composite_OverBg(sample, context->backgroundRgba);

    depth = Halfblock_NormalizeDepth(context);
    if (context->cellDither == TERMAGE_CELL_DITHER_FS)
    {
        CellCommon_Dither(sample, depth);
    }

    /* Each row starts at the caller's current column. Move back by the
     * rendered width before moving down; placement offsets are relative to
     * the image box and are not absolute screen coordinates. */
    haveLast = false;
    memset(&lastFg, 0, sizeof lastFg);
    memset(&lastBg, 0, sizeof lastBg);

#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        NativeCells frame;
        bool padded = placement->padding.top || placement->padding.right ||
                      placement->padding.bottom || placement->padding.left;
        uint32_t left = context->embedded ? context->origin.col + (padded ? placeOut.cellCol : 1U) : (padded ? placeOut.cellCol : 1U);
        uint32_t top = context->embedded ? context->origin.row + (padded ? placeOut.cellRow : 1U) : (padded ? placeOut.cellRow : 1U);
        status = Native_Begin(&frame, context, left, top, placeOut.cellCols, placeOut.cellRows);
        if (status != TERMAGE_STATUS_OK) { Image_Destroy(sample); return status; }
        for (uint32_t y = 0; y < placeOut.cellRows; ++y)
            for (uint32_t x = 0; x < placeOut.cellCols; ++x)
            {
                uint8_t upper[3], lower[3];
                CellCommon_AverageSpan(sample, x * cellW, (x + 1U) * cellW, y * 2U, upper);
                CellCommon_AverageSpan(sample, x * cellW, (x + 1U) * cellW, y * 2U + 1U, lower);
                if (!Context_Occluded(context, left + x, top + y))
                    Native_Put(&frame, x, y, 0x2580U, Halfblock_PackRgb(upper), Halfblock_PackRgb(lower));
            }
        status = Native_End(&frame, !context->embedded);
        Image_Destroy(sample);
        return status;
    }
#endif
    status = Place_EmitCursorOrigin(context, placement, &placeOut);
    if (status != TERMAGE_STATUS_OK)
    {
        Image_Destroy(sample);
        return status;
    }

    for (row = 0U; row < placeOut.cellRows; ++row)
    {
        uint32_t col;

        for (col = 0U; col < placeOut.cellCols; ++col)
        {
            uint8_t upper[3];
            uint8_t lower[3];
            HalfblockColorSpec fg;
            HalfblockColorSpec bg;
            uint32_t x0 = col * cellW;
            uint32_t x1 = x0 + cellW;

            CellCommon_AverageSpan(sample, x0, x1, row * 2U, upper);
            CellCommon_AverageSpan(sample, x0, x1, row * 2U + 1U, lower);

            Halfblock_ToSpec(depth, upper[0], upper[1], upper[2], &fg);
            Halfblock_ToSpec(depth, lower[0], lower[1], lower[2], &bg);

            if (!haveLast || !Halfblock_SpecEqual(&fg, &lastFg)
                || !Halfblock_SpecEqual(&bg, &lastBg))
            {
                status = Halfblock_EmitSGR(context, &fg, &bg);

                if (status != TERMAGE_STATUS_OK)
                {
                    Image_Destroy(sample);
                    return status;
                }

                lastFg = fg;
                lastBg = bg;
                haveLast = true;
            }

            status = Context_Emit(context, s_halfBlockUtf8, sizeof s_halfBlockUtf8);

            if (status != TERMAGE_STATUS_OK)
            {
                Image_Destroy(sample);
                return status;
            }
        }

        status = Halfblock_EmitCString(context, "\x1b[0m");

        if (status != TERMAGE_STATUS_OK)
        {
            Image_Destroy(sample);
            return status;
        }

        haveLast = false;

        if (context->embedded)
        {
            if (row + 1U < placeOut.cellRows)
            {
                status = Halfblock_EmitCUP(
                    context,
                    context->origin.row
                        + ((placement->padding.top || placement->padding.right
                            || placement->padding.bottom || placement->padding.left)
                               ? placeOut.cellRow
                               : 1U)
                        + row + 1U,
                    context->origin.col
                        + ((placement->padding.top || placement->padding.right
                            || placement->padding.bottom || placement->padding.left)
                               ? placeOut.cellCol
                               : 1U));
                if (status != TERMAGE_STATUS_OK)
                {
                    Image_Destroy(sample);
                    return status;
                }
            }
        }
        else if (row + 1U < placeOut.cellRows)
        {
            char movement[64];
            int length = snprintf(movement, sizeof movement,
                                  "\x1b[%uD\x1b"
                                  "D",
                                  placeOut.cellCols);

            if (length < 0 || (size_t)length >= sizeof movement)
            {
                Image_Destroy(sample);
                return TERMAGE_STATUS_ENCODE;
            }

            status = Context_Emit(context, movement, (size_t)length);

            if (status != TERMAGE_STATUS_OK)
            {
                Image_Destroy(sample);
                return status;
            }
        }
        else
        {
            status = Halfblock_EmitCString(context, "\n");

            if (status != TERMAGE_STATUS_OK)
            {
                Image_Destroy(sample);
                return status;
            }
        }
    }

    Image_Destroy(sample);

    /* The trailing line feed preserves ordinary draw behavior. */
    return TERMAGE_STATUS_OK;
}

static termage_status Halfblock_ClearScreen(Context *context)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, 1, 1, 0, 0, true, &nativeStatus))
        return nativeStatus;

    termage_status status;

    if (context == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    /* ED 2 (erase entire display) then CUP home. */
    status = Halfblock_EmitCString(context, "\x1b[2J");

    if (status != TERMAGE_STATUS_OK)
    {
        return status;
    }

    return Halfblock_EmitCString(context, "\x1b[H");
}

static termage_status Halfblock_ClearRegion(Context *context, uint32_t col, uint32_t row,
                                            uint32_t cols, uint32_t rows)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, col, row, cols, rows, false, &nativeStatus))
        return nativeStatus;

    uint32_t r;
    termage_status status;

    if (context == NULL)
    {
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    }

    if (cols == 0U || rows == 0U)
    {
        return TERMAGE_STATUS_OK;
    }

    /* Per-row CUP + ECH (erase characters) covers a rectangular cell region. */
    for (r = 0U; r < rows; ++r)
    {
        char seq[48];
        int length;

        status = Halfblock_EmitCUP(context, row + r, col);

        if (status != TERMAGE_STATUS_OK)
        {
            return status;
        }

        length = snprintf(seq, sizeof seq, "\x1b[%uX", cols);

        if (length < 0 || (size_t)length >= sizeof seq)
        {
            return TERMAGE_STATUS_ENCODE;
        }

        status = Context_Emit(context, seq, (size_t)length);

        if (status != TERMAGE_STATUS_OK)
        {
            return status;
        }
    }

    return TERMAGE_STATUS_OK;
}

static termage_status Halfblock_DeleteAll(Context *context)
{
    (void)context;
    /* Halfblock has no server-side image store. */
    return TERMAGE_STATUS_OK;
}

static const BackendVTable s_halfblockVTable = {TERMAGE_PROTOCOL_HALFBLOCK,
                                                Halfblock_Draw,
                                                Halfblock_ClearScreen,
                                                Halfblock_ClearRegion,
                                                Halfblock_DeleteAll,
                                                {false, false, false, false, false, false, false,
                                                 true, false, false, false, false, false, true},
                                                Halfblock_PrepareSession,
                                                Halfblock_StopSession};

const BackendVTable *Halfblock_GetVTable(void)
{
    return &s_halfblockVTable;
}
