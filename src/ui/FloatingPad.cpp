#include "FloatingPad.h"
namespace mp {
bool FloatingPad::show(HINSTANCE instance, HMONITOR monitor) {
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(monitor, &mi))
        return false;
    if (!window_) {
        WNDCLASSW cls{};
        cls.hInstance = instance;
        cls.lpszClassName = L"MousePenFloatingPad";
        cls.lpfnWndProc = proc;
        cls.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
            return false;
        window_ = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, cls.lpszClassName,
                                  L"MousePen drawing pad", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                  instance, this);
        if (!window_)
            return false;
    }
    auto r = mi.rcWork;
    int w = std::clamp(int((r.right - r.left) * .27), 230, 460);
    int h = std::clamp(int((r.bottom - r.top) * .26), 150, 300);
    SetWindowPos(window_, HWND_TOPMOST, r.right - w - 12, r.bottom - h - 12, w, h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return true;
}
void FloatingPad::hint(const wchar_t *text) {
    hint_ = text;
    writing_ = false;
    if (window_)
        InvalidateRect(window_, nullptr, FALSE);
}
void FloatingPad::hide() {
    writing_ = false;
    if (window_)
        ShowWindow(window_, SW_HIDE);
}
bool FloatingPad::map(Bounds page) {
    RECT screen{}, client{};
    GetWindowRect(window_, &screen);
    GetClientRect(window_, &client);
    if (!page.valid() || !(page.right < screen.left || page.left >= screen.right ||
                           page.bottom < screen.top || page.top >= screen.bottom))
        return false;
    mapping_ = PadMapping::fit(page, {12, 42, double(client.right - 12), double(client.bottom - 12)});
    writing_ = true;
    return true;
}
void FloatingPad::update(Point tip) {
    tip_ = mapping_.padTip(tip);
    InvalidateRect(window_, nullptr, FALSE);
}
LRESULT CALLBACK FloatingPad::proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE)
        SetWindowLongPtrW(w, GWLP_USERDATA,
                          (LONG_PTR) reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
    auto self = reinterpret_cast<FloatingPad *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (m == WM_MOUSEACTIVATE)
        return MA_NOACTIVATEANDEAT;
    if (m == WM_PAINT && self && self->window_) {
        self->paint();
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
void FloatingPad::paint() {
    PAINTSTRUCT ps{};
    auto dc = BeginPaint(window_, &ps);
    RECT r{};
    GetClientRect(window_, &r);
    SetDCBrushColor(dc, RGB(28, 39, 50));
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    auto old = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 249, 249));
    RECT label{12, 10, r.right - 12, r.bottom - 8};
    DrawTextW(dc, writing_ ? L"MousePen    |    Left: write    Esc: finish" : hint_.c_str(), -1, &label,
              DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);
    if (writing_) {
        auto b = mapping_.surface;
        RECT field{LONG(b.left), LONG(b.top), LONG(b.right) + 1, LONG(b.bottom) + 1};
        SetDCBrushColor(dc, RGB(228, 238, 240));
        FillRect(dc, &field, (HBRUSH)GetStockObject(DC_BRUSH));
        int x = int(std::lround(tip_.x)), y = int(std::lround(tip_.y));
        MoveToEx(dc, x - 7, y, nullptr);
        LineTo(dc, x + 8, y);
        MoveToEx(dc, x, y - 7, nullptr);
        LineTo(dc, x, y + 8);
    }
    SelectObject(dc, old);
    EndPaint(window_, &ps);
}
} // namespace mp
