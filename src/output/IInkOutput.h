#pragma once
#include "core/Types.h"
namespace mp {
struct InkPoint {
    Point position;
    double pressure{0.5};
};
class IInkOutput {
  public:
    virtual ~IInkOutput() = default;
    virtual bool begin(uint64_t id, Tool tool, InkPoint point) = 0;
    virtual bool hover(Point point) = 0;
    virtual bool move(InkPoint point) = 0;
    virtual bool end(Point point) = 0;
    virtual void cancel() = 0;
};
} // namespace mp
