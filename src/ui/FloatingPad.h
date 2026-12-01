#pragma once
#include <windows.h>
#include <string>
#include "core/PadMapping.h"

namespace mp {
class FloatingPad {
    HWND window_{};
    std::wstring hint_;
    bool writing_{};
    Point tip_{};
    PadMapping mapping_{};
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    void paint();

  public:
    ~FloatingPad() {
        if (window_)
            DestroyWindow(window_);
    }
    bool show(HINSTANCE instance, HMONITOR monitor);
    void hint(const wchar_t *text);
    void hide();
    bool map(Bounds target);
    double scale() const { return mapping_.scale; }
    void update(Point tip);
};
} // namespace mp
