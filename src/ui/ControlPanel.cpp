#include "ControlPanel.h"
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <sstream>
#include <iomanip>
namespace mp {
HWND ControlPanel::add(const wchar_t *cls, const wchar_t *name, DWORD style, int id, int x, int y,
                       int width, int height) {
    x = int(x * scale_);
    y = int(y * scale_);
    width = int(width * scale_);
    height = int(height * scale_);
    HWND w = CreateWindowExW(wcscmp(cls, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0, cls, name,
                             WS_CHILD | WS_VISIBLE | style, x, y, width, height, window_,
                             reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
    items_.push_back({w, x, y, width, height});
    return w;
}
void ControlPanel::create(HWND parent, HINSTANCE instance, const Settings &s) {
    WNDCLASSW c{};
    c.lpfnWndProc = proc;
    c.hInstance = instance;
    c.lpszClassName = L"MousePenControls";
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&c);
    window_ = CreateWindowExW(0, c.lpszClassName, L"Controls", WS_CHILD | WS_VISIBLE | WS_VSCROLL, 0, 0,
                              280, 800, parent, nullptr, instance, this);
    scale_ = GetDpiForWindow(parent) / 96.0f;
    font_ = CreateFontW(-int(14 * scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                        L"Segoe UI");
    int y = 16;
    auto label = [&](const wchar_t *t) {
        add(L"STATIC", t, 0, 0, 16, y, 242, 22);
        y += 28;
    };
    auto button = [&](const wchar_t *t, int id) {
        add(L"BUTTON", t, WS_TABSTOP | BS_PUSHBUTTON, id, 16, y, 240, 32);
        y += 40;
    };
    auto combo = [&](const wchar_t *title, int id, std::initializer_list<const wchar_t *> choices) {
        label(title);
        auto w = add(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, id, 16, y, 240, 220);
        for (auto t : choices)
            SendMessageW(w, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
        y += 34;
    };
    auto number = [&](const wchar_t *title, int id) {
        add(L"STATIC", title, 0, 0, 16, y + 4, 160, 22);
        add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, id, 184, y, 72, 25);
        y += 33;
    };
    auto check = [&](const wchar_t *title, int id) {
        add(L"BUTTON", title, WS_TABSTOP | BS_AUTOCHECKBOX, id, 16, y, 240, 25);
        y += 28;
    };
    label(L"VIRTUAL GRAPHICS TABLET");
    button(L"Show bottom-right pad  [F7]", ShowPad);
    label(L"In Keep, press F7 at two corners.");
    button(L"Write in another app  [F8]", ExternalWrite);
    button(L"Open Google Keep", OpenKeep);
    label(L"Keep: New note with drawing.");
    label(L"Point on the page, press F8.");
    button(L"Practice canvas  [F2]", Enable);
    label(L"Esc releases mouse. Left writes.");
    label(L"Keep tools control color / erase.");
    label(L"Writing size / speed  (0.1x - 1.3x)");
    add(TRACKBAR_CLASSW, L"", TBS_AUTOTICKS | WS_TABSTOP, WritingSpeed, 12, y, 250, 32);
    SendMessageW(item(WritingSpeed), TBM_SETRANGE, TRUE, MAKELPARAM(10, 130));
    y += 42;
    button(L"Calibrate mouse (10 cm)", Calibrate);
    combo(L"Writing profile", Profile,
          {L"Mathematics", L"Micro handwriting", L"Notes", L"Diagrams", L"Fast writing", L"Custom"});
    label(L"Magnification  (1x - 10x)");
    add(TRACKBAR_CLASSW, L"", TBS_AUTOTICKS | WS_TABSTOP, Zoom, 12, y, 250, 32);
    SendMessageW(item(Zoom), TBM_SETRANGE, TRUE, MAKELPARAM(10, 100));
    y += 42;
    number(L"X gain", GainX);
    number(L"Y gain", GainY);
    check(L"Link X and Y gains", Linked);
    number(L"Hover speed", HoverSpeed);
    number(L"Eraser speed", EraserSpeed);
    check(L"Half-speed precision", Precision);
    number(L"Stabilization (%)", Stabilization);
    number(L"Pen width (px)", PenWidth);
    number(L"Eraser diameter (px)", EraserSize);
    check(L"One Euro filtering", OneEuro);
    check(L"Preserve sharp corners", Corners);
    button(L"Center magnified view  [C]", Recenter);
    add(L"BUTTON", L"Undo", WS_TABSTOP, Undo, 16, y, 115, 30);
    add(L"BUTTON", L"Redo", WS_TABSTOP, Redo, 141, y, 115, 30);
    y += 38;
    button(L"Save PNG", Export);
    button(L"Fullscreen  [F11]", Fullscreen);
    combo(L"Paper", Paper, {L"Grid", L"Ruled", L"Dots", L"Blank"});
    combo(L"Ink color", Color, {L"Navy", L"Black", L"Blue", L"Red", L"Green"});
    combo(L"Curve rendering", Curve,
          {L"Linear (causal baseline)", L"Bounded quadratic", L"Bounded cubic"});
    label(L"ADVANCED HANDWRITING");
    number(L"Jitter (calibrated units)", Jitter);
    number(L"Curve tension (0 - 1)", Tension);
    number(L"Sample spacing (px)", Spacing);
    number(L"Landing protection (ms)", LandingMs);
    number(L"Landing tolerance", LandingTolerance);
    check(L"Clean landing", Landing);
    check(L"Distance resampling", Resampling);
    check(L"Adaptive movement gain", Adaptive);
    check(L"Simulated pressure", Pressure);
    check(L"Wheel changes zoom", Wheel);
    button(L"Select writing region", Area);
    button(L"Reset writing region", ResetArea);
    button(L"Add demonstration sheet", Demo);
    button(L"Clear canvas (undoable)", Clear);
    label(L"EXPERIMENTAL PEN OUTPUT");
    check(L"Allow local pen API test", AllowPenTest);
    button(L"Test pen API on this canvas", PenTest);
    label(L"F8: external writing on / off.");
    label(L"Esc: always release the mouse.");
    contentHeight_ = int((y + 20) * scale_);
    sync(s);
    enabled(false);
}
void ControlPanel::scroll(int value) {
    RECT r;
    GetClientRect(window_, &r);
    offset_ = std::clamp(value, 0, std::max(0, contentHeight_ - int(r.bottom)));
    for (auto &i : items_)
        SetWindowPos(i.window, nullptr, i.x, i.y - offset_, i.width, i.height,
                     SWP_NOZORDER | SWP_NOACTIVATE);
    SCROLLINFO si{sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS};
    si.nMin = 0;
    si.nMax = contentHeight_;
    si.nPage = r.bottom;
    si.nPos = offset_;
    SetScrollInfo(window_, SB_VERT, &si, TRUE);
    InvalidateRect(window_, nullptr, TRUE);
}
void ControlPanel::resize(int width, int height) {
    float next = GetDpiForWindow(GetParent(window_)) / 96.0f;
    if (std::abs(next - scale_) > .001f) {
        float ratio = next / scale_;
        scale_ = next;
        HFONT old = font_;
        font_ = CreateFontW(-int(14 * scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                            L"Segoe UI");
        for (auto &i : items_) {
            i.x = int(i.x * ratio);
            i.y = int(i.y * ratio);
            i.width = int(i.width * ratio);
            i.height = int(i.height * ratio);
            SendMessageW(i.window, WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        }
        DeleteObject(old);
        offset_ = int(offset_ * ratio);
        contentHeight_ = int(contentHeight_ * ratio);
    }
    width_ = width;
    MoveWindow(window_, 0, 0, width, height, TRUE);
    scroll(offset_);
}
void ControlPanel::enabled(bool on) {
    SetWindowTextW(item(Enable), on ? L"Stop practice  [Esc]" : L"Practice canvas  [F2]");
}
void ControlPanel::sync(const Settings &s) {
    auto num = [&](int id, double v) {
        std::wostringstream out;
        out << std::setprecision(4) << v;
        SetWindowTextW(item(id), out.str().c_str());
    };
    num(GainX, s.gainX);
    num(GainY, s.gainY);
    num(HoverSpeed, s.hoverGain);
    num(EraserSpeed, s.eraserGain);
    num(Stabilization, s.stabilization);
    num(PenWidth, s.penWidth);
    num(EraserSize, s.eraserSize);
    num(Jitter, s.jitter);
    num(Tension, s.tension);
    num(Spacing, s.spacing);
    num(LandingMs, s.landingMs);
    num(LandingTolerance, s.landingTolerance);
    auto chk = [&](int id, bool v) {
        SendMessageW(item(id), BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    chk(Linked, s.linkedAxes);
    chk(Precision, s.precision);
    chk(Corners, s.corners);
    chk(OneEuro, s.oneEuro);
    chk(Resampling, s.resampling);
    chk(Landing, s.landing);
    chk(Adaptive, s.adaptiveGain);
    chk(Pressure, s.simulatedPressure);
    chk(Wheel, s.wheelZoom);
    SendMessageW(item(Paper), CB_SETCURSEL, s.paper, 0);
    SendMessageW(item(Color), CB_SETCURSEL, s.color, 0);
    SendMessageW(item(Curve), CB_SETCURSEL, s.curve, 0);
    SendMessageW(item(Zoom), TBM_SETPOS, TRUE, LPARAM(std::lround(s.magnification * 10)));
    int profile = 5;
    constexpr double gains[] = {1.0 / 3, .15, .45, .5, .75};
    for (int i = 0; i < 5; ++i)
        if (std::abs(s.gainX / s.magnification - gains[i]) < .0001)
            profile = i;
    SendMessageW(item(Profile), CB_SETCURSEL, profile, 0);
    EnableWindow(item(GainY), !s.linkedAxes);
    EnableWindow(item(PenTest), checked(AllowPenTest));
    SendMessageW(item(WritingSpeed), TBM_SETPOS, TRUE,
                 LPARAM(std::lround(s.gainX / s.magnification * 100)));
}
Settings ControlPanel::read(Settings s) const {
    auto num = [&](int id, double fallback) {
        wchar_t buf[64]{};
        GetWindowTextW(item(id), buf, 64);
        wchar_t *end{};
        double v = wcstod(buf, &end);
        return end != buf && *end == 0 && std::isfinite(v) ? v : fallback;
    };
    s.gainX = num(GainX, s.gainX);
    s.gainY = num(GainY, s.gainY);
    s.hoverGain = num(HoverSpeed, s.hoverGain);
    s.eraserGain = num(EraserSpeed, s.eraserGain);
    s.stabilization = num(Stabilization, s.stabilization);
    s.penWidth = num(PenWidth, s.penWidth);
    s.eraserSize = num(EraserSize, s.eraserSize);
    s.jitter = num(Jitter, s.jitter);
    s.tension = num(Tension, s.tension);
    s.spacing = num(Spacing, s.spacing);
    s.landingMs = num(LandingMs, s.landingMs);
    s.landingTolerance = num(LandingTolerance, s.landingTolerance);
    s.linkedAxes = checked(Linked);
    s.precision = checked(Precision);
    s.corners = checked(Corners);
    s.oneEuro = checked(OneEuro);
    s.resampling = checked(Resampling);
    s.landing = checked(Landing);
    s.adaptiveGain = checked(Adaptive);
    s.simulatedPressure = checked(Pressure);
    s.wheelZoom = checked(Wheel);
    s.paper = int(SendMessageW(item(Paper), CB_GETCURSEL, 0, 0));
    s.color = int(SendMessageW(item(Color), CB_GETCURSEL, 0, 0));
    s.curve = int(SendMessageW(item(Curve), CB_GETCURSEL, 0, 0));
    s.magnification = SendMessageW(item(Zoom), TBM_GETPOS, 0, 0) / 10.0;
    s.validate();
    return s;
}
LRESULT CALLBACK ControlPanel::proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<ControlPanel *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (m == WM_NCCREATE) {
        self = static_cast<ControlPanel *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, m, wp, lp);
    if (m == WM_COMMAND || m == WM_HSCROLL)
        return SendMessageW(GetParent(w), m, wp, lp);
    if (m == WM_MOUSEWHEEL) {
        self->scroll(self->offset_ - GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 90);
        return 0;
    }
    if (m == WM_VSCROLL) {
        int pos = self->offset_;
        switch (LOWORD(wp)) {
        case SB_LINEUP:
            pos -= 32;
            break;
        case SB_LINEDOWN:
            pos += 32;
            break;
        case SB_PAGEUP:
            pos -= 300;
            break;
        case SB_PAGEDOWN:
            pos += 300;
            break;
        case SB_THUMBTRACK:
            pos = HIWORD(wp);
            break;
        }
        self->scroll(pos);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
} // namespace mp
