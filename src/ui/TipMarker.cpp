#include "TipMarker.h"

namespace mp {
namespace {
constexpr COLORREF transparent = RGB(255, 0, 255);
}
bool TipMarker::show(HWND target, Point tip) {
    if (!window_) {
        WNDCLASSW cls{};
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = L"MousePenTipMarker";
        cls.lpfnWndProc = proc;
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return false;
        // Disabled for WindowFromPoint; layered + transparent for cross-process mouse delivery.
        window_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                                      WS_EX_TOOLWINDOW,
                                  cls.lpszClassName, L"", WS_POPUP | WS_DISABLED, 0, 0, 1, 1, nullptr,
                                  nullptr, cls.hInstance, nullptr);
        if (!window_)
            return false;
        if (!SetLayeredWindowAttributes(window_, transparent, 255, LWA_COLORKEY)) {
            DestroyWindow(window_);
            window_ = nullptr;
            return false;
        }
    }
    radius_ = std::max(9, MulDiv(10, GetDpiForWindow(target), 96));
    visible_ = false;
    move(tip);
    UpdateWindow(window_);
    return visible_;
}
void TipMarker::move(Point tip) {
    if (!window_)
        return;
    POINT p{LONG(std::lround(tip.x)), LONG(std::lround(tip.y))};
    if (visible_ && p.x == last_.x && p.y == last_.y)
        return;
    int size = radius_ * 2 + 1;
    if (SetWindowPos(window_, HWND_TOPMOST, p.x - radius_, p.y - radius_, size, size,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        last_ = p;
        visible_ = true;
    }
}
void TipMarker::hide() {
    if (window_ && visible_)
        ShowWindow(window_, SW_HIDE);
    visible_ = false;
}
LRESULT CALLBACK TipMarker::proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATEANDEAT;
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps{};
        auto dc = BeginPaint(w, &ps);
        RECT r{};
        GetClientRect(w, &r);
        auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
        auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
        SetDCBrushColor(dc, transparent);
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
        // Contrasting outlines stay visible over light and dark ink. The center shows the page.
        int unit = std::max(1L, r.right / 15);
        auto disk = [&](int inset, COLORREF color) {
            SetDCBrushColor(dc, color);
            Ellipse(dc, inset, inset, r.right - inset, r.bottom - inset);
        };
        disk(0, RGB(20, 29, 40));
        disk(unit, RGB(255, 255, 255));
        disk(2 * unit, RGB(0, 198, 255));
        disk(4 * unit, RGB(20, 29, 40));
        disk(5 * unit, transparent);
        SelectObject(dc, pen);
        SelectObject(dc, brush);
        EndPaint(w, &ps);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
} // namespace mp
