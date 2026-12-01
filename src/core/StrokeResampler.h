#pragma once
#include "Types.h"
#include <array>
#include <span>
namespace mp {
class StrokeResampler {
    Point previous_{};
    double remainder_{};
    std::array<Point, 512> points_{};

  public:
    void reset(Point p) {
        previous_ = p;
        remainder_ = 0;
    }
    std::span<const Point> update(Point p, double spacing, bool enabled);
    double remainder() const { return remainder_; }
};
} // namespace mp
