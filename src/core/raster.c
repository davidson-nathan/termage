#include "core.h"

/* Split in scaled-image coordinates. All cuts are cell boundaries, so each
 * resulting tile can be positioned using CUP. The final cell may be partial. */
static bool Raster_Add(RasterPlan *plan, uint32_t baseCol, uint32_t baseRow, uint32_t cellW,
                       uint32_t cellH, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom)
{
    RasterTile *tile;
    if (right <= x || bottom <= y)
        return true;
    if (plan->count == TERMAGE_RASTER_MAX_TILES)
        return false;
    tile = &plan->tiles[plan->count++];
    tile->col = baseCol + x / cellW;
    tile->row = baseRow + y / cellH;
    tile->x = x;
    tile->y = y;
    tile->width = right - x;
    tile->height = bottom - y;
    return true;
}

static uint32_t Raster_Boundary(uint64_t cell, uint32_t base, uint32_t cellPx, uint32_t limit)
{
    uint64_t delta;
    if (cell <= base)
        return 0U;
    delta = cell - base;
    if (delta > (uint64_t)limit / cellPx)
        return limit;
    return (uint32_t)(delta * cellPx);
}

termage_status Raster_Plan(const Context *ctx, uint32_t col, uint32_t row, uint32_t width,
                           uint32_t height, RasterPlan *plan)
{
    RasterPlan next;
    uint32_t cw, ch, baseCol, baseRow;
    const termage_rect *masks;
    if (ctx == NULL || plan == NULL || col == 0U || row == 0U || width == 0U || height == 0U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    cw = ctx->metrics.cell_width_px;
    ch = ctx->metrics.cell_height_px;
    if (cw == 0U || ch == 0U)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    baseCol = col - 1U;
    baseRow = row - 1U;
    if ((uint64_t)baseCol + (width - 1U) / cw > UINT32_MAX
        || (uint64_t)baseRow + (height - 1U) / ch > UINT32_MAX)
        return TERMAGE_STATUS_INVALID_ARGUMENT;
    plan->count = 0U;
    (void)Raster_Add(plan, baseCol, baseRow, cw, ch, 0U, 0U, width, height);
    masks = ctx->occlusions.count <= TERMAGE_INLINE_OCCLUSIONS ? ctx->occlusions.inlineRects
                                                               : ctx->occlusions.heapRects;
    for (size_t m = 0U; m < ctx->occlusions.count; ++m)
    {
        const termage_rect *r = &masks[m];
        uint32_t l = Raster_Boundary(r->col, baseCol, cw, width);
        uint32_t t = Raster_Boundary(r->row, baseRow, ch, height);
        uint32_t right = Raster_Boundary((uint64_t)r->col + r->cols, baseCol, cw, width);
        uint32_t bottom = Raster_Boundary((uint64_t)r->row + r->rows, baseRow, ch, height);
        next.count = 0U;
        if (l == right || t == bottom)
            continue;
        for (size_t i = 0U; i < plan->count; ++i)
        {
            RasterTile a = plan->tiles[i];
            uint32_t ar = a.x + a.width, ab = a.y + a.height;
            uint32_t il = a.x > l ? a.x : l, it = a.y > t ? a.y : t;
            uint32_t ir = ar < right ? ar : right, ib = ab < bottom ? ab : bottom;
            if (il >= ir || it >= ib)
            {
                if (next.count == TERMAGE_RASTER_MAX_TILES)
                    return TERMAGE_STATUS_UNSUPPORTED;
                next.tiles[next.count++] = a;
                continue;
            }
            if (!Raster_Add(&next, baseCol, baseRow, cw, ch, a.x, a.y, ar, it)
                || !Raster_Add(&next, baseCol, baseRow, cw, ch, a.x, ib, ar, ab)
                || !Raster_Add(&next, baseCol, baseRow, cw, ch, a.x, it, il, ib)
                || !Raster_Add(&next, baseCol, baseRow, cw, ch, ir, it, ar, ib))
                return TERMAGE_STATUS_UNSUPPORTED;
        }
        plan->count = next.count;
        memcpy(plan->tiles, next.tiles, next.count * sizeof next.tiles[0]);
    }
    return TERMAGE_STATUS_OK;
}
