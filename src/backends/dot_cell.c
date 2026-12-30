#include "platform/cells_windows.h"
#include "core.h"

#include "cell_common.h"
#include "geometry.h"

#include <stdlib.h>

static uint32_t DotCell_Depth(const Context *context)
{
    return context->colorDepthHint == 16 || context->colorDepthHint == 256
               ? (uint32_t)context->colorDepthHint
               : 24U;
}

static uint8_t DotCell_Luminance(const uint8_t *pixel, bool weighted)
{
    if (weighted)
    {
        return (uint8_t)((299U * pixel[0] + 587U * pixel[1] + 114U * pixel[2] + 500U) / 1000U);
    }
    return (uint8_t)(((uint32_t)pixel[0] + pixel[1] + pixel[2] + 1U) / 3U);
}

static void DotCell_ColorSpec(uint32_t depth, uint8_t r, uint8_t g, uint8_t b, CellColorSpec *spec)
{
    memset(spec, 0, sizeof *spec);
    spec->mode = (uint16_t)depth;
    spec->r = r;
    spec->g = g;
    spec->b = b;
    if (depth == 256U)
    {
        CellCommon_Quantize256(r, g, b, &spec->idx, NULL);
    }
    else if (depth == 16U)
    {
        Color_ToSpec16(r, g, b, spec);
    }
}

static bool DotCell_ColorEqual(const CellColorSpec *left, const CellColorSpec *right)
{
    if (left->mode != right->mode)
    {
        return false;
    }
    return left->mode == 24U ? left->r == right->r && left->g == right->g && left->b == right->b
                             : left->idx == right->idx;
}

static bool DotCell_AppendCodepoint(Buffer *buffer, uint32_t codepoint)
{
    uint8_t bytes[3] = {(uint8_t)(0xE0U | (codepoint >> 12U)),
                        (uint8_t)(0x80U | ((codepoint >> 6U) & 0x3FU)),
                        (uint8_t)(0x80U | (codepoint & 0x3FU))};
    return Buffer_Append(buffer, bytes, sizeof bytes);
}

static void DotCell_EncodeCell(const Image *sample, uint32_t x0, uint32_t y0, uint32_t grid,
                               bool low, uint8_t background[3], uint8_t foreground[3],
                               uint32_t *codepoint)
{
    static const uint8_t dotBits[4][2] = {{0U, 3U}, {1U, 4U}, {2U, 5U}, {6U, 7U}};
    uint64_t channelSums[3] = {0U, 0U, 0U};
    uint64_t litSums[3] = {0U, 0U, 0U};
    uint32_t totalCount = grid * grid;
    uint32_t mask = 0U;
    uint32_t litCount = 0U;

    for (uint32_t y = 0U; y < grid; ++y)
    {
        for (uint32_t x = 0U; x < grid; ++x)
        {
            const uint8_t *pixel =
                sample->pixels + (size_t)(y0 + y) * sample->stride + (size_t)(x0 + x) * 4U;
            for (uint32_t channel = 0U; channel < 3U; ++channel)
                channelSums[channel] += pixel[channel];
        }
    }
    for (uint32_t dotY = 0U; dotY < 4U; ++dotY)
    {
        for (uint32_t dotX = 0U; dotX < 2U; ++dotX)
        {
            uint32_t xStart = dotX * grid / 2U;
            uint32_t xEnd = (dotX + 1U) * grid / 2U;
            uint32_t yStart = dotY * grid / 4U;
            uint32_t yEnd = (dotY + 1U) * grid / 4U;
            uint64_t dotSums[3] = {0U, 0U, 0U};
            uint64_t dotLuminance = 0U;
            uint32_t dotCount = 0U;
            if (yEnd == yStart)
            {
                yStart = (dotY * grid + 2U) / 4U;
                if (yStart >= grid)
                    yStart = grid - 1U;
                yEnd = yStart + 1U;
            }
            for (uint32_t y = yStart; y < yEnd; ++y)
            {
                for (uint32_t x = xStart; x < xEnd; ++x)
                {
                    const uint8_t *pixel =
                        sample->pixels + (size_t)(y0 + y) * sample->stride + (size_t)(x0 + x) * 4U;
                    for (uint32_t channel = 0U; channel < 3U; ++channel)
                        dotSums[channel] += pixel[channel];
                    dotLuminance += DotCell_Luminance(pixel, !low);
                    dotCount += 1U;
                }
            }
            uint32_t bit = dotBits[dotY][dotX];
            if (dotCount != 0U && (dotLuminance + dotCount / 2U) / dotCount > 127U)
            {
                mask |= 1U << bit;
                for (uint32_t channel = 0U; channel < 3U; ++channel)
                    litSums[channel] += dotSums[channel];
                litCount += dotCount;
            }
        }
    }
    for (uint32_t channel = 0U; channel < 3U; ++channel)
    {
        background[channel] = (uint8_t)((channelSums[channel] + totalCount / 2U) / totalCount);
        foreground[channel] = litCount == 0U
                                  ? background[channel]
                                  : (uint8_t)((litSums[channel] + litCount / 2U) / litCount);
    }
    *codepoint = 0x2800U + mask;
}

