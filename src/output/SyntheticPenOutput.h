#pragma once
#include <windows.h>
#include "IInkOutput.h"
namespace mp {
// Callers serialize use across input, UI and cancellation threads.
class SyntheticPenOutput final : public IInkOutput {
    HSYNTHETICPOINTERDEVICE device_{};
    Point last_{};
    Tool tool_{Tool::Pen};
    bool contact_{}, inRange_{};
    DWORD error_{};
    POINTER_FLAGS errorFlags_{};
    Point errorPoint_{};
    bool send(Point, POINTER_FLAGS, double pressure);

  public:
    ~SyntheticPenOutput() override;
    bool open();
    bool begin(uint64_t, Tool, InkPoint) override;
    bool hover(Point) override;
    bool move(InkPoint) override;
    bool end(Point) override;
    void cancel() override;
    DWORD error() const { return error_; }
    POINTER_FLAGS errorFlags() const {return errorFlags_;}
    Point errorPoint() const {return errorPoint_;}
};
} // namespace mp
