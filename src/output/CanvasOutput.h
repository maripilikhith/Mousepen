#pragma once
#include "IInkOutput.h"
#include "config/Settings.h"
#include <memory>
#include <vector>
#include <deque>
namespace mp {
struct Stroke {
    uint64_t id{};
    double width{2}, tension{.65};
    int color{}, curve{};
    bool corners{true}, uniformPressure{true};
    std::vector<InkPoint> points;
};
using Scene = std::vector<std::shared_ptr<const Stroke>>;
class CanvasOutput final : public IInkOutput {
    Scene scene_;
    std::deque<Scene> undo_, redo_;
    Scene before_;
    std::shared_ptr<Stroke> active_;
    Tool tool_{Tool::Hover};
    Settings settings_;
    Point erasePrevious_{};
    bool editing_{}, changed_{};
    uint64_t revision_{};
    void erase(Point p);
    void retainHistory();

  public:
    void configure(Settings s) { settings_ = s; }
    bool begin(uint64_t id, Tool tool, InkPoint point) override;
    bool hover(Point) override { return true; }
    bool move(InkPoint point) override;
    bool end(Point) override;
    void cancel() override { end({}); }
    Scene snapshot() const;
    bool undo();
    bool redo();
    void clear();
    uint64_t revision() const { return revision_; }
    size_t strokeCount() const { return scene_.size() + (active_ ? 1 : 0); }
    size_t pointCount() const;
};
} // namespace mp