static void DotCell_StopSession(Context *context)
{
    if (context == NULL)
        return;
    free(context->dotCellCurrentCells);
    free(context->dotCellPreviousCells);
    context->dotCellCurrentCells = NULL;
    context->dotCellPreviousCells = NULL;
    context->dotCellCellCount = 0U;
    context->dotCellSampleWidth = 0U;
    context->dotCellSampleHeight = 0U;
    context->dotCellSessionPrepared = false;
    context->dotCellPreviousValid = false;
    context->dotCellLastOutputBytes = 0U;
    Buffer_Destroy(&context->dotCellScaled);
    Buffer_Destroy(&context->dotCellFrame);
}

static termage_status DotCell_PrepareSession(Context *context)
{
    uint32_t grid;
    uint64_t width;
    uint64_t height;
    uint64_t cells;
    size_t pixelCount;
    size_t sampleBytes;

    if (context == NULL || !context->rendererTargetValid || context->rendererTargetCellCols == 0U
        || context->rendererTargetCellRows == 0U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    DotCell_StopSession(context);
    grid = context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW      ? 2U
           : context->cellResolution == TERMAGE_CELL_RESOLUTION_MEDIUM ? 4U
                                                                       : 8U;
    width = (uint64_t)context->rendererTargetCellCols * grid;
    height = (uint64_t)context->rendererTargetCellRows * grid;
    cells = (uint64_t)context->rendererTargetCellCols * context->rendererTargetCellRows;
    if (width == 0U || height == 0U || width > TERMAGE_MAX_IMAGE_DIMENSION
        || height > TERMAGE_MAX_IMAGE_DIMENSION || cells > TERMAGE_MAX_IMAGE_PIXELS
        || cells > SIZE_MAX / sizeof(termage_cell) || height > SIZE_MAX / (size_t)width
        || !Termage_SizeMul((size_t)width, (size_t)height, &pixelCount)
        || pixelCount > TERMAGE_MAX_IMAGE_PIXELS || !Termage_SizeMul(pixelCount, 4U, &sampleBytes)
        || sampleBytes > TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        return TERMAGE_STATUS_INVALID_ARGUMENT;

    context->dotCellCurrentCells = calloc((size_t)cells, sizeof(termage_cell));
    context->dotCellPreviousCells = calloc((size_t)cells, sizeof(termage_cell));
    if (context->dotCellCurrentCells == NULL || context->dotCellPreviousCells == NULL
        || !Buffer_InitLimited(&context->dotCellScaled, sampleBytes,
                               TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        || !Buffer_InitLimited(&context->dotCellFrame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
    {
        DotCell_StopSession(context);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    context->dotCellCellCount = (size_t)cells;
    context->dotCellSampleWidth = (uint32_t)width;
    context->dotCellSampleHeight = (uint32_t)height;
    context->dotCellSessionPrepared = true;
    return TERMAGE_STATUS_OK;
}

static termage_status DotCell_DrawSession(Context *context, const Image *image)
{
    Image scaled;
    uint32_t grid;
    uint32_t left = context->rendererTargetCellCol - 1U;
    uint32_t top = context->rendererTargetCellRow - 1U;
    uint32_t cols = context->rendererTargetCellCols;
    uint32_t rows = context->rendererTargetCellRows;
    size_t changed = 0U;
    bool dense;
    bool protectedCell = false;
    termage_status status;

    grid = context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW      ? 2U
           : context->cellResolution == TERMAGE_CELL_RESOLUTION_MEDIUM ? 4U
                                                                       : 8U;
    context->dotCellScaled.count =
        (size_t)context->dotCellSampleWidth * context->dotCellSampleHeight * 4U;
    status = Scale_BoxToBuffer(image, context->dotCellSampleWidth, context->dotCellSampleHeight,
                               context->dotCellScaled.data, context->dotCellScaled.capacity);
    if (status != TERMAGE_STATUS_OK)
        return status;
    memset(&scaled, 0, sizeof scaled);
    scaled.pixels = context->dotCellScaled.data;
    scaled.width = context->dotCellSampleWidth;
    scaled.height = context->dotCellSampleHeight;
    scaled.stride = scaled.width * 4U;
    Composite_OverBg(&scaled, context->backgroundRgba);
    if (context->cellDither == TERMAGE_CELL_DITHER_FS)
        CellCommon_Dither(&scaled, (int)DotCell_Depth(context));

    for (uint32_t row = 0U; row < rows; ++row)
    {
        for (uint32_t col = 0U; col < cols; ++col)
        {
            size_t index = (size_t)row * cols + col;
            uint8_t background[3];
            uint8_t foreground[3];
            uint32_t codepoint;
            uint32_t fgRgb;
            uint32_t bgRgb;
            DotCell_EncodeCell(&scaled, col * grid, row * grid, grid,
                               context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW, background,
                               foreground, &codepoint);
            fgRgb = ((uint32_t)foreground[0] << 16U) | ((uint32_t)foreground[1] << 8U)
                    | foreground[2] | ((codepoint - 0x2800U) << 24U);
            bgRgb =
                ((uint32_t)background[0] << 16U) | ((uint32_t)background[1] << 8U) | background[2];
            context->dotCellCurrentCells[index].fg = fgRgb;
            context->dotCellCurrentCells[index].bg = bgRgb;
            if (Context_Occluded(context, left + col + 1U, top + row + 1U))
                protectedCell = true;
            else if (!context->dotCellPreviousValid
                     || !CellCommon_CellEqual(&context->dotCellCurrentCells[index],
                                              &context->dotCellPreviousCells[index]))
                changed += 1U;
        }
    }

#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        status = CellCommon_DrawNativeChanged(context, left + 1U, top + 1U, cols, rows,
                                    context->dotCellCurrentCells, context->dotCellPreviousCells,
                                    context->dotCellPreviousValid, true);
        if (status == TERMAGE_STATUS_OK)
        {
            memcpy(context->dotCellPreviousCells, context->dotCellCurrentCells,
                   context->dotCellCellCount * sizeof(termage_cell));
            context->dotCellPreviousValid = !protectedCell;
        }
        return status;
    }
#endif
    context->dotCellLastOutputBytes = 0U;
    if (changed == 0U)
    {
        if (protectedCell)
            context->dotCellPreviousValid = false;
        return TERMAGE_STATUS_OK;
    }
    dense =
        !context->dotCellPreviousValid || CellCommon_IsDense(changed, context->dotCellCellCount);
    Buffer_Clear(&context->dotCellFrame);
    for (uint32_t row = 0U; row < rows; ++row)
    {
        uint32_t col = 0U;
        while (col < cols)
        {
            uint32_t start;
            uint32_t end;
            bool haveSgr = false;
            CellColorSpec previousFg = {0};
            CellColorSpec previousBg = {0};

            while (col < cols
                   && (Context_Occluded(context, left + col + 1U, top + row + 1U)
                       || (!dense
                           && CellCommon_CellEqual(
                               &context->dotCellCurrentCells[(size_t)row * cols + col],
                               &context->dotCellPreviousCells[(size_t)row * cols + col]))))
                col += 1U;
            if (col == cols)
                break;
            start = col;
            col += 1U;
            if (!dense)
            {
                while (col < cols && !Context_Occluded(context, left + col + 1U, top + row + 1U)
                       && !CellCommon_CellEqual(
                           &context->dotCellCurrentCells[(size_t)row * cols + col],
                           &context->dotCellPreviousCells[(size_t)row * cols + col]))
                    col += 1U;
            }
            end = col;
            if (context->embedded)
            {
                if (!Buffer_AppendCString(&context->dotCellFrame, "\x1b[")
                    || !Buffer_AppendU32(&context->dotCellFrame, top + row + 1U)
                    || !Buffer_AppendByte(&context->dotCellFrame, ';')
                    || !Buffer_AppendU32(&context->dotCellFrame, left + start + 1U)
                    || !Buffer_AppendByte(&context->dotCellFrame, 'H'))
                    return TERMAGE_STATUS_OUT_OF_MEMORY;
            }
            else
            {
                status = CellCommon_AppendMove(&context->dotCellFrame, top + row + 1U,
                                               left + start + 1U);
                if (status != TERMAGE_STATUS_OK)
                    return status;
            }
            for (uint32_t outputCol = start; outputCol < end; ++outputCol)
            {
                const termage_cell *cell =
                    &context->dotCellCurrentCells[(size_t)row * cols + outputCol];
                uint32_t mask = cell->fg >> 24U;
                uint32_t fgRgb = cell->fg & 0xFFFFFFU;
                CellColorSpec fg;
                CellColorSpec bg;
                fg = (CellColorSpec){(uint16_t)DotCell_Depth(context), (uint8_t)(fgRgb >> 16U),
                                     (uint8_t)(fgRgb >> 8U), (uint8_t)fgRgb, 0U};
                bg = (CellColorSpec){(uint16_t)DotCell_Depth(context), (uint8_t)(cell->bg >> 16U),
                                     (uint8_t)(cell->bg >> 8U), (uint8_t)cell->bg, 0U};
                if (fg.mode == 256U)
                {
                    CellCommon_Quantize256(fg.r, fg.g, fg.b, &fg.idx, NULL);
                    CellCommon_Quantize256(bg.r, bg.g, bg.b, &bg.idx, NULL);
                }
                else if (fg.mode == 16U)
                {
                    Color_ToSpec16(fg.r, fg.g, fg.b, &fg);
                    Color_ToSpec16(bg.r, bg.g, bg.b, &bg);
                }
                if (!haveSgr || !DotCell_ColorEqual(&fg, &previousFg)
                    || !DotCell_ColorEqual(&bg, &previousBg))
                {
                    status = CellCommon_AppendSgr(&context->dotCellFrame, &fg, &bg);
                    if (status != TERMAGE_STATUS_OK)
                        return status;
                    previousFg = fg;
                    previousBg = bg;
                    haveSgr = true;
                }
                if (!DotCell_AppendCodepoint(&context->dotCellFrame, 0x2800U + mask))
                    return TERMAGE_STATUS_OUT_OF_MEMORY;
            }
        }
    }
    if (!Buffer_AppendCString(&context->dotCellFrame, "\x1b[0m"))
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    status = Context_Emit(context, context->dotCellFrame.data, context->dotCellFrame.count);
    if (status != TERMAGE_STATUS_OK)
        return status;
    for (size_t index = 0U; index < context->dotCellCellCount; ++index)
    {
        uint32_t col = (uint32_t)(index % cols);
        uint32_t row = (uint32_t)(index / cols);
        if (!Context_Occluded(context, left + col + 1U, top + row + 1U))
            context->dotCellPreviousCells[index] = context->dotCellCurrentCells[index];
    }
    context->dotCellPreviousValid = !protectedCell;
    context->dotCellLastOutputBytes = context->dotCellFrame.count;
    return TERMAGE_STATUS_OK;
}

static termage_status DotCell_Draw(Context *context, const Image *image,
                                   const termage_placement *placement)
{
    Place_Input input;
    Place_Result result;
    Image scaled;
    Buffer frame = {0};
    Buffer sampleBuffer = {0};
    uint32_t grid;
    uint32_t sampleWidth;
    uint32_t sampleHeight;
    size_t bytes;
    termage_status status;

    if (context == NULL || image == NULL || placement == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (context->rendererSubmitting && context->dotCellSessionPrepared)
        return DotCell_DrawSession(context, image);
    grid = context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW      ? 2U
           : context->cellResolution == TERMAGE_CELL_RESOLUTION_MEDIUM ? 4U
                                                                       : 8U;
    memset(&input, 0, sizeof input);
    input.imageW = image->width;
    input.imageH = image->height;
    input.targetCols = placement->cols;
    input.targetRows = placement->rows;
    input.preserveAspect = placement->preserve_aspect != 0;
    input.halign = placement->halign;
    input.valign = placement->valign;
    input.metrics = context->metrics;
    if (!context->metricsExact || input.metrics.cell_width_px == 0U
        || input.metrics.cell_height_px == 0U)
    {
        input.metrics.cell_width_px = 8U;
        input.metrics.cell_height_px = 16U;
    }
    status = Place_ComputeDraw(placement, &input, &result);
    if (status != TERMAGE_STATUS_OK)
        return status;
#if TERMAGE_OS_WINDOWS
    if (!Native_Enabled(context))
#endif
    status = Place_EmitCursorOrigin(context, placement, &result);
    if (status != TERMAGE_STATUS_OK)
        return status;
    if (result.cellCols > UINT32_MAX / grid || result.cellRows > UINT32_MAX / grid)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    sampleWidth = result.cellCols * grid;
    sampleHeight = result.cellRows * grid;
    if (sampleWidth == 0U || sampleHeight == 0U || sampleWidth > TERMAGE_MAX_IMAGE_DIMENSION
        || sampleHeight > TERMAGE_MAX_IMAGE_DIMENSION
        || !Termage_SizeMul(sampleWidth, sampleHeight, &bytes)
        || !Termage_SizeMul(bytes, 4U, &bytes) || bytes > TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    if (!Buffer_InitLimited(&sampleBuffer, bytes, TERMAGE_MAX_PNG_UNCOMPRESSED_BYTES)
        || !Buffer_InitLimited(&frame, 4096U, TERMAGE_WRITER_MAX_PACKET_BYTES))
    {
        Buffer_Destroy(&sampleBuffer);
        Buffer_Destroy(&frame);
        return TERMAGE_STATUS_OUT_OF_MEMORY;
    }
    status = Scale_BoxToBuffer(image, sampleWidth, sampleHeight, sampleBuffer.data,
                               sampleBuffer.capacity);
    if (status != TERMAGE_STATUS_OK)
        goto done;
    memset(&scaled, 0, sizeof scaled);
    scaled.pixels = sampleBuffer.data;
    scaled.width = sampleWidth;
    scaled.height = sampleHeight;
    scaled.stride = sampleWidth * 4U;
    Composite_OverBg(&scaled, context->backgroundRgba);
    if (context->cellDither == TERMAGE_CELL_DITHER_FS)
        CellCommon_Dither(&scaled, (int)DotCell_Depth(context));
    uint32_t left = context->rendererSubmitting
                        ? context->rendererTargetCellCol - 1U
                        : context->origin.col
                              + ((placement->padding.top || placement->padding.right
                                  || placement->padding.bottom || placement->padding.left)
                                     ? result.cellCol - 1U
                                     : 0U);
    uint32_t top = context->rendererSubmitting
                       ? context->rendererTargetCellRow - 1U
                       : context->origin.row
                             + ((placement->padding.top || placement->padding.right
                                 || placement->padding.bottom || placement->padding.left)
                                    ? result.cellRow - 1U
                                    : 0U);
#if TERMAGE_OS_WINDOWS
    if (Native_Enabled(context))
    {
        NativeCells native;
        status = Native_Begin(&native, context, left + 1U, top + 1U, result.cellCols, result.cellRows);
        if (status != TERMAGE_STATUS_OK) goto done;
        for (uint32_t y = 0; y < result.cellRows; ++y)
            for (uint32_t x = 0; x < result.cellCols; ++x)
            {
                uint8_t bg[3], fg[3];
                uint32_t glyph;
                if (Context_Occluded(context, left + x + 1U, top + y + 1U)) continue;
                DotCell_EncodeCell(&scaled, x * grid, y * grid, grid,
                                   context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW, bg, fg, &glyph);
                Native_Put(&native, x, y, glyph, ((uint32_t)fg[0]<<16)|((uint32_t)fg[1]<<8)|fg[2],
                           ((uint32_t)bg[0]<<16)|((uint32_t)bg[1]<<8)|bg[2]);
            }
        status = Native_End(&native, !context->embedded && !context->rendererSubmitting);
        goto done;
    }
#endif
    bool anchorRows = context->rendererSubmitting && !context->embedded;
    for (uint32_t row = 0U; row < result.cellRows; ++row)
    {
        bool haveSgr = false;
        CellColorSpec previousFg = {0};
        CellColorSpec previousBg = {0};
        if (context->embedded)
        {
            if (!Buffer_AppendCString(&frame, "\x1b[") || !Buffer_AppendU32(&frame, top + row + 1U)
                || !Buffer_AppendByte(&frame, ';') || !Buffer_AppendU32(&frame, left + 1U)
                || !Buffer_AppendByte(&frame, 'H'))
            {
                status = TERMAGE_STATUS_OUT_OF_MEMORY;
                goto done;
            }
        }
        else if (anchorRows)
        {
            status = CellCommon_AppendMove(&frame, top + row + 1U, left + 1U);
            if (status != TERMAGE_STATUS_OK)
                goto done;
        }
        for (uint32_t col = 0U; col < result.cellCols; ++col)
        {
            uint8_t background[3];
            uint8_t foreground[3];
            CellColorSpec fg;
            CellColorSpec bg;
            uint32_t codepoint;
            if (Context_Occluded(context, left + col + 1U, top + row + 1U))
            {
                if (col + 1U < result.cellCols
                    && !Context_Occluded(context, left + col + 2U, top + row + 1U)
                    && (!Buffer_AppendCString(&frame, "\x1b[")
                        || !Buffer_AppendU32(&frame, left + col + 2U)
                        || !Buffer_AppendByte(&frame, 'G')))
                {
                    status = TERMAGE_STATUS_OUT_OF_MEMORY;
                    goto done;
                }
                continue;
            }
            DotCell_EncodeCell(&scaled, col * grid, row * grid, grid,
                               context->cellResolution == TERMAGE_CELL_RESOLUTION_LOW, background,
                               foreground, &codepoint);
            DotCell_ColorSpec(DotCell_Depth(context), foreground[0], foreground[1], foreground[2],
                              &fg);
            DotCell_ColorSpec(DotCell_Depth(context), background[0], background[1], background[2],
                              &bg);
            if (!haveSgr || !DotCell_ColorEqual(&fg, &previousFg)
                || !DotCell_ColorEqual(&bg, &previousBg))
            {
                status = CellCommon_AppendSgr(&frame, &fg, &bg);
                if (status != TERMAGE_STATUS_OK)
                    goto done;
                previousFg = fg;
                previousBg = bg;
                haveSgr = true;
            }
            if (!DotCell_AppendCodepoint(&frame, codepoint))
            {
                status = TERMAGE_STATUS_OUT_OF_MEMORY;
                goto done;
            }
        }
        if (row + 1U < result.cellRows)
        {
            if (context->embedded)
            {
                if (!Buffer_AppendCString(&frame, "\x1b[")
                    || !Buffer_AppendU32(&frame, top + row + 2U) || !Buffer_AppendByte(&frame, ';')
                    || !Buffer_AppendU32(&frame, left + 1U) || !Buffer_AppendByte(&frame, 'H'))
                {
                    status = TERMAGE_STATUS_OUT_OF_MEMORY;
                    goto done;
                }
            }
            else if (!anchorRows)
                status = CellCommon_AppendNextRow(&frame, result.cellCols);
            if (status != TERMAGE_STATUS_OK)
                goto done;
        }
    }
    if (!Buffer_AppendCString(&frame, context->embedded || anchorRows ? "\x1b[0m" : "\x1b[0m\n"))
    {
        status = TERMAGE_STATUS_OUT_OF_MEMORY;
        goto done;
    }
    status = Context_Emit(context, frame.data, frame.count);

done:
    Buffer_Destroy(&sampleBuffer);
    Buffer_Destroy(&frame);
    return status;
}

static termage_status DotCell_ClearScreen(Context *context)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, 1, 1, 0, 0, true, &nativeStatus))
        return nativeStatus;

    return context == NULL ? TERMAGE_STATUS_INVALID_ARGUMENT
                           : Context_Emit(context, "\x1b[2J\x1b[H", 7U);
}

static termage_status DotCell_ClearRegion(Context *context, uint32_t col, uint32_t row,
                                          uint32_t cols, uint32_t rows)
{
    termage_status nativeStatus;
    if (Native_TryClear(context, col, row, cols, rows, false, &nativeStatus))
        return nativeStatus;

    if (context == NULL)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    for (uint32_t index = 0U; index < rows; ++index)
    {
        char sequence[64];
        int length;
        if (cols == 0U)
            return TERMAGE_STATUS_OK;
        length = snprintf(sequence, sizeof sequence, "\x1b[%u;%uH\x1b[%uX", row + index, col, cols);
        if (length < 0 || (size_t)length >= sizeof sequence)
            return TERMAGE_STATUS_ENCODE;
        termage_status status = Context_Emit(context, sequence, (size_t)length);
        if (status != TERMAGE_STATUS_OK)
            return status;
    }
    return TERMAGE_STATUS_OK;
}

static termage_status DotCell_DeleteAll(Context *context)
{
    (void)context;
    return TERMAGE_STATUS_OK;
}

static const BackendVTable s_dotCellVTable = {TERMAGE_PROTOCOL_DOT_CELL,
                                              DotCell_Draw,
                                              DotCell_ClearScreen,
                                              DotCell_ClearRegion,
                                              DotCell_DeleteAll,
                                              {false, false, false, false, false, false, false,
                                               true, false, false, false, false, false, true},
                                              DotCell_PrepareSession,
                                              DotCell_StopSession};

const BackendVTable *DotCell_GetVTable(void)
{
    return &s_dotCellVTable;
}
