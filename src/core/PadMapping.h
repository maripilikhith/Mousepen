#pragma once
#include "Types.h"

namespace mp {
// Fit the selected page into the pad without stretching handwriting.
struct PadMapping {
    Bounds page;
    Bounds surface;
    double scale;

    static PadMapping fit(Bounds page, Bounds available) {
        const double scale = std::min((available.right - available.left) / (page.right - page.left),
                                      (available.bottom - available.top) / (page.bottom - page.top));
        const Point center{(available.left + available.right) / 2,
                           (available.top + available.bottom) / 2};
        const Point half{(page.right - page.left) * scale / 2, (page.bottom - page.top) * scale / 2};
        return {
            page, {center.x - half.x, center.y - half.y, center.x + half.x, center.y + half.y}, scale};
    }
    Point padTip(Point position) const {
        auto p = page.clamp(position);
        return {surface.left + (p.x - page.left) * scale, surface.top + (p.y - page.top) * scale};
    }
};
} // namespace mp
