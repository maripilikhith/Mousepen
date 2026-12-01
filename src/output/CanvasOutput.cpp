#include "CanvasOutput.h"
#include <unordered_set>
namespace mp {
size_t CanvasOutput::pointCount() const {
    size_t n = active_ ? active_->points.size() : 0;
    for (auto &s : scene_)
        n += s->points.size();
    return n;
}
void CanvasOutput::retainHistory() {
    while (undo_.size() > 64)
        undo_.pop_front();
    // Shared immutable strokes make history cheap; cap retained point storage too.
    for (;;) {
        std::unordered_set<const Stroke *> seen;
        size_t count = 0;
        auto add = [&](const Scene &scene) {
            for (auto &s : scene)
                if (seen.insert(s.get()).second)
                    count += s->points.size();
        };
        add(scene_);
        for (auto &v : undo_)
            add(v);
        if (count <= 1000000 || undo_.empty())
            break;
        undo_.pop_front();
    }
}
bool CanvasOutput::begin(uint64_t id, Tool t, InkPoint p) {
    end(p.position);
    if (t == Tool::Pen && (scene_.size() >= 4096 || pointCount() >= 250000))
        return false;
    before_ = scene_;
    editing_ = true;
    changed_ = false;
    tool_ = t;
    if (t == Tool::Pen) {
        active_ = std::make_shared<Stroke>();
        active_->id = id;
        active_->width = settings_.penWidth;
        active_->color = settings_.color;
        active_->curve = settings_.curve;
        active_->tension = settings_.tension;
        active_->corners = settings_.corners;
        active_->points.reserve(2048);
        active_->points.push_back(p);
        changed_ = true;
        ++revision_;
    } else {
        erasePrevious_ = p.position;
        erase(p.position);
    }
    return true;
}
void CanvasOutput::erase(Point p) {
    std::erase_if(scene_, [&](const auto &stroke) {
        double radius = (settings_.eraserSize + stroke->width) / 2;
        const auto &v = stroke->points;
        bool hit = false;
        for (size_t i = 0; i < v.size() && !hit; ++i) {
            Point a = v[i].position, b = i ? v[i - 1].position : a;
            // Segment intersection plus endpoint distances, so fast sweeps cannot skip ink.
            Point u = p - erasePrevious_, w = b - a;
            double cross = u.x * w.y - u.y * w.x;
            if (std::abs(cross) > 1e-9) {
                Point z = a - erasePrevious_;
                double t = (z.x * w.y - z.y * w.x) / cross;
                double q = (z.x * u.y - z.y * u.x) / cross;
                hit = t >= 0 && t <= 1 && q >= 0 && q <= 1;
            }
            hit = hit || segmentDistance(a, erasePrevious_, p) <= radius ||
                  segmentDistance(b, erasePrevious_, p) <= radius ||
                  segmentDistance(p, a, b) <= radius || segmentDistance(erasePrevious_, a, b) <= radius;
        }
        if (hit) {
            changed_ = true;
            ++revision_;
        }
        return hit;
    });
    erasePrevious_ = p;
}
bool CanvasOutput::move(InkPoint p) {
    if (!editing_)
        return false;
    if (tool_ == Tool::Eraser) {
        erase(p.position);
        return true;
    }
    if (!active_)
        return false;
    if (active_->points.size() >= 50000 || pointCount() >= 250000)
        return false;
    if (distance(active_->points.back().position, p.position) > 1e-9) {
        if (std::abs(p.pressure - active_->points.front().pressure) > 1e-9)
            active_->uniformPressure = false;
        active_->points.push_back(p);
        ++revision_;
    }
    return true;
}
bool CanvasOutput::end(Point) {
    if (!editing_)
        return true;
    if (active_) {
        scene_.push_back(active_);
        active_.reset();
    }
    if (changed_) {
        undo_.push_back(std::move(before_));
        redo_.clear();
        retainHistory();
    }
    before_.clear();
    editing_ = changed_ = false;
    tool_ = Tool::Hover;
    return true;
}
Scene CanvasOutput::snapshot() const {
    Scene result = scene_;
    if (active_)
        result.push_back(std::make_shared<const Stroke>(*active_));
    return result;
}
bool CanvasOutput::undo() {
    end({});
    if (undo_.empty())
        return false;
    redo_.push_back(scene_);
    scene_ = std::move(undo_.back());
    undo_.pop_back();
    ++revision_;
    return true;
}
bool CanvasOutput::redo() {
    end({});
    if (redo_.empty())
        return false;
    undo_.push_back(scene_);
    scene_ = std::move(redo_.back());
    redo_.pop_back();
    ++revision_;
    return true;
}
void CanvasOutput::clear() {
    end({});
    if (scene_.empty())
        return;
    undo_.push_back(scene_);
    scene_.clear();
    redo_.clear();
    retainHistory();
    ++revision_;
}
} // namespace mp
