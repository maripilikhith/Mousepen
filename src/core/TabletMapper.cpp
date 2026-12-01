#include "TabletMapper.h"
namespace mp {
Point TabletMapper::calibrated(Point p, const Settings &s) const {
    return {p.x * s.unitsPerCountX, p.y * s.unitsPerCountY};
}
Point TabletMapper::move(Point p, Tool tool, const Settings &s, double adaptive) {
    if (tool == Tool::Pen) {
        double scale = (s.precision ? 0.5 : 1) * adaptive / s.magnification;
        p = {p.x * s.gainX * scale, p.y * s.gainY * scale};
    } else
        p = p * (tool == Tool::Eraser ? s.eraserGain : s.hoverGain);
    if (finite(p))
        position_ = bounds_.clamp(position_ + p);
    return position_;
}
} // namespace mp
