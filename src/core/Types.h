#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mp {
struct Point {
    double x{}, y{};
    Point operator+(Point b) const { return {x + b.x, y + b.y}; }
    Point operator-(Point b) const { return {x - b.x, y - b.y}; }
    Point operator*(double s) const { return {x * s, y * s}; }
    Point operator/(double s) const { return {x / s, y / s}; }
    bool operator==(const Point &) const = default;
};
inline double length(Point p) {
    return std::hypot(p.x, p.y);
}
inline double distance(Point a, Point b) {
    return length(a - b);
}
inline double dot(Point a, Point b) {
    return a.x * b.x + a.y * b.y;
}
inline Point mix(Point a, Point b, double t) {
    return a + (b - a) * t;
}
inline bool finite(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.y);
}
struct Bounds {
    double left{}, top{}, right{1200}, bottom{800};
    Point clamp(Point p) const { return {std::clamp(p.x, left, right), std::clamp(p.y, top, bottom)}; }
    bool valid() const {
        return finite({left, top}) && finite({right, bottom}) && right > left && bottom > top;
    }
};
enum class Tool { Hover, Pen, Eraser };
enum class State { Disabled, Hover, Writing, Erasing };
enum Button : uint16_t { LeftDown = 1, LeftUp = 2, RightDown = 4, RightUp = 8 };
struct Sample {
    Point delta{};
    double seconds{}; // QPC receipt time, never a hardware timestamp.
    uint64_t sequence{}, device{};
    uint16_t buttons{};
    bool absolute{};
};
inline double segmentDistance(Point p, Point a, Point b) {
    auto v = b - a;
    double d = dot(v, v);
    return distance(p, a + v * (d > 1e-12 ? std::clamp(dot(p - a, v) / d, 0.0, 1.0) : 0.0));
}
} // namespace mp
