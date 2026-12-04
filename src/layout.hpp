#pragma once
#include <algorithm>
#include <stdexcept>

namespace hinam {
// Shared DPI-scaled grid.
struct Layout {
    float width;
    float dpi;
    float gap;
    float padding;
    float controlHeight;
    float panelHeight;
    static Layout make(float contentWidth, float viewportHeight, float dpiScale) {
        if (contentWidth <= 0 || dpiScale <= 0) throw std::invalid_argument("Invalid layout dimensions.");
        return {contentWidth, dpiScale, 12 * dpiScale, 16 * dpiScale, 38 * dpiScale,
                std::clamp(viewportHeight - 470 * dpiScale, 220 * dpiScale, 400 * dpiScale)};
    }
    float cell(int columns) const {
        if (columns <= 0) throw std::invalid_argument("Invalid grid column count.");
        return (width - (columns - 1) * gap) / columns;
    }
};
}
