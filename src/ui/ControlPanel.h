#pragma once
#include <windows.h>
#include <vector>
#include "config/Settings.h"
namespace mp {
enum ControlId {
    Enable = 100,
    Calibrate,
    Undo,
    Redo,
    Clear,
    Export,
    Fullscreen,
    Recenter,
    PenTest,
    Demo,
    Area,
    ResetArea,
    ExternalWrite,
    OpenKeep,
    ShowPad,
    Profile = 200,
    Paper,
    Color,
    Curve,
    Zoom,
    GainX,
    GainY,
    HoverSpeed,
    EraserSpeed,
    Stabilization,
    PenWidth,
    EraserSize,
    Jitter,
    Tension,
    Spacing,
    LandingMs,
    LandingTolerance,
    WritingSpeed = 220,
    Linked = 300,
    Precision,
    Corners,
    OneEuro,
    Resampling,
    Landing,
    Adaptive,
    Pressure,
    Wheel,
    AllowPenTest
};
class ControlPanel {
    HWND window_{};
    HFONT font_{};
    int offset_{}, contentHeight_{}, width_{280};
    float scale_{1};
    struct Item {
        HWND window;
        int x, y, width, height;
    };
    std::vector<Item> items_;
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    HWND add(const wchar_t *, const wchar_t *, DWORD, int, int, int, int, int);
    void scroll(int);

  public:
    ~ControlPanel() {
        if (font_)
            DeleteObject(font_);
    }
    void create(HWND parent, HINSTANCE, const Settings &);
    void resize(int width, int height);
    void sync(const Settings &);
    Settings read(Settings base) const;
    HWND item(int id) const { return GetDlgItem(window_, id); }
    bool checked(int id) const { return SendMessageW(item(id), BM_GETCHECK, 0, 0) == BST_CHECKED; }
    void enabled(bool);
};
} // namespace mp
