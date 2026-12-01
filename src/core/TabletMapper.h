#pragma once
#include "Types.h"
#include "config/Settings.h"
namespace mp {
class TabletMapper {
    Bounds bounds_{};
    Point position_{600, 400};

  public:
    void setBounds(Bounds b) {
        if (b.valid()) {
            bounds_ = b;
            position_ = b.clamp(position_);
        }
    }
    Bounds bounds() const { return bounds_; }
    void anchor(Point p) {
        if (finite(p))
            position_ = bounds_.clamp(p);
    }
    Point position() const { return position_; }
    Point calibrated(Point raw, const Settings &s) const;
    Point move(Point calibratedDelta, Tool tool, const Settings &s, double adaptive = 1);
    static Point physicalToDip(Point p, double dpi) { return p * (96.0 / dpi); }
    static Point dipToPhysical(Point p, double dpi) { return p * (dpi / 96.0); }
};
} // namespace mp
