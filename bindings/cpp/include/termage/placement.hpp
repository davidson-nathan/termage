#ifndef TERMAGE_PLACEMENT_HPP
#define TERMAGE_PLACEMENT_HPP

#include <termage.h>

#include <cstdint>

namespace termage
{

using CellPadding = termage_cell_padding;

struct Layer
{
    termage_layer_plane plane = TERMAGE_LAYER_ABOVE_TEXT;
    uint32_t order = 0;

    [[nodiscard]] termage_layer ToC() const noexcept
    {
        termage_layer out{};
        out.plane = plane;
        out.order = order;
        return out;
    }

    static Layer AboveText(uint32_t order = 0) noexcept
    {
        Layer layer;
        layer.plane = TERMAGE_LAYER_ABOVE_TEXT;
        layer.order = order;
        return layer;
    }

    static Layer BehindText(uint32_t order = 0) noexcept
    {
        Layer layer;
        layer.plane = TERMAGE_LAYER_BEHIND_TEXT;
        layer.order = order;
        return layer;
    }

    static Layer BehindBackground(uint32_t order = 0) noexcept
    {
        Layer layer;
        layer.plane = TERMAGE_LAYER_BEHIND_BACKGROUND;
        layer.order = order;
        return layer;
    }
};

class Placement
{
  public:
    Placement() = default;

    Placement &Cols(uint32_t cols) noexcept
    {
        m_cols = cols;
        return *this;
    }

    Placement &Rows(uint32_t rows) noexcept
    {
        m_rows = rows;
        return *this;
    }

    Placement &PreserveAspect(bool preserve) noexcept
    {
        m_preserveAspect = preserve ? 1 : 0;
        return *this;
    }

    Placement &HAlign(int32_t halign) noexcept
    {
        m_halign = halign;
        return *this;
    }

    Placement &VAlign(int32_t valign) noexcept
    {
        m_valign = valign;
        return *this;
    }

    Placement &SetLayer(Layer layer) noexcept
    {
        m_layer = layer;
        return *this;
    }

    Placement &OffsetXPx(uint32_t offsetXPx) noexcept
    {
        m_offsetXPx = offsetXPx;
        return *this;
    }

    Placement &OffsetYPx(uint32_t offsetYPx) noexcept
    {
        m_offsetYPx = offsetYPx;
        return *this;
    }

    Placement &Padding(CellPadding padding) noexcept
    {
        m_padding = padding;
        return *this;
    }

    [[nodiscard]] termage_placement ToC() const noexcept
    {
        termage_placement placement{};
        placement.cols = m_cols;
        placement.rows = m_rows;
        placement.preserve_aspect = m_preserveAspect;
        placement.halign = m_halign;
        placement.valign = m_valign;
        placement.layer = m_layer.ToC();
        placement.offset_x_px = m_offsetXPx;
        placement.offset_y_px = m_offsetYPx;
        placement.padding = m_padding;
        return placement;
    }

  private:
    uint32_t m_cols = 0;
    uint32_t m_rows = 0;
    int m_preserveAspect = 1;
    int32_t m_halign = 0;
    int32_t m_valign = 0;
    Layer m_layer{};
    uint32_t m_offsetXPx = 0;
    uint32_t m_offsetYPx = 0;
    CellPadding m_padding{};
};

} // namespace termage

#endif /* TERMAGE_PLACEMENT_HPP */
