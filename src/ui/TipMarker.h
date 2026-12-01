#pragma once
#include <windows.h>
#include "core/Types.h"

namespace mp {
class TipMarker {
    HWND window_{};
    POINT last_{};
    int radius_{};
    bool visible_{};
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);

  public:
    ~TipMarker() {
        if (window_)
            DestroyWindow(window_);
    }
    bool show(HWND target, Point tip);
    void move(Point tip);
    void hide();
};
} // namespace mp
