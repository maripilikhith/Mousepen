#pragma once
#include <windows.h>
#include "IInkOutput.h"
namespace mp {
// Hover moves the desktop pointer on the page. Only left-button contact adds ink.
class MouseDragOutput final : public IInkOutput {
    HWND target_{};
    POINT last_{};
    bool held_{}, positioned_{};
    DWORD error_{};
    bool overPage(POINT) const;
    bool moveTo(POINT);
    bool button(DWORD flag);

  public:
    static constexpr DWORD tag = 0x4d504447;
    void select(HWND target) {
        target_ = target;
        positioned_ = false;
        error_ = 0;
    }
    DWORD error() const { return error_; }
    bool hover(Point) override;
    bool begin(uint64_t, Tool, InkPoint) override;
    bool move(InkPoint) override;
    bool end(Point) override;
    void cancel() override;
};
} // namespace mp
