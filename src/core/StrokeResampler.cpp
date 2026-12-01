#include "StrokeResampler.h"
namespace mp {
std::span<const Point> StrokeResampler::update(Point p, double spacing, bool enabled) {
    size_t n = 0;
    double len = distance(p, previous_);
    if (len < 1e-12)
        return {points_.data(), 0};
    if (!enabled) {
        points_[n++] = p;
        remainder_ = 0;
    } else {
        spacing = std::max(.05, spacing);
        // Bounded work on discontinuities. Preserve endpoint, reset residual distance.
        if (len / spacing > 510) {
            points_[n++] = p;
            remainder_ = 0;
        } else {
            double offset = spacing - remainder_;
            while (offset <= len && n < points_.size()) {
                points_[n++] = mix(previous_, p, offset / len);
                offset += spacing;
            }
            remainder_ = std::fmod(remainder_ + len, spacing);
        }
    }
    previous_ = p;
    return {points_.data(), n};
}
} // namespace mp
